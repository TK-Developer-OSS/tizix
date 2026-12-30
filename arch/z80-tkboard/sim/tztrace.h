/*
 * tztrace.h - z80boardsim: a trace from before and after a crash (tizix #75)
 *
 *   TZSIM_TRACE=1 turns it on.  It records
 *     - instructions: the ring his[] of z80core (HISIZE of sim.h)
 *     - I/O: io_in, io_out and timer interrupt requests (a ring of TZT_IO_N)
 *   and appends them to z80boardsim_trace.log when
 *     1. the CPU stops, e.g. Op-code trap     (do_go in simctl.c -> tzt_cpu_stopped)
 *     2. it fetches from PC=0x0000 again      (like a reset on the board)
 *     3. something writes to 0x0000-0x7FFF    (ROM on the board; RAM here)
 *     4. SIGUSR1 comes                        (to look at a hang from outside)
 *   2 and 3 are not fatal, so it runs TZSIM_TRACE_AFTER more instructions
 *   (default 256) first; the log then has both before and after.
 *
 *   When it is off it costs one branch in memrdr/memwrt.
 */
#ifndef TZTRACE_H
#define TZTRACE_H

extern int tzt_on;			/* 1 with TZSIM_TRACE */

void tzt_init(void);
void tzt_fetch0(void);			/* a fetch from PC=0 (from memory.h) */
void tzt_romwrite(WORD addr, BYTE data);	/* a write to the ROM area (from memory.h) */
void tzt_poll(void);			/* a dump that is due (from memory.h, each instruction) */
void tzt_io(char kind, BYTE port, BYTE data);	/* 'I' 'O' 'T' (from iosim.c) */
void tzt_cpu_stopped(void);		/* after do_go (from simctl.c) */

#endif
