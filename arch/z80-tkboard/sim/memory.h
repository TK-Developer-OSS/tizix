/*
 * Z80SIM  -  a Z80-CPU simulator
 *
 * Copyright (C) 2016-2019 by Udo Munk
 *
 * This module implements memory management for z80sim
 *
 * History:
 * 22-NOV-16 stuff moved to here for further improvements
 * 03-FEB-17 added ROM initialisation
 * 15-AUG-17 don't use macros, use inline functions that coerce appropriate
 * 04-NOV-19 add functions for direct memory access
 */

#include "tztrace.h"

extern void init_memory(void), init_rom(void);
extern BYTE memory[];

/*
 * memory access for the CPU cores
 *
 * tizix #75: with TZSIM_TRACE, tell tztrace about writes to the ROM area
 * (0x0000-0x7FFF) and fetches from PC=0 (sim1.c fetches with memrdr(PC++), so
 * addr==0 and PC==1 then).  When it is off this costs one branch.
 */
static inline void memwrt(WORD addr, BYTE data)
{
	if (tzt_on && addr < 0x8000)
		tzt_romwrite(addr, data);
	memory[addr] = data;
}

static inline BYTE memrdr(WORD addr)
{
	if (tzt_on) {
		tzt_poll();
		if (addr == 0 && PC == 1)
			tzt_fetch0();
	}
	return(memory[addr]);
}

/*
 * memory access for DMA devices which request bus from CPU
 */
static inline void dma_write(WORD addr, BYTE data)
{
	memory[addr] = data;
}

static inline BYTE dma_read(WORD addr)
{
	return(memory[addr]);
}

/*
 * direct memory access for simulation frame, video logic, etc.
 */
static inline void putmem(WORD addr, BYTE data)
{
	memory[addr] = data;
}

static inline BYTE getmem(WORD addr)
{
	return(memory[addr]);
}

/*
 * return memory base pointer for the simulation frame
 */
#define mem_base() (&memory[0])
