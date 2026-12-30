/*
 * z80boardsim - iosim.c
 *
 * The I/O ports of the homebrew Z80 board (Z84C000 + FT245RL + SD card on SPI).
 * It started from the sample iosim.c of z80pack's z80sim, and has only the ports
 * that arch/z80-tkboard/{spi.s,sdcard.s,boot.s} use.
 *
 * Ports:
 *   0x00  console receive status (CON_STAT; only here, the board does not have
 *         it.  See p000_in below)
 *   0x01  console (in = 1 byte of stdin, out = 1 byte of stdout)
 *   0x10  system_status (see p010_in below)
 *   0x80  bit-banged SPI (SD card), SPI_IO_PORT of arch/z80-tkboard/spi.s
 *   0x20, 0x21  a tape, 0x81  the ESP on SPI (see below)
 *
 * The SPI (from spi.s):
 *   Port 0x80: bit 7 = MOSI (out) / MISO (in), bit 6 = CS (0 = selected),
 *   bit 5 = SCK.  The master (Z80) takes CS to 0 and then moves one bit at each
 *   rising edge of SCK, MSB first (spi_transfer).  spi_open() gives one dummy
 *   pulse of SCK while CS is still 1, so clocks with CS = 1 must be ignored, or
 *   everything is off by one bit.
 *
 * This module is a minimal SD card that takes its commands from the SPI bytes:
 * CMD0, CMD8, CMD55 + ACMD41, CMD16, CMD17 and CMD24.  It does not check the CRC;
 * a real card in SPI mode does so only for CMD0 and CMD8.  The data is in
 * sdcard.img in the current directory (made by mkfatdisk.sh).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <sys/time.h>
#include <poll.h>
#include <unistd.h>
#include <errno.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#include <netdb.h>
#include "sim.h"
#include "simglb.h"
#include "tztrace.h"	/* #75 */

#define SD_IMAGE_PATH   "sdcard.img"
#define SD_BLOCK_SIZE   512

/* the same as in cpmsim (p000_in uses it against busy waiting) */
#define MAX_BUSY_COUNT  10

/*
 *	The board interrupts (IM 1) from the FT245 and from a timer (see crt0.s).
 *	The scheduler switches processes only in the interrupt handler, so without
 *	interrupts not even the first switch happens.  So a SIGALRM gives one every
 *	10ms from the start, like the 10ms timer that cpmsim has for MP/M.
 */
static void int_timer(int sig)
{
	sig = sig;
	int_int = 1;
	int_data = 0xff;
	if (tzt_on)
		tzt_io('T', 0, 0);
}

static void start_timer(void)
{
	struct itimerval tim;
	struct sigaction newact;

	newact.sa_handler = int_timer;
	memset((void *) &newact.sa_mask, 0, sizeof(newact.sa_mask));
	/* SA_RESTART is needed: the SIGALRM comes every 10ms.  Without it a
	 * blocked getchar() or fgets(stdin) ends with EINTR, which looks like
	 * EOF or an error: console input breaks, and the ">>>" loop of mon()
	 * runs away. */
	newact.sa_flags = SA_RESTART;
	sigaction(SIGALRM, &newact, NULL);

	tim.it_value.tv_sec = 0;
	tim.it_value.tv_usec = 10000;
	tim.it_interval.tv_sec = 0;
	tim.it_interval.tv_usec = 10000;
	setitimer(ITIMER_REAL, &tim, NULL);
}

/* ---- forward decls ---- */
static void uart_out(BYTE data);		/* tizix #62: the bit-banged UART on latch 0x80 */
static int uart_rx_level(void);
static BYTE io_trap_in(void);
static void io_trap_out(BYTE);
static BYTE p000_in(void);
static BYTE p001_in(void);
static void p001_out(BYTE);
static BYTE p020_in(void);
static void p020_out(BYTE);
static BYTE p021_in(void);
static void p021_out(BYTE);
static BYTE p010_in(void);
static void p010_out(BYTE);
static BYTE p080_in(void);
static void p080_out(BYTE);
static BYTE p081_in(void);
static void p081_out(BYTE);

static BYTE (*port_in[256]) (void) = {
	 io_trap_in		/* port 0 */
};

static void (*port_out[256]) (BYTE) = {
	io_trap_out		/* port 0 */
};

/*
 *	state of the SD card
 */
enum sd_state {
	SD_IDLE,		/* waiting for a command byte */
	SD_CMDFRAME,		/* receiving a command (6 bytes) */
	SD_CMD8_R7,		/* CMD8: sending R7 (4 bytes) */
	SD_READ_R1WAIT,		/* CMD17: R1 sent, the token is next */
	SD_READ_DATA,		/* CMD17: sending 512 bytes of data */
	SD_READ_TRAILER,	/* CMD17: sending 2 bytes of CRC + 10 dummies */
	SD_WRITE_R1WAIT,	/* CMD24: R1 sent, waiting for the token */
	SD_WRITE_TOKEN,		/* CMD24: waiting for the data token (0xFE) */
	SD_WRITE_DATA,		/* CMD24: receiving 512 bytes of data */
	SD_WRITE_CRC,		/* CMD24: receiving 2 bytes of CRC */
	SD_WRITE_RESPWAIT	/* CMD24: the data response is next */
};

static FILE *sd_fp = NULL;
static enum sd_state sd_st = SD_IDLE;

/* state of the bit-banged SPI */
static int spi_cs_asserted = 0;	/* 1 = CS low (selected) */
static int spi_sck = 0;		/* the last level of SCK */
static int spi_bitcnt = 0;
static BYTE spi_shift_in = 0;
static BYTE spi_shift_out = 0xff;	/* what MISO sends in the next byte */
static int spi_miso_bit = 1;

/* the command being received */
static BYTE cmd_buf[6];
static int cmd_pos;

/* the R7 response to CMD8 */
static BYTE r7_buf[4];
static int r7_pos;

/* the block for CMD17/CMD24 */
static unsigned char blk_buf[SD_BLOCK_SIZE];
static int blk_pos;
static unsigned long blk_num;
static int trailer_cnt;

static unsigned long sd_arg_block(const BYTE *cmd)
{
	/* cmd[1..4] = 32-bit argument, MSB first.  ACMD41 is sent with HCS=1, so
	 * the card is SDHC/SDXC and the argument is the block number itself. */
	return ((unsigned long) cmd[1] << 24) | ((unsigned long) cmd[2] << 16) |
	       ((unsigned long) cmd[3] << 8) | (unsigned long) cmd[4];
}

static void sd_handle_command(const BYTE *cmd)
{
	BYTE idx = cmd[0] & 0x3f;

	switch (idx) {
	case 0:		/* CMD0 GO_IDLE_STATE */
		spi_shift_out = 0x01;
		sd_st = SD_IDLE;
		break;

	case 8:		/* CMD8 SEND_IF_COND */
		spi_shift_out = 0x01;
		r7_buf[0] = 0x00;
		r7_buf[1] = 0x00;
		r7_buf[2] = cmd[3];	/* voltage echo */
		r7_buf[3] = cmd[4];	/* check pattern echo (0xAA expected) */
		r7_pos = 0;
		sd_st = SD_CMD8_R7;
		break;

	case 55:	/* CMD55 APP_CMD */
		spi_shift_out = 0x01;
		sd_st = SD_IDLE;
		break;

	case 41:	/* ACMD41 SD_SEND_OP_COND */
		spi_shift_out = 0x00;	/* ready at once (a real card takes some retries) */
		sd_st = SD_IDLE;
		break;

	case 16:	/* CMD16 SET_BLOCKLEN */
		spi_shift_out = 0x00;
		sd_st = SD_IDLE;
		break;

	case 17:	/* CMD17 READ_SINGLE_BLOCK */
		blk_num = sd_arg_block(cmd);
		if (sd_fp != NULL &&
		    fseek(sd_fp, (long) (blk_num * SD_BLOCK_SIZE), SEEK_SET) == 0 &&
		    fread(blk_buf, 1, SD_BLOCK_SIZE, sd_fp) == SD_BLOCK_SIZE) {
			spi_shift_out = 0x00;	/* R1 = ready */
		} else {
			memset(blk_buf, 0xe5, SD_BLOCK_SIZE);
			spi_shift_out = 0x00;
		}
		blk_pos = 0;
		sd_st = SD_READ_R1WAIT;
		break;

	case 24:	/* CMD24 WRITE_BLOCK */
		blk_num = sd_arg_block(cmd);
		spi_shift_out = 0x00;	/* R1 = ready */
		blk_pos = 0;
		sd_st = SD_WRITE_R1WAIT;
		break;

	default:	/* unknown command: "illegal command" */
		spi_shift_out = 0x05;
		sd_st = SD_IDLE;
		break;
	}
}

/*
 *	Called when a byte is complete (8 rising edges).
 *	byte_in = the byte from the master (Z80) on MOSI.
 *	Leaves in spi_shift_out what MISO sends during the next byte.
 */
static void sd_byte_complete(BYTE byte_in)
{
	switch (sd_st) {
	case SD_IDLE:
		if ((byte_in & 0xc0) == 0x40) {		/* 0x40-0x7f = a command starts */
			cmd_buf[0] = byte_in;
			cmd_pos = 1;
			sd_st = SD_CMDFRAME;
		}
		spi_shift_out = 0xff;
		break;

	case SD_CMDFRAME:
		cmd_buf[cmd_pos++] = byte_in;
		if (cmd_pos == 6)
			sd_handle_command(cmd_buf);
		else
			spi_shift_out = 0xff;
		break;

	case SD_CMD8_R7:
		spi_shift_out = r7_buf[r7_pos++];
		if (r7_pos == 4)
			sd_st = SD_IDLE;
		break;

	case SD_READ_R1WAIT:
		spi_shift_out = 0xfe;	/* data token */
		sd_st = SD_READ_DATA;
		break;

	case SD_READ_DATA:
		spi_shift_out = blk_buf[blk_pos++];
		if (blk_pos == SD_BLOCK_SIZE) {
			trailer_cnt = 0;
			sd_st = SD_READ_TRAILER;
		}
		break;

	case SD_READ_TRAILER:
		spi_shift_out = 0xff;	/* 2 bytes of CRC + 10 dummies; the guest drops them */
		if (++trailer_cnt == 12)
			sd_st = SD_IDLE;
		break;

	case SD_WRITE_R1WAIT:
		spi_shift_out = 0xff;	/* the guest polls for R1 here; the value does not matter */
		sd_st = SD_WRITE_TOKEN;
		break;

	case SD_WRITE_TOKEN:
		/* byte_in should be the token 0xFE.  Not checked; the data is next */
		spi_shift_out = 0xff;
		blk_pos = 0;
		sd_st = SD_WRITE_DATA;
		break;

	case SD_WRITE_DATA:
		blk_buf[blk_pos++] = byte_in;
		spi_shift_out = 0xff;
		if (blk_pos == SD_BLOCK_SIZE) {
			trailer_cnt = 0;
			sd_st = SD_WRITE_CRC;
		}
		break;

	case SD_WRITE_CRC:
		spi_shift_out = 0xff;
		if (++trailer_cnt == 2)
			sd_st = SD_WRITE_RESPWAIT;
		break;

	case SD_WRITE_RESPWAIT:
		/* write the block just before the data response (0bxxx00101 = accepted) */
		if (sd_fp != NULL) {
			fseek(sd_fp, (long) (blk_num * SD_BLOCK_SIZE), SEEK_SET);
			fwrite(blk_buf, 1, SD_BLOCK_SIZE, sd_fp);
			fflush(sd_fp);
		}
		spi_shift_out = 0x05;
		sd_st = SD_IDLE;
		break;
	}
}

/*
 *	Output to port 0x80 (the SPI pins change).
 */
static void p080_out(BYTE data)
{
	int new_cs  = (data & 0x40) ? 1 : 0;	/* bit 6: 1 = not selected */
	int new_sck = (data & 0x20) ? 1 : 0;	/* bit5 */
	int new_mosi = (data & 0x80) ? 1 : 0;	/* bit7 */

	uart_out(data);				/* bit 0 = TX, bit 1 = CTS (ESP, #62) */

	if (spi_cs_asserted && new_cs) {
		/* CS goes off: drop the bits and the command in progress */
		spi_bitcnt = 0;
		spi_shift_in = 0;
		sd_st = SD_IDLE;
	}
	spi_cs_asserted = !new_cs;

	if (spi_cs_asserted && spi_sck == 0 && new_sck == 1) {
		/* rising edge of SCK: one bit each way */
		spi_shift_in = (BYTE) ((spi_shift_in << 1) | new_mosi);
		spi_miso_bit = (spi_shift_out >> (7 - spi_bitcnt)) & 1;
		spi_bitcnt++;
		if (spi_bitcnt == 8) {
			spi_bitcnt = 0;
			sd_byte_complete(spi_shift_in);
			spi_shift_in = 0;
		}
	}

	spi_sck = new_sck;
}

static BYTE p080_in(void)
{
	BYTE v = (BYTE) (spi_miso_bit ? 0xff : 0x7f);

	if (!uart_rx_level())			/* bit 0 = RX (TXD of the ESP, #62) */
		v &= 0xfe;
	return v;
}

/*
 *	Port 0x10: system_status.
 *
 *	Since tizix #59 (a real timer interrupt) the ISR in
 *	arch/z80-tkboard/crt0.s looks at bit 6 (~RXF: 0 = data) to tell "the FT245
 *	has data" from "the timer".  So this returns whether stdin can be read,
 *	with the same non-blocking poll(2) as p000_in.  When the ISR sees
 *	bit 6 = 0 it reads port 0x01 at once (p001_in, which blocks), so the
 *	answer here must be true, or the whole CPU would stop in read(2).
 *	The other bits are 0.
 */
static BYTE p010_in(void)
{
	struct pollfd p[1];

	if (++busy_loop_cnt[0] >= MAX_BUSY_COUNT) {
		SLEEP_MS(1);
		busy_loop_cnt[0] = 0;
	}

	p[0].fd = 0;
	p[0].events = POLLIN;
	p[0].revents = 0;
	poll(p, 1, 0);
	return (p[0].revents & POLLIN) ? (BYTE) 0x00 : (BYTE) 0x40;
}

static void p010_out(BYTE data)
{
	(void) data;
}

/*
 *	Port 0x00: console receive status (CON_STAT/PHYS_RXRDY).
 *	0xff = a byte is there, 0x00 = none.
 *
 *	Only the simulator has this port: the board cannot tell it from the
 *	others (A0-3 are not decoded).
 *
 *	Without it (io_trap_in returns 0xff) PHYS_RXRDY() would always be true,
 *	and kgetchar()/con_break(), which mean only to look, would go on to a
 *	blocking read.  The shell runs con_break() while it waits for a command,
 *	so the whole CPU stopped until somebody pressed a key, and the command
 *	did not go on either (a real bug: `date` and others hung now and then).
 *	So this is a non-blocking poll(2), like cons_in() in cpmsim.
 */
static BYTE p000_in(void)
{
	struct pollfd p[1];

	/* busy_loop_cnt[0] and SLEEP_MS come from z80core (simglb.c, simfun.c).
	 * A guest that reads the status in a tight loop must not take 100% of
	 * the host's CPU (the same as cons_in() in cpmsim). */
	if (++busy_loop_cnt[0] >= MAX_BUSY_COUNT) {
		SLEEP_MS(1);
		busy_loop_cnt[0] = 0;
	}

	p[0].fd = 0;
	p[0].events = POLLIN;
	p[0].revents = 0;
	poll(p, 1, 0);
	if (p[0].revents & POLLIN)
		return (BYTE) 0xff;
	else
		return (BYTE) 0x00;
}

/*
 *	Port 0x01: console.
 *
 *	This uses read(2), not getchar(): stdio may take more bytes than asked
 *	for into its own buffer.  The poll(2) in p000_in() sees only what the
 *	kernel holds, so it said "nothing yet" for bytes that stdio already had,
 *	and they were never read (a real bug: after a few keys typed during
 *	`date` nothing was answered).  cond_in() in cpmsim uses read(0,...) too.
 */
static BYTE p001_in(void)
{
	char c;

	struct pollfd p[1];

	busy_loop_cnt[0] = 0;
	if (read(0, &c, 1) != 1)
		return (BYTE) 0;
	/* tizix #86: on the board ~RXF of the FT245 is a level, wire-ORed to
	 * the INT pin, so the ISR is entered again at once while data is left
	 * (arch/z80-tkboard/crt0.s).  The simulator interrupted only from the
	 * 10ms timer, which limited input to 1 byte per 10ms: 12 blocks of rx
	 * took 30 seconds.  So interrupt again if there is more input. */
	p[0].fd = 0;
	p[0].events = POLLIN;
	p[0].revents = 0;
	poll(p, 1, 0);
	if (p[0].revents & POLLIN) {
		int_int = 1;
		int_data = 0xff;
	}
	return (BYTE) c;
}

static void p001_out(BYTE data)
{
	putchar((int) data);
	fflush(stdout);
}

/*
 *	================================================================
 *	Ports 0x20 / 0x21: a tape (a sequential image, for a PC-8001 port)
 *	================================================================
 *
 *	For SAVE / LOAD on the smallest machines (PC-8001, TI calculators).
 *	The image is the file in the environment variable TZSIM_TAPE, or
 *	"tape.img" in the current directory.  It is a row of records: name
 *	(8 bytes, padded with NUL), address (2), length (2), both little endian,
 *	and the data.  The guest makes sense of them; the simulator only reads
 *	on or appends.
 *
 *	Port 0x20 OUT (command): 0x01 = rewind, 0x02 = go to the end (0x21 OUT
 *	                         then appends), 0x03 = is the next read at the
 *	                         end? (answer in bit 1 of 0x20 IN)
 *	Port 0x20 IN (status)  : bit 0 = always 1 (ready), bit 1 = at the end
 *	Port 0x21 IN / OUT     : read a byte / write a byte
 */
static FILE *tape_fp;
static int tape_eof;

static FILE *tape_open(void)
{
	const char *path;

	if (tape_fp != NULL)
		return tape_fp;
	path = getenv("TZSIM_TAPE");
	if (path == NULL || *path == '\0')
		path = "tape.img";
	tape_fp = fopen(path, "r+b");
	if (tape_fp == NULL)
		tape_fp = fopen(path, "w+b");
	return tape_fp;
}

static BYTE p020_in(void)
{
	return (BYTE) (0x01 | (tape_eof ? 0x02 : 0x00));
}

static void p020_out(BYTE data)
{
	FILE *fp = tape_open();
	int c;

	if (fp == NULL)
		return;
	switch (data) {
	case 0x01:
		fflush(fp);
		fseek(fp, 0L, SEEK_SET);
		tape_eof = 0;
		break;
	case 0x02:
		fflush(fp);
		fseek(fp, 0L, SEEK_END);
		break;
	case 0x03:
		c = fgetc(fp);
		if (c == EOF) {
			tape_eof = 1;
			clearerr(fp);
		} else {
			tape_eof = 0;
			ungetc(c, fp);
		}
		break;
	}
}

static BYTE p021_in(void)
{
	FILE *fp = tape_open();
	int c;

	if (fp == NULL)
		return (BYTE) 0;
	c = fgetc(fp);
	if (c == EOF) {
		clearerr(fp);
		tape_eof = 1;
		return (BYTE) 0;
	}
	return (BYTE) c;
}

static void p021_out(BYTE data)
{
	FILE *fp = tape_open();

	if (fp != NULL)
		fputc((int) data, fp);
}

/*
 *	================================================================
 *	Port 0x81: the ESP-WROOM-02 (WiFi) as a bit-banged SPI slave
 *	================================================================
 *	The second SPI channel of arch/z80-tkboard (keep it the same as ESP_PORT
 *	in hw.h and ESP_IO_PORT in arch/z80-tkboard/espspi.s).
 *	The bits are those of the SD card (0x80):
 *	  OUT bit 7 = MOSI, bit 6 = CS (1 = not selected), bit 5 = SCK
 *	  IN  bit 7 = MISO
 *
 *	The framing is that of user/espat.h:
 *	  CS low -> CMD (1B) -> ADDR (1B) -> [DUMMY (1B) for reads] -> data -> CS high
 *	  CMD 0x02 = WRBUF (master->slave 32B), 0x03 = RDBUF (slave->master 32B)
 *	  CMD 0x04 = RDSTA (slave->master 4B),  0x01 = WRSTA (not used)
 *	  Data buffer: [0] = length n (1..31), [1..n] = payload
 *	  Status: [0] = 0x5A (magic), [1] = flags, [2] = bytes waiting, [3] = 0
 *
 *	The ESP itself (AT commands and TCP) is not here.  The bytes from SPI go
 *	over TCP to python/at_modem.py (an ESP-AT stand-in), and its answers go
 *	back over SPI.  The sketch for a real ESP-WROOM-02
 *	(arch/z80-tkboard/esp/tzesp_at/tzesp_at.ino) speaks the same AT subset,
 *	so the Z80 code is the same on the simulator and on the board.
 *
 *	The environment variable TZESP_MODEM ("host:port") says where it is;
 *	the default is 127.0.0.1:8080.  If at_modem.py is not running, there is
 *	one warning and the CPU goes on (the guest sees an ESP that does not
 *	answer).
 */

#define ESP_CMD_WRSTA	0x01
#define ESP_CMD_WRBUF	0x02
#define ESP_CMD_RDBUF	0x03
#define ESP_CMD_RDSTA	0x04
#define ESP_BUFLEN	32
#define ESP_STALEN	4
#define ESP_PAYMAX	31
#define ESP_MAGIC	0x5A
#define ESP_ST_RXRDY	0x01
#define ESP_ST_TXRDY	0x02

#define ESP_QSIZE	4096		/* receive queue from at_modem */

/* state of the bit-banged SPI (as for the SD card, with its own variables) */
static int esp_cs_asserted = 0;
static int esp_sck = 0;
static int esp_bitcnt = 0;
static BYTE esp_shift_in = 0;
static BYTE esp_shift_out = 0xff;
static int esp_miso_bit = 1;

/* state of the transaction */
static int esp_fidx = 0;		/* bytes completed in this transaction */
static BYTE esp_cmd = 0;
static BYTE esp_out[ESP_BUFLEN];	/* slave -> master */
static int esp_outlen = 0;
static int esp_opos = 0;
static BYTE esp_wbuf[ESP_BUFLEN];	/* master -> slave */
static int esp_wlen = 0;

/* TCP to at_modem.py */
static int esp_sock = -1;
static int esp_warned = 0;
static int esp_in_reset = 0;
static unsigned char esp_q[ESP_QSIZE];
static int esp_qh = 0, esp_qt = 0;

static int esp_qcount(void)
{
	if (esp_qh >= esp_qt)
		return (esp_qh - esp_qt);
	return (ESP_QSIZE - esp_qt + esp_qh);
}

static void esp_connect(void)
{
	const char *spec;
	char host[128];
	char *colon;
	int port = 8080;
	struct sockaddr_in sin;
	struct hostent *hp;
	int on = 1;

	spec = getenv("TZESP_MODEM");
	if (spec == NULL)
		spec = "127.0.0.1:8080";
	strncpy(host, spec, sizeof(host) - 1);
	host[sizeof(host) - 1] = '\0';
	colon = strrchr(host, ':');
	if (colon != NULL) {
		*colon = '\0';
		port = atoi(colon + 1);
	}

	memset((void *) &sin, 0, sizeof(sin));
	sin.sin_family = AF_INET;
	sin.sin_port = htons((unsigned short) port);
	if (inet_aton(host, &sin.sin_addr) == 0) {
		hp = gethostbyname(host);
		if (hp == NULL) {
			if (!esp_warned++)
				printf("\r\nesp: cannot resolve %s\r\n", host);
			return;
		}
		memcpy((void *) &sin.sin_addr, (void *) hp->h_addr, hp->h_length);
	}
	if ((esp_sock = socket(PF_INET, SOCK_STREAM, 0)) == -1) {
		esp_sock = -1;
		return;
	}
again_connect:
	if (connect(esp_sock, (struct sockaddr *) &sin, sizeof(sin)) == -1) {
		if (errno == EINTR)
			goto again_connect;	/* EINTR from the 10ms timer */
		close(esp_sock);
		esp_sock = -1;
		if (!esp_warned++)
			printf("\r\nesp: cannot connect to %s:%d "
			       "(start python3 python/at_modem.py first)\r\n",
			       host, port);
		return;
	}
	setsockopt(esp_sock, IPPROTO_TCP, TCP_NODELAY, (void *) &on, sizeof(on));
	printf("\r\nesp: connected to at_modem %s:%d\r\n", host, port);
}

/*
 *	Moves what at_modem sent into the queue (does not block).
 *	Called each time the guest reads the status.
 */
static void esp_poll(void)
{
	struct pollfd p[1];
	unsigned char tmp[512];
	int n, i, nh;

	if (esp_sock == -1)
		esp_connect();
	if (esp_sock == -1)
		return;

	for (;;) {
		p[0].fd = esp_sock;
		p[0].events = POLLIN;
		p[0].revents = 0;
		if (poll(p, 1, 0) <= 0)
			return;
		if (!(p[0].revents & (POLLIN | POLLHUP)))
			return;
		n = read(esp_sock, tmp, sizeof(tmp));
		if (n <= 0) {			/* at_modem is gone */
			close(esp_sock);
			esp_sock = -1;
			return;
		}
		for (i = 0; i < n; i++) {
			nh = esp_qh + 1;
			if (nh >= ESP_QSIZE)
				nh = 0;
			if (nh == esp_qt)
				break;		/* the queue is full: drop it */
			esp_q[esp_qh] = tmp[i];
			esp_qh = nh;
		}
	}
}

static void esp_send(const unsigned char *buf, int n)
{
	int done = 0, w;

	if (esp_sock == -1)
		esp_connect();
	if (esp_sock == -1)
		return;
	while (done < n) {
		w = write(esp_sock, buf + done, n - done);
		if (w <= 0) {
			if (errno == EINTR)
				continue;
			close(esp_sock);
			esp_sock = -1;
			return;
		}
		done += w;
	}
}

/*
 *	tizix #62: the ESP-WROOM-02 on a bit-banged UART (9600 8N1 + CTS).
 *	On the board it shares latch 0x80 with the SD card (OUT bit 0 = TX,
 *	bit 1 = CTS (0 = may send), bit 4 = ~RST; IN bit 0 = RX).  The other end
 *	is at_modem.py (TZESP_MODEM, the same connection as for SPI).
 *
 *	The clock is t_states of z80core (WANT_TIM), which init_io turns on.  A
 *	bit is 833.3 T-states, as on the board at 8MHz, so this also checks
 *	the bit timing loops of the Z80 code.
 *	  TX (Z80 -> ESP): the falling edge of bit 0 is the start; the levels at
 *	    1.5, 2.5, ... 8.5 bits make the byte, LSB first (the level is the
 *	    last value written by then).
 *	  RX (ESP -> Z80): only while CTS = 0, a byte from at_modem goes out on
 *	    bit 0 as an 8N1 wave, as a function of time.  Like the ESP, this
 *	    looks at CTS between bytes (a byte that has started is finished
 *	    even if CTS goes to 1).
 */
#define UART_BIT	(8000000.0 / 9600.0)	/* 833.33T */

static int uart_tx_level = 1, uart_tx_busy, uart_tx_nbit;
static double uart_tx_t0;
static BYTE uart_tx_byte;
static int uart_cts = 1, uart_cts_prev = 1;	/* 1 = stop */
static double uart_cts_t;			/* when CTS last changed */
static int uart_rx_busy;
static double uart_rx_t0;
static BYTE uart_rx_byte;
static double uart_last_t;

static double uart_now(void)
{
	double t = (double) t_states;

	if (t < uart_last_t) {			/* t_states was reset */
		uart_tx_busy = 0;
		uart_rx_busy = 0;
		uart_cts_t = 0;
	}
	uart_last_t = t;
	return t;
}

/* fill the sample points up to t with the last level of TX */
static void uart_tx_advance(double t)
{
	while (uart_tx_busy &&
	       t >= uart_tx_t0 + UART_BIT * (1.5 + uart_tx_nbit)) {
		if (uart_tx_level)
			uart_tx_byte |= (BYTE) (1 << uart_tx_nbit);
		if (++uart_tx_nbit == 8) {
			esp_send(&uart_tx_byte, 1);
			uart_tx_busy = 0;
		}
	}
}

static void uart_out(BYTE data)
{
	double t = uart_now();
	int lv = data & 0x01;
	int cts = (data & 0x02) ? 1 : 0;

	uart_tx_advance(t);
	if (!uart_tx_busy && uart_tx_level && !lv) {	/* start bit */
		uart_tx_busy = 1;
		uart_tx_t0 = t;
		uart_tx_nbit = 0;
		uart_tx_byte = 0;
	}
	uart_tx_level = lv;
	if (cts != uart_cts) {
		uart_cts_prev = uart_cts;
		uart_cts = cts;
		uart_cts_t = t;
	}
}

/* CTS at the time tb (what the ESP sees between bytes) */
static int uart_cts_at(double tb)
{
	return (tb >= uart_cts_t) ? uart_cts : uart_cts_prev;
}

static int uart_rx_pop(void)
{
	int c;

	if (esp_qh == esp_qt)
		return -1;
	c = esp_q[esp_qt];
	esp_qt = (esp_qt + 1 >= ESP_QSIZE) ? 0 : esp_qt + 1;
	return c;
}

/* the level of RX now (1 = mark) */
static int uart_rx_level(void)
{
	double t = uart_now();
	double pos;
	int c, k;

	if (!uart_rx_busy) {
		if (uart_cts)				/* nobody listens: do not send */
			return 1;
		esp_poll();
		c = uart_rx_pop();
		if (c < 0)
			return 1;
		uart_rx_busy = 1;
		uart_rx_byte = (BYTE) c;
		/* from when CTS went low (+100T for the ESP to react), or now, whichever is later */
		uart_rx_t0 = uart_cts_t + 100.0;
		if (uart_rx_t0 < t - UART_BIT)
			uart_rx_t0 = t;
	}
	for (;;) {
		pos = (t - uart_rx_t0) / UART_BIT;
		if (pos < 0)
			return 1;
		if (pos < 10.0)
			break;
		/* a byte is out.  Go on with the next if CTS was 0 at that point */
		if (uart_cts_at(uart_rx_t0 + 10.0 * UART_BIT))
			goto idle;
		esp_poll();
		c = uart_rx_pop();
		if (c < 0)
			goto idle;
		uart_rx_byte = (BYTE) c;
		uart_rx_t0 += 10.0 * UART_BIT;
	}
	k = (int) pos;
	if (k == 0)
		return 0;				/* start bit */
	if (k <= 8)
		return (uart_rx_byte >> (k - 1)) & 1;
	return 1;				/* stop bit */
idle:
	uart_rx_busy = 0;
	return 1;
}

/* prepares the answer to RDSTA / RDBUF (called when the CMD byte is in) */
static void esp_prepare(BYTE cmd)
{
	int i, n;

	memset(esp_out, 0, sizeof(esp_out));
	esp_opos = 0;
	esp_outlen = 0;

	if (cmd == ESP_CMD_RDSTA) {
		esp_poll();
		n = esp_qcount();
		if (n == 0) {
			/* The guest (net.bin) keeps reading the status while there is
			 * nothing to receive.  So that it does not take 100% of the
			 * host's CPU, sleep here, once per transaction, as p000_in
			 * does.  In p081_in (once per bit) a byte would take
			 * milliseconds. */
			if (++busy_loop_cnt[0] >= MAX_BUSY_COUNT) {
				SLEEP_MS(1);
				busy_loop_cnt[0] = 0;
			}
		}
		if (n > ESP_PAYMAX)
			n = ESP_PAYMAX;
		esp_out[0] = ESP_MAGIC;
		esp_out[1] = (BYTE) ((n > 0 ? ESP_ST_RXRDY : 0) | ESP_ST_TXRDY);
		esp_out[2] = (BYTE) n;
		esp_out[3] = 0;
		esp_outlen = ESP_STALEN;
		return;
	}
	if (cmd == ESP_CMD_RDBUF) {
		esp_poll();
		n = esp_qcount();
		if (n > ESP_PAYMAX)
			n = ESP_PAYMAX;
		esp_out[0] = (BYTE) n;
		for (i = 0; i < n; i++) {
			esp_out[1 + i] = esp_q[esp_qt];
			esp_qt++;
			if (esp_qt >= ESP_QSIZE)
				esp_qt = 0;
		}
		esp_outlen = ESP_BUFLEN;
		return;
	}
}

/* CS went high: the transaction is over */
static void esp_frame_end(void)
{
	int n;

	if (esp_cmd == ESP_CMD_WRBUF && esp_wlen >= 1) {
		n = esp_wbuf[0];
		if (n > ESP_PAYMAX)
			n = ESP_PAYMAX;
		if (n > esp_wlen - 1)
			n = esp_wlen - 1;
		if (n > 0)
			esp_send(&esp_wbuf[1], n);
	}
	esp_fidx = 0;
	esp_cmd = 0;
	esp_wlen = 0;
	esp_opos = 0;
	esp_outlen = 0;
	esp_bitcnt = 0;
	esp_shift_in = 0;
	esp_shift_out = 0xff;
}

/*
 *	Called when a byte is complete (8 clocks).  byte_in = the byte from MOSI.
 *	Leaves in esp_shift_out what MISO sends during the next byte.
 */
static void esp_byte_complete(BYTE byte_in)
{
	int i = esp_fidx;

	esp_shift_out = 0xff;

	if (i == 0) {
		esp_cmd = byte_in;
		if (byte_in == ESP_CMD_RDSTA || byte_in == ESP_CMD_RDBUF)
			esp_prepare(byte_in);
	} else if (i == 1) {
		/* ADDR.  For reads DUMMY is next, so nothing to send yet */
	} else {
		if (esp_cmd == ESP_CMD_RDSTA || esp_cmd == ESP_CMD_RDBUF) {
			/* i == 2: DUMMY is complete, out[0] goes in the next byte */
			if (esp_opos < esp_outlen)
				esp_shift_out = esp_out[esp_opos++];
		} else {
			if (esp_wlen < ESP_BUFLEN)
				esp_wbuf[esp_wlen++] = byte_in;
		}
	}
	esp_fidx++;
}

static void p081_out(BYTE data)
{
	int new_cs   = (data & 0x40) ? 1 : 0;	/* bit 6: 1 = not selected */
	int new_sck  = (data & 0x20) ? 1 : 0;	/* bit5 */
	int new_mosi = (data & 0x80) ? 1 : 0;	/* bit7 */

	/* bit 0 = ~RST (0 = reset), see espat.h.  The falling edge is like
	 * switching the ESP off and on: close the session with at_modem and
	 * drop the receive queue and the frame. */
	if (!(data & 0x01)) {
		if (!esp_in_reset) {
			esp_in_reset = 1;
			if (esp_sock != -1) {
				close(esp_sock);
				esp_sock = -1;
			}
			esp_warned = 0;
			esp_qh = esp_qt = 0;
			esp_fidx = 0;
			esp_cmd = 0;
			esp_wlen = 0;
			esp_bitcnt = 0;
			esp_shift_in = 0;
			esp_shift_out = 0xff;
		}
		return;			/* in reset: ignore the SPI clock */
	}
	esp_in_reset = 0;

	if (esp_cs_asserted && new_cs)
		esp_frame_end();
	if (!esp_cs_asserted && !new_cs) {
		/* CS goes low: a transaction starts */
		esp_fidx = 0;
		esp_cmd = 0;
		esp_wlen = 0;
		esp_bitcnt = 0;
		esp_shift_in = 0;
		esp_shift_out = 0xff;
	}
	esp_cs_asserted = !new_cs;

	if (esp_cs_asserted && esp_sck == 0 && new_sck == 1) {
		esp_shift_in = (BYTE) ((esp_shift_in << 1) | new_mosi);
		esp_miso_bit = (esp_shift_out >> (7 - esp_bitcnt)) & 1;
		esp_bitcnt++;
		if (esp_bitcnt == 8) {
			esp_bitcnt = 0;
			esp_byte_complete(esp_shift_in);
			esp_shift_in = 0;
		}
	}

	esp_sck = new_sck;
}

static BYTE p081_in(void)
{
	/* Called once per bit.  The sleep against busy waiting is in
	 * esp_prepare, once per transaction. */
	return (BYTE) (esp_miso_bit ? 0xff : 0x7f);
}

void init_io(void)
{
	register int i;

	tzt_init();	/* #75: on if TZSIM_TRACE is set */

	for (i = 0; i <= 255; i++) {
		port_in[i] = io_trap_in;
		port_out[i] = io_trap_out;
	}

	port_in[0x00] = p000_in;
	port_in[0x01] = p001_in;
	port_out[0x01] = p001_out;
	port_in[0x10] = p010_in;
	port_in[0x20] = p020_in;
	port_out[0x20] = p020_out;
	port_in[0x21] = p021_in;
	port_out[0x21] = p021_out;
	port_out[0x10] = p010_out;
	port_in[0x80] = p080_in;
	port_out[0x80] = p080_out;
	/* the ESP-WROOM-02 (WiFi) on bit-banged SPI; the same value as ESP_PORT
	 * in hw.h and ESP_IO_PORT in arch/z80-tkboard/espspi.s */
	port_in[0x81] = p081_in;
	port_out[0x81] = p081_out;

	sd_fp = fopen(SD_IMAGE_PATH, "r+b");
	if (sd_fp == NULL)
		printf("warning: cannot open %s (reads and writes will fail)\n",
		       SD_IMAGE_PATH);

	spi_cs_asserted = 0;
	spi_sck = 0;
	spi_bitcnt = 0;
	spi_shift_in = 0;
	spi_shift_out = 0xff;
	spi_miso_bit = 1;
	sd_st = SD_IDLE;
	esp_cs_asserted = 0;
	esp_sck = 0;
	esp_bitcnt = 0;
	esp_shift_in = 0;
	esp_shift_out = 0xff;
	esp_miso_bit = 1;
	esp_fidx = 0;
	esp_cmd = 0;
	esp_wlen = 0;
	esp_qh = esp_qt = 0;
	esp_sock = -1;
	esp_warned = 0;
	esp_in_reset = 0;

	/* a write(2) after at_modem is gone must not end us with SIGPIPE
	 * (main() of cpmsim does the same) */
	signal(SIGPIPE, SIG_IGN);

	/* tizix #62: the bit-banged UART reads the wave by the T-state clock,
	 * so t_states of z80core (WANT_TIM) is always counted.  t_end = 0 only
	 * makes it stop at a jump to PC=0 and start from 0 at the next one;
	 * uart_now() sees the clock go back and drops its state. */
	t_start = 0;
	t_end = 0;
	t_states = 0;
	t_flag = 1;

	start_timer();
}

void exit_io(void)
{
	if (tape_fp != NULL) {
		fclose(tape_fp);
		tape_fp = NULL;
	}
	if (sd_fp != NULL) {
		fclose(sd_fp);
		sd_fp = NULL;
	}
	if (esp_sock != -1) {
		close(esp_sock);
		esp_sock = -1;
	}
}

BYTE io_in(BYTE addrl, BYTE addrh)
{
	addrh = addrh;
	io_port = addrl;
	io_data = (*port_in[addrl]) ();
	if (tzt_on)
		tzt_io('I', addrl, io_data);
	return(io_data);
}

void io_out(BYTE addrl, BYTE addrh, BYTE data)
{
	addrh = addrh;
	io_port = addrl;
	io_data = data;
	if (tzt_on)
		tzt_io('O', addrl, data);
	(*port_out[addrl]) (data);
}

static BYTE io_trap_in(void)
{
	if (i_flag) {
		cpu_error = IOTRAPIN;
		cpu_state = STOPPED;
	}
	return((BYTE) 0xff);
}

static void io_trap_out(BYTE data)
{
	data++;

	if (i_flag) {
		cpu_error = IOTRAPOUT;
		cpu_state = STOPPED;
	}
}
