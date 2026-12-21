/*

    6502 - 6502 emulation

    Copyright (C) 2027  Ian Cowburn <deathstation9000@gmail.com>

    This program is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation; either version 3 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program; if not, see <http://www.gnu.org/licenses/>

    -------------------------------------------------------------------------

    6502 implmentation

*/
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <limits.h>
#include <stdarg.h>

#include "6502.h"


/* ---------------------------------------- MACROS
*/
#define MAX_PER_CALLBACK        10
#define TRUE                    1
#define FALSE                   0

#define CALLBACK(c,r,d)	do						\
			{						\
			    for(int f = 0; f < MAX_PER_CALLBACK; f++)	\
			    {						\
				if ((c)->callback[r][f])		\
				{					\
				    (c)->last_cb &=			\
					(c)->callback[r][f](cpu,d);	\
				}					\
			    }						\
			} while(0)

/* ---------------------------------------- PRIVATE DATA AND TYPES
*/
typedef struct C6502
{
    C6502Word		PC;
    C6502Byte		A;
    C6502Byte		X;
    C6502Byte		Y;
    C6502Byte		SP;
    C6502Byte		SR;

    C6502Val		cycles;
    C6502Val		timer[e6502_NO_TIMERS];
    C6502ReadMemory	mread;
    C6502WriteMemory	mwrite;
    C6502ReadMemory	disread;
    C6502Callback	callback[e6502_NO_CALLBACK][MAX_PER_CALLBACK];
    C6502Label		*labels;
    int			last_cb;

    int			raise;
    int			nmi;

    char		disassem[128];
} C6502;

typedef struct
{
    char		opcode[128];
    char		args[128];
} DisassemblyStore;

typedef	void		(*OpcodeFunc)(C6502 *cpu, C6502Byte opcode);

typedef	void		(*DisassembleFunc)(C6502 *cpu,
					   C6502Byte opcode,
					   C6502Word *pc,
					   DisassemblyStore *store);



/* ---------------------------------------- OPCODE FUNCTIONS
*/


/* ---------------------------------------- DISASSEMBLY FUNCTIONS
*/



/* ---------------------------------------- FUNCTION TABLES
*/
static OpcodeFunc	opcode_table[256];
static DisassembleFunc	disassemble_table[256];


/* ---------------------------------------- PRIVATE FUNCTIONS
*/
static void InitTables(C6502Exit exit_routine)
{
    static int init = FALSE;

    if (init)
    {
    	return;
    }

    init = TRUE;

    if (CHAR_BIT != 8)
    {
    	exit_routine("CPU expects char to be 8-bits");
    }

    if (sizeof(C6502Word) != 2)
    {
    	exit_routine("CPU expects word to be 16-bits");
    }

    /* TODO */
}

static void C6502_CheckInterrupt(C6502 *cpu)
{
    /* TODO */
}


/* ---------------------------------------- INTERFACES
*/
C6502     *C6502Init(C6502ReadMemory read_memory,
                     C6502WriteMemory write_memory,
                     C6502ReadMemory read_for_disassem,
		     C6502Exit exit_routine)
{
    C6502 *cpu;
    int f;
    int r;

    InitTables(exit_routine);

    cpu = malloc(sizeof *cpu);

    if (cpu)
    {
	cpu->mread = read_memory;
	cpu->mwrite = write_memory;
	cpu->disread = read_for_disassem;

	for(f = 0; f < e6502_NO_CALLBACK; f++)
	    for(r = 0; r < MAX_PER_CALLBACK; r++)
		cpu->callback[f][r] = NULL;

	C6502Reset(cpu);
    }

    return cpu;
}


void C6502Reset(C6502 *cpu)
{
    cpu->cycles = 0;
    cpu->timer[e6502_TIMER_1] = 0;
    cpu->timer[e6502_TIMER_2] = 0;
    cpu->timer[e6502_TIMER_3] = 0;

    cpu->PC = cpu->mread(cpu, 0xfffc) | (C6502Word)cpu->mread(cpu, 0xfffd) << 8;

    /* The values are actually largely random, except for I being set.
    */
    cpu->A = 0;
    cpu->X = 0;
    cpu->Y = 0;
    cpu->SP = 0xff;
    cpu->SR = e6502_InterruptDisable;

    cpu->raise = FALSE;
    cpu->nmi = FALSE;
}


C6502Val C6502Cycles(C6502 *cpu)
{
    return cpu->cycles;
}


void C6502ResetCycles(C6502 *cpu, C6502Val cycles)
{
    cpu->cycles = cycles;
}


C6502Word C6502PC(C6502 *cpu)
{
    return cpu->PC;
}


void C6502SetPC(C6502 *cpu, C6502Word pc)
{
    cpu->PC = pc;
}


C6502Val C6502GetTimer(C6502 *cpu, C6502Timer timer)
{
    return cpu->timer[timer];
}


void C6502SetTimer(C6502 *cpu, C6502Timer timer, C6502Val cycles)
{
    cpu->timer[timer] = cycles;
}


int C6502LodgeCallback(C6502 *cpu,
                       C6502CallbackReason reason,
                       C6502Callback callback)
{
    int f;

    for(f = 0; f < MAX_PER_CALLBACK; f++)
    {
    	if (!cpu->callback[reason][f])
	{
	    cpu->callback[reason][f] = callback;
	    return TRUE;
	}
    }

    return FALSE;
}


void C6502RemoveCallback(C6502 *cpu,
                         C6502CallbackReason reason,
                         C6502Callback callback)
{
    int f;

    for(f = 0; f < MAX_PER_CALLBACK; f++)
    {
    	if (cpu->callback[reason][f] == callback)
	{
	    cpu->callback[reason][f] = NULL;
	}
    }
}


void C6502Interrupt(C6502 *cpu)
{
    cpu->raise = TRUE;
    cpu->nmi = FALSE;
}


void C6502NMI(C6502 *cpu)
{
    cpu->raise = TRUE;
    cpu->nmi = TRUE;
}


int C6502SingleStep(C6502 *cpu)
{
    C6502Byte opcode;
    C6502_CheckInterrupt(cpu);

    CALLBACK(cpu, e6502_Instruction, cpu->cycles);

    opcode = cpu->mread(cpu, cpu->PC++);

    return cpu->last_cb;
}


void C6502Exec(C6502 *cpu)
{
    while (C6502SingleStep(cpu));
}


void C6502SetLabels(C6502 *cpu, C6502Label labels[])
{
    cpu->labels = labels;
}


const char *C6502Disassemble(C6502 *cpu, C6502Word *pc)
{
    DisassemblyStore store = {0};
    C6502Word opc;
    C6502Word npc;
    C6502Byte op;

    opc = *pc;
    op = cpu->disread(cpu, *(pc)++);
    disassemble_table[op](cpu, op, pc, &store);
    npc = *pc;

    snprintf(cpu->disassem, sizeof cpu->disassem, "%4.4x: %-5s%-40s ;",
				(unsigned)opc, store.opcode, store.args);

    for(int f = 0; f < 5 && opc != npc; f++)
    {
    	char s[8];

	snprintf(s, sizeof s, " %2.2x", (unsigned)cpu->disread(cpu, opc++));
	strcat(cpu->disassem, s);
    }

    return cpu->disassem;
}


void C6502GetState(C6502 *cpu, C6502State *state)
{
}


void C6502SetState(C6502 *cpu, const C6502State *state)
{
}
