/*
 * tztrace.c - z80boardsim: a trace from before and after a crash (tizix #75)
 *
 *   How to use it is at the top of tztrace.h.
 *
 *   The instructions come from his[] of z80core (sim1.c writes it for each
 *   instruction).  An I/O event keeps the slot of his[] that was running and R
 *   (one more for each instruction), and is printed below that instruction.
 *   `ld r,a` can change R, but R only tells roughly how long ago it was.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <time.h>
#include "sim.h"
#include "simglb.h"
#include "memory.h"
#include "tztrace.h"

extern void disass(int, unsigned char **, int, unsigned char *);
extern char Disass_Str[];
extern int disass_silent;

#define TZT_LOG		"z80boardsim_trace.log"
#define TZT_IO_N	1024		/* ring of I/O events */
#define TZT_MAX_DUMPS	16		/* so that many writes to ROM do not fill the disk */
#define ROM_TOP		0x8000		/* z80-tkboard: 0x0000-0x7FFF is ROM */

int tzt_on;

static struct tzt_ev {
	long	r;			/* R (instead of an instruction count) */
	int	slot;			/* slot of his[] (the running instruction) */
	WORD	pc;
	char	kind;			/* 'I'=in 'O'=out 'T'=timer interrupt request */
	BYTE	port, data;
} io_ring[TZT_IO_N];
static int io_next, io_wrapped;

static int after_n = 256;		/* instructions to run on after a trigger that is not fatal */
static int pending;			/* 1 = a dump is due */
static int pending_slot;		/* dump when his[] reaches this slot */
static char pending_why[128];
static int dumps;
#define TZT_PER_KIND	4		/* at most this many for PC=0 and for writes to ROM */
static int n_fetch0, n_romwr;
static volatile sig_atomic_t sig_req;

static void on_sigusr1(int sig)
{
	sig = sig;
	sig_req = 1;
}

void tzt_init(void)
{
	const char *s = getenv("TZSIM_TRACE");
	struct sigaction act;

	if (s == NULL || *s == '\0' || *s == '0')
		return;
	tzt_on = 1;
	s = getenv("TZSIM_TRACE_AFTER");
	if (s != NULL && *s != '\0') {
		after_n = atoi(s);
		if (after_n < 0)
			after_n = 0;
		if (after_n > HISIZE / 2)	/* keep at least half for "before" */
			after_n = HISIZE / 2;
	}
	memset(&act, 0, sizeof(act));
	act.sa_handler = on_sigusr1;
	act.sa_flags = SA_RESTART;
	sigaction(SIGUSR1, &act, NULL);
	fprintf(stderr, "z80boardsim: trace on (history %d, io %d, after %d) -> %s\n",
		HISIZE, TZT_IO_N, after_n, TZT_LOG);
}

/* Slot of his[] for the running instruction.  sim1.c writes his[h_next] and does
 * h_next++ at the start of an instruction, so it is the one before h_next. */
static int cur_slot(void)
{
	return (h_next + HISIZE - 1) % HISIZE;
}

void tzt_io(char kind, BYTE port, BYTE data)
{
	struct tzt_ev *e = &io_ring[io_next];

	e->r = R;
	e->slot = cur_slot();
	e->pc = PC;
	e->kind = kind;
	e->port = port;
	e->data = data;
	if (++io_next == TZT_IO_N) {
		io_next = 0;
		io_wrapped = 1;
	}
}

static void put_io(FILE *f, const struct tzt_ev *e)
{
	if (e->kind == 'T')
		fprintf(f, "        ~~ INT request (timer)\n");
	else
		fprintf(f, "        >> %s port %02X %s %02X\n",
			e->kind == 'I' ? "IN " : "OUT", e->port,
			e->kind == 'I' ? "->" : "<-", e->data);
}

static void dump(const char *why)
{
	FILE *f;
	time_t now = time(NULL);
	int n, start, i, k, io_n, io_start;
	unsigned char *p;
	long rnow = R;

	if (dumps >= TZT_MAX_DUMPS)
		return;
	dumps++;
	f = fopen(TZT_LOG, "a");
	if (f == NULL)
		return;

	fprintf(f, "==================================================================\n");
	fprintf(f, "z80boardsim trace #%d  %s", dumps, ctime(&now));
	fprintf(f, "reason: %s\n", why);
	fprintf(f, "now: PC=%04X AF=%02X%02X BC=%02X%02X DE=%02X%02X HL=%02X%02X "
		"IX=%04X IY=%04X SP=%04X I=%02X IFF=%d IM=%d R=%ld\n",
		PC, A, F, B, C, D, E, H, L, IX, IY, SP, I, IFF, int_mode, rnow);

	/* The instructions, oldest first.  The bytes and the disassembly come from
	 * memory as it is now, so they can differ where code was changed or loaded. */
	n = h_flag ? HISIZE : h_next;
	start = h_flag ? h_next : 0;
	io_n = io_wrapped ? TZT_IO_N : io_next;
	io_start = io_wrapped ? io_next : 0;

	/* first the I/O that is older than the history (no instruction to go with) */
	fprintf(f, "--- I/O older than the history window ---\n");
	for (k = 0; k < io_n; k++) {
		const struct tzt_ev *e = &io_ring[(io_start + k) % TZT_IO_N];
		if (rnow - e->r >= n) {
			fprintf(f, "  %8ld ago PC=%04X", rnow - e->r, e->pc);
			put_io(f, e);
		}
	}

	fprintf(f, "--- last %d instructions (oldest first; -N = N before now) ---\n", n);
	fprintf(f, "   -N  PC    bytes        instruction          AF   BC   DE   HL   IX   IY   SP\n");
	disass_silent = 1;
	for (i = 0; i < n; i++) {
		int slot = (start + i) % HISIZE;
		struct history *h = &his[slot];
		char txt[40];
		unsigned char *q;

		p = mem_base() + h->h_adr;
		q = p;
		disass(Z80, &q, h->h_adr, mem_base());
		strncpy(txt, Disass_Str, sizeof(txt) - 1);
		txt[sizeof(txt) - 1] = 0;
		txt[strcspn(txt, "\n")] = 0;
		fprintf(f, "%5d  %04X  %02X %02X %02X %02X  %-20s %04X %04X %04X %04X %04X %04X %04X\n",
			n - i, h->h_adr,
			getmem(h->h_adr), getmem((WORD) (h->h_adr + 1)),
			getmem((WORD) (h->h_adr + 2)), getmem((WORD) (h->h_adr + 3)),
			txt, h->h_af, h->h_bc, h->h_de, h->h_hl, h->h_ix, h->h_iy, h->h_sp);
		/* A slot is used again after HISIZE instructions, so check the age
		 * too.  This line is n-i instructions ago, and R had not moved on yet
		 * during it, so the event is about n-i-1 old (+-1 is allowed). */
		for (k = 0; k < io_n; k++) {
			const struct tzt_ev *e = &io_ring[(io_start + k) % TZT_IO_N];
			long age = rnow - e->r;
			if (e->slot == slot && age >= n - i - 2 && age <= n - i)
				put_io(f, e);
		}
	}
	disass_silent = 0;

	/* The state of the kernel.  0x8400 = pid_tbl / sp_tbl / VFS / KW_BLOCKED /
	 * KW_WAKEPEND / out_route / kpipe and more (src/kmem.h). */
	fprintf(f, "--- memory 0x8300-0x85FF (kmem: cmdtbl / pid_tbl / KW_*) ---\n");
	for (i = 0x8300; i < 0x8600; i += 16) {
		fprintf(f, "%04X:", i);
		for (k = 0; k < 16; k++)
			fprintf(f, " %02X", getmem((WORD) (i + k)));
		fprintf(f, "\n");
	}
	fprintf(f, "--- stack SP=%04X ---\n", SP);
	for (i = 0; i < 32; i += 16) {
		fprintf(f, "%04X:", (WORD) (SP + i));
		for (k = 0; k < 16; k++)
			fprintf(f, " %02X", getmem((WORD) (SP + i + k)));
		fprintf(f, "\n");
	}
	fclose(f);
	fprintf(stderr, "\r\nz80boardsim: trace written (%s) -> %s\r\n", why, TZT_LOG);
}

/* a trigger that is not fatal: keep the reason, dump after after_n instructions */
static void arm(const char *why)
{
	if (pending || dumps >= TZT_MAX_DUMPS)
		return;
	pending = 1;
	strncpy(pending_why, why, sizeof(pending_why) - 1);
	pending_why[sizeof(pending_why) - 1] = 0;
	pending_slot = (cur_slot() + after_n) % HISIZE;
	if (after_n == 0) {
		pending = 0;
		dump(pending_why);
	}
}

void tzt_poll(void)
{
	if (sig_req) {
		sig_req = 0;
		dump("SIGUSR1");
	}
	if (pending && cur_slot() == pending_slot) {
		pending = 0;
		dump(pending_why);
	}
}

void tzt_fetch0(void)
{
	char why[128];

	/* PC=0 at the start is normal.  Later it is like a reset.  At most
	 * TZT_PER_KIND of each kind, so that the log does not fill up. */
	if (R < 16 || n_fetch0 >= TZT_PER_KIND || pending)
		return;
	n_fetch0++;
	snprintf(why, sizeof(why),
		 "PC reached 0x0000 (reset-like) after R=%ld; previous PC in history", R);
	arm(why);
}

void tzt_romwrite(WORD addr, BYTE data)
{
	char why[128];

	if (n_romwr >= TZT_PER_KIND || pending)
		return;
	n_romwr++;
	snprintf(why, sizeof(why), "write to ROM area %04X <- %02X at PC~%04X",
		 addr, data, his[cur_slot()].h_adr);
	arm(why);
}

void tzt_cpu_stopped(void)
{
	char why[128];

	if (!tzt_on)
		return;
	switch (cpu_error) {
	case OPTRAP1:
	case OPTRAP2:
	case OPTRAP4:
		snprintf(why, sizeof(why), "Op-code trap (cpu_error=%d) PC=%04X", cpu_error, PC);
		break;
	case INTERROR:
		snprintf(why, sizeof(why), "unsupported bus data during INT: %02X", int_data);
		break;
	case IOERROR:
		snprintf(why, sizeof(why), "fatal I/O error at %04X", PC);
		break;
	case OPHALT:
		snprintf(why, sizeof(why), "HALT at %04X", PC - 1);
		break;
	default:
		return;
	}
	pending = 0;
	dump(why);
}
