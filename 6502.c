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
    C6502Byte		P;
    C6502Byte		S;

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


typedef enum
{
    eImplied,
    eByte,
    eWord,
    eRelative
} DisassemblyArgument;


typedef struct
{
    const char		*format;
    DisassemblyArgument	argtype;
} DisassemblyOpcode;


typedef	void		(*OpcodeFunc)(C6502 *cpu);


static DisassemblyOpcode disassembly_opcode[256] =
{
    {/* 00 */   "brk",                  eImplied},
    {/* 01 */   "ora ($%2.2x,x)",       eByte},
    {/* 02 */   "jam",                  eImplied},
    {/* 03 */   "slo ($%2.2x,x)",       eByte},
    {/* 04 */   "nop $%2.2x",           eByte},
    {/* 05 */   "ora $%2.2x",           eByte},
    {/* 06 */   "asl $%2.2x",           eByte},
    {/* 07 */   "slo $%2.2x",           eByte},
    {/* 08 */   "php",                  eImplied},
    {/* 09 */   "ora #$%2.2x",          eByte},
    {/* 0a */   "asl a",                eImplied},
    {/* 0b */   "anc #$%2.2x",          eByte},
    {/* 0c */   "nop $%4.4x",           eWord},
    {/* 0d */   "ora $%4.4x",           eWord},
    {/* 0e */   "asl $%4.4x",           eWord},
    {/* 0f */   "slo $%4.4x",           eWord},

    {/* 10 */   "bpl $%4.4x",           eRelative},
    {/* 11 */   "ora ($%2.2x),y",       eByte},
    {/* 12 */   "jam",                  eImplied},
    {/* 13 */   "slo ($%2.2x),y",       eByte},
    {/* 14 */   "nop $%2.2x,x",         eByte},
    {/* 15 */   "ora $%2.2x,x",         eByte},
    {/* 16 */   "asl $%2.2x,x",         eByte},
    {/* 17 */   "slo $%2.2x,x",         eByte},
    {/* 18 */   "clc",                  eImplied},
    {/* 19 */   "ora $%4.4x,y",         eWord},
    {/* 1a */   "nop",                  eImplied},
    {/* 1b */   "slo $%4.4x,y",         eWord},
    {/* 1c */   "nop $%4.4x,x",         eWord},
    {/* 1d */   "ora $%4.4x,x",         eWord},
    {/* 1e */   "asl $%4.4x,x",         eWord},
    {/* 1f */   "slo $%4.4x,x",         eWord},

    {/* 20 */   "jsr $%4.4x",           eWord},
    {/* 21 */   "and ($%2.2x,x)",       eByte},
    {/* 22 */   "jam",                  eImplied},
    {/* 23 */   "rla ($%2.2x,x)",       eByte},
    {/* 24 */   "bit $%2.2x",           eByte},
    {/* 25 */   "and $%2.2x",           eByte},
    {/* 26 */   "rol $%2.2x",           eByte},
    {/* 27 */   "rla $%2.2x",           eByte},
    {/* 28 */   "plp",                  eImplied},
    {/* 29 */   "and #$%2.2x",          eByte},
    {/* 2a */   "rol a",                eImplied},
    {/* 2b */   "anc2 #$%2.2x",         eByte},
    {/* 2c */   "bit $%4.4x",           eWord},
    {/* 2d */   "and $%4.4x",           eWord},
    {/* 2e */   "rol $%4.4x",           eWord},
    {/* 2f */   "rla $%4.4x",           eWord},

    {/* 30 */   "bmi $%4.4x",           eRelative},
    {/* 31 */   "and ($%2.2x),y",       eByte},
    {/* 32 */   "jam",                  eImplied},
    {/* 33 */   "rla ($%2.2x),y",       eByte},
    {/* 34 */   "nop $%2.2x,x",         eByte},
    {/* 35 */   "and $%2.2x,x",         eByte},
    {/* 36 */   "rol $%2.2x,x",         eByte},
    {/* 37 */   "rla $%2.2x,x",         eByte},
    {/* 38 */   "sec",                  eImplied},
    {/* 39 */   "and $%4.4x,y",         eWord},
    {/* 3a */   "nop",                  eImplied},
    {/* 3b */   "rla $%4.4x,y",         eWord},
    {/* 3c */   "nop $%4.4x,x",         eWord},
    {/* 3d */   "and $%4.4x,x",         eWord},
    {/* 3e */   "rol $%4.4x,x",         eWord},
    {/* 3f */   "rla $%4.4x,x",         eWord},

    {/* 40 */   "rti",                  eImplied},
    {/* 41 */   "eor ($%2.2x,x)",       eByte},
    {/* 42 */   "jam",                  eImplied},
    {/* 43 */   "sre ($%2.2x,x)",       eByte},
    {/* 44 */   "nop $%2.2x",           eByte},
    {/* 45 */   "eor $%2.2x",           eByte},
    {/* 46 */   "lsr $%2.2x",           eByte},
    {/* 47 */   "sre $%2.2x",           eByte},
    {/* 48 */   "pha",                  eImplied},
    {/* 49 */   "eor #$%2.2x",          eByte},
    {/* 4a */   "lsr a",                eImplied},
    {/* 4b */   "alr #$%2.2x",          eByte},
    {/* 4c */   "jmp $%4.4x",           eWord},
    {/* 4d */   "eor $%4.4x",           eWord},
    {/* 4e */   "lsr $%4.4x",           eWord},
    {/* 4f */   "sre $%4.4x",           eWord},

    {/* 50 */   "bvc $%4.4x",           eRelative},
    {/* 51 */   "eor ($%2.2x),y",       eByte},
    {/* 52 */   "jam",                  eImplied},
    {/* 53 */   "sre ($%2.2x),y",       eByte},
    {/* 54 */   "nop $%2.2x,x",         eByte},
    {/* 55 */   "eor $%2.2x,x",         eByte},
    {/* 56 */   "lsr $%2.2x,x",         eByte},
    {/* 57 */   "sre $%2.2x,x",         eByte},
    {/* 58 */   "cli",                  eImplied},
    {/* 59 */   "eor $%4.4x,y",         eWord},
    {/* 5a */   "nop",                  eImplied},
    {/* 5b */   "sre $%4.4x,y",         eWord},
    {/* 5c */   "nop $%4.4x,x",         eWord},
    {/* 5d */   "eor $%4.4x,x",         eWord},
    {/* 5e */   "lsr $%4.4x,x",         eWord},
    {/* 5f */   "sre $%4.4x,x",         eWord},

    {/* 60 */   "rts",                  eImplied},
    {/* 61 */   "adc ($%2.2x,x)",       eByte},
    {/* 62 */   "jam",                  eImplied},
    {/* 63 */   "rra ($%2.2x,x)",       eByte},
    {/* 64 */   "nop $%2.2x",           eByte},
    {/* 65 */   "adc $%2.2x",           eByte},
    {/* 66 */   "ror $%2.2x",           eByte},
    {/* 67 */   "rra $%2.2x",           eByte},
    {/* 68 */   "pla",                  eImplied},
    {/* 69 */   "adc #$%2.2x",          eByte},
    {/* 6a */   "ror a",                eImplied},
    {/* 6b */   "arr #$%2.2x",          eByte},
    {/* 6c */   "jmp ($%4.4x)",         eWord},
    {/* 6d */   "adc $%4.4x",           eWord},
    {/* 6e */   "ror $%4.4x",           eWord},
    {/* 6f */   "rra $%4.4x",           eWord},

    {/* 70 */   "bvs $%4.4x",           eRelative},
    {/* 71 */   "adc ($%2.2x),y",       eByte},
    {/* 72 */   "jam",                  eImplied},
    {/* 73 */   "rra ($%2.2x),y",       eByte},
    {/* 74 */   "nop $%2.2x,x",         eByte},
    {/* 75 */   "adc $%2.2x,x",         eByte},
    {/* 76 */   "ror $%2.2x,x",         eByte},
    {/* 77 */   "rra $%2.2x,x",         eByte},
    {/* 78 */   "sei",                  eImplied},
    {/* 79 */   "adc $%4.4x,y",         eWord},
    {/* 7a */   "nop",                  eImplied},
    {/* 7b */   "rra $%4.4x,y",         eWord},
    {/* 7c */   "nop $%4.4x,x",         eWord},
    {/* 7d */   "adc $%4.4x,x",         eWord},
    {/* 7e */   "ror $%4.4x,x",         eWord},
    {/* 7f */   "rra $%4.4x,x",         eWord},

    {/* 80 */   "nop #$%2.2x",          eByte},
    {/* 81 */   "sta ($%2.2x,x)",       eByte},
    {/* 82 */   "nop #$%2.2x",          eByte},
    {/* 83 */   "sax ($%2.2x,x)",       eByte},
    {/* 84 */   "sty $%2.2x",           eByte},
    {/* 85 */   "sta $%2.2x",           eByte},
    {/* 86 */   "stx $%2.2x",           eByte},
    {/* 87 */   "sax $%2.2x",           eByte},
    {/* 88 */   "dey",                  eImplied},
    {/* 89 */   "nop #$%2.2x",          eByte},
    {/* 8a */   "txa",                  eImplied},
    {/* 8b */   "ane #$%2.2x",          eByte},
    {/* 8c */   "sty $%4.4x",           eWord},
    {/* 8d */   "sta $%4.4x",           eWord},
    {/* 8e */   "stx $%4.4x",           eWord},
    {/* 8f */   "sax $%4.4x",           eWord},

    {/* 90 */   "bcc $%4.4x",           eRelative},
    {/* 91 */   "sta ($%2.2x),y",       eByte},
    {/* 92 */   "jam",                  eImplied},
    {/* 93 */   "sha ($%2.2x),y",       eByte},
    {/* 94 */   "sty $%2.2x,x",         eByte},
    {/* 95 */   "sta $%2.2x,x",         eByte},
    {/* 96 */   "stx $%2.2x,y",         eByte},
    {/* 97 */   "sax $%2.2x,y",         eByte},
    {/* 98 */   "tya",                  eImplied},
    {/* 99 */   "sta $%4.4x,y",         eWord},
    {/* 9a */   "txs",                  eImplied},
    {/* 9b */   "tas $%4.4x,y",         eWord},
    {/* 9c */   "shy $%4.4x,x",         eWord},
    {/* 9d */   "sta $%4.4x,x",         eWord},
    {/* 9e */   "shx $%4.4x,y",         eWord},
    {/* 9f */   "sha $%4.4x,y",         eWord},

    {/* a0 */   "ldy #$%2.2x",          eByte},
    {/* a1 */   "lda ($%2.2x,x)",       eByte},
    {/* a2 */   "ldx #$%2.2x",          eByte},
    {/* a3 */   "lax ($%2.2x,x)",       eByte},
    {/* a4 */   "ldy $%2.2x",           eByte},
    {/* a5 */   "lda $%2.2x",           eByte},
    {/* a6 */   "ldx $%2.2x",           eByte},
    {/* a7 */   "lax $%2.2x",           eByte},
    {/* a8 */   "tay",                  eImplied},
    {/* a9 */   "lda #$%2.2x",          eByte},
    {/* aa */   "tax",                  eImplied},
    {/* ab */   "lxa #$%2.2x",          eByte},
    {/* ac */   "ldy $%4.4x",           eWord},
    {/* ad */   "lda $%4.4x",           eWord},
    {/* ae */   "ldx $%4.4x",           eWord},
    {/* af */   "lax $%4.4x",           eWord},

    {/* b0 */   "bcs $%4.4x",           eRelative},
    {/* b1 */   "lda ($%2.2x),y",       eByte},
    {/* b2 */   "jam",                  eImplied},
    {/* b3 */   "lax ($%2.2x),y",       eByte},
    {/* b4 */   "ldy $%2.2x,x",         eByte},
    {/* b5 */   "lda $%2.2x,x",         eByte},
    {/* b6 */   "ldx $%2.2x,y",         eByte},
    {/* b7 */   "lax $%2.2x,y",         eByte},
    {/* b8 */   "clv",                  eImplied},
    {/* b9 */   "lda $%4.4x,y",         eWord},
    {/* ba */   "tsx",                  eImplied},
    {/* bb */   "las $%4.4x,y",         eWord},
    {/* bc */   "ldy $%4.4x,x",         eWord},
    {/* bd */   "lda $%4.4x,x",         eWord},
    {/* be */   "ldx $%4.4x,y",         eWord},
    {/* bf */   "lax $%4.4x,y",         eWord},

    {/* c0 */   "cpy #$%2.2x",          eByte},
    {/* c1 */   "cmp ($%2.2x,x)",       eByte},
    {/* c2 */   "nop #$%2.2x",          eByte},
    {/* c3 */   "dcp ($%2.2x,x)",       eByte},
    {/* c4 */   "cpy $%2.2x",           eByte},
    {/* c5 */   "cmp $%2.2x",           eByte},
    {/* c6 */   "dec $%2.2x",           eByte},
    {/* c7 */   "dcp $%2.2x",           eByte},
    {/* c8 */   "iny",                  eImplied},
    {/* c9 */   "cmp #$%2.2x",          eByte},
    {/* ca */   "dex",                  eImplied},
    {/* cb */   "sbx #$%2.2x",          eByte},
    {/* cc */   "cpy $%4.4x",           eWord},
    {/* cd */   "cmp $%4.4x",           eWord},
    {/* ce */   "dec $%4.4x",           eWord},
    {/* cf */   "dcp $%4.4x",           eWord},

    {/* d0 */   "bne $%4.4x",           eRelative},
    {/* d1 */   "cmp ($%2.2x),y",       eByte},
    {/* d2 */   "jam",                  eImplied},
    {/* d3 */   "dcp ($%2.2x),y",       eByte},
    {/* d4 */   "nop $%2.2x,x",         eByte},
    {/* d5 */   "cmp $%2.2x,x",         eByte},
    {/* d6 */   "dec $%2.2x,x",         eByte},
    {/* d7 */   "dcp $%2.2x,x",         eByte},
    {/* d8 */   "cld",                  eImplied},
    {/* d9 */   "cmp $%4.4x,y",         eWord},
    {/* da */   "nop",                  eImplied},
    {/* db */   "dcp $%4.4x,y",         eWord},
    {/* dc */   "nop $%4.4x,x",         eWord},
    {/* dd */   "cmp $%4.4x,x",         eWord},
    {/* de */   "dec $%4.4x,x",         eWord},
    {/* df */   "dcp $%4.4x,x",         eWord},

    {/* e0 */   "cpx #$%2.2x",          eByte},
    {/* e1 */   "sbc ($%2.2x,x)",       eByte},
    {/* e2 */   "nop #$%2.2x",          eByte},
    {/* e3 */   "isc ($%2.2x,x)",       eByte},
    {/* e4 */   "cpx $%2.2x",           eByte},
    {/* e5 */   "sbc $%2.2x",           eByte},
    {/* e6 */   "inc $%2.2x",           eByte},
    {/* e7 */   "isc $%2.2x",           eByte},
    {/* e8 */   "inx",                  eImplied},
    {/* e9 */   "sbc #$%2.2x",          eByte},
    {/* ea */   "nop",                  eImplied},
    {/* eb */   "usbc #$%2.2x",         eByte},
    {/* ec */   "cpx $%4.4x",           eWord},
    {/* ed */   "sbc $%4.4x",           eWord},
    {/* ee */   "inc $%4.4x",           eWord},
    {/* ef */   "isc $%4.4x",           eWord},

    {/* f0 */   "beq $%4.4x",           eRelative},
    {/* f1 */   "sbc ($%2.2x),y",       eByte},
    {/* f2 */   "jam",                  eImplied},
    {/* f3 */   "isc ($%2.2x),y",       eByte},
    {/* f4 */   "nop $%2.2x,x",         eByte},
    {/* f5 */   "sbc $%2.2x,x",         eByte},
    {/* f6 */   "inc $%2.2x,x",         eByte},
    {/* f7 */   "isc $%2.2x,x",         eByte},
    {/* f8 */   "sed",                  eImplied},
    {/* f9 */   "sbc $%4.4x,y",         eWord},
    {/* fa */   "nop",                  eImplied},
    {/* fb */   "isc $%4.4x,y",         eWord},
    {/* fc */   "nop $%4.4x,x",         eWord},
    {/* fd */   "sbc $%4.4x,x",         eWord},
    {/* fe */   "inc $%4.4x,x",         eWord},
    {/* ff */   "isc $%4.4x,x",         eWord},
};


static C6502Byte	zs_table[256];


/* ---------------------------------------- OPCODE MACROS
*/
#define IRQVEC		0xfffe
#define NMIVEC		0xfffa
#define RESETVEC	0xfffc

#define HIBYTE(w)	((w)>>8)
#define LOBYTE(w)	((w)&0xff)

#define SET(v,b)	(v) |= (b)
#define CLR(v,b)	(v) &= ~(b)

#define DPAGE(a,b)	(((a) & 0xff00) != ((b) & 0xff00))

#define TSTATE(cpu,c)	cpu->cycles += c

#define SET_Z(cpu, val)							\
			do						\
			{						\
			    if (val)					\
			    {						\
			    	CLR(cpu->P, e6502_Zero);		\
			    }						\
			    else					\
			    {						\
			    	SET(cpu->P, e6502_Zero);		\
			    }						\
			} while(0)

#define SET_S(cpu, val)	do						\
			{						\
			    if ((val) & 0x80)				\
			    {						\
			    	SET(cpu->P, e6502_Negative);		\
			    }						\
			    else					\
			    {						\
			    	CLR(cpu->P, e6502_Negative);		\
			    }						\
			} while(0)

#define SET_V(cpu, con)	do						\
			{						\
			    if (con)					\
			    {						\
			    	SET(cpu->P, e6502_Overflow);		\
			    }						\
			    else					\
			    {						\
			    	CLR(cpu->P, e6502_Overflow);		\
			    }						\
			} while(0)

#define SET_C(cpu, con)	do						\
			{						\
			    if (con)					\
			    {						\
			    	SET(cpu->P, e6502_Carry);		\
			    }						\
			    else					\
			    {						\
			    	CLR(cpu->P, e6502_Carry);		\
			    }						\
			} while(0)

#define SETSZ(cpu, val)							\
    cpu->P = cpu->P & ~(e6502_Zero|e6502_Negative) | zs_table[val]


#define PUSH(cpu, val)							\
    cpu->mwrite(cpu, 0x100 + cpu->S--, val)				\


#define POP(cpu)							\
    cpu->mread(cpu, 0x100 + ++cpu->S)					\


#define FETCHB(cpu)							\
    cpu->mread(cpu, cpu->PC++)

#define FETCHW(cpu)							\
    (cpu->PC += 2, (C6502Word)cpu->mread(cpu, cpu->PC - 2) | 		\
    			(C6502Word)cpu->mread(cpu, cpu->PC - 1) << 8)

#define PEEKW(cpu, a)							\
    (cpu->mread(cpu, a) | (C6502Word)cpu->mread(cpu, a + 1) << 8)

#define CARRY(cpu)							\
    (cpu->P & e6502_Carry)


#define ADCMACRO(cpu,val)						\
    do									\
    {									\
	if (cpu->P & e6502_Decimal)					\
	{								\
	    C6502Word carry = CARRY(cpu);				\
	    C6502Word lo, hi, sum;					\
									\
	    lo = (cpu->A & 0x0f) + ((val) & 0x0f) + carry;		\
									\
	    if (lo > 0x09)						\
	    {								\
	    	lo += 0x06;						\
	    }								\
									\
	    hi = (cpu->A & 0xf0) + ((val) & 0xf0) +			\
	    		(lo > 0x0f ? 0x10 : 0x00);			\
	    sum = (C6502Word)cpu->A + (C6502Word)(val) + carry;		\
									\
	    SET_Z(cpu, (sum & 0xff) == 0);				\
	    SET_S(cpu, hi & 0x80);					\
	    SET_V(cpu, (~(cpu->A ^ (val)) & (cpu->A ^ hi) & 0x80));	\
									\
	    if (hi > 0x90)						\
	    {								\
	    	hi += 0x60;						\
	    }								\
									\
	    SET_C(cpu, hi > 0xff);					\
	    cpu->A = (hi & 0xf0) | (lo & 0x0f);				\
	}								\
	else								\
	{								\
	    C6502Word w;						\
	    int r;							\
									\
	    w=(C6502Word)cpu->A+(C6502Word)val+CARRY(cpu);		\
									\
	    SETSZ(cpu, w&0xff);						\
	    r = (C6502Relative)cpu->A + (C6502Relative)val + CARRY(cpu);\
	    SET_V(cpu, r < -128 || r > 127);				\
	    SET_C(cpu, w&0x100);					\
									\
	    cpu->A=(C6502Byte)w;					\
	}								\
    } while(0)


#define ANDMACRO(cpu,val)						\
    do									\
    {									\
	cpu->A&=val;							\
	SETSZ(cpu, cpu->A);						\
    } while(0)


#define ASLMACRO(cpu,val)						\
    do									\
    {									\
	SET_C(cpu, val&0x80);						\
	val=(val<<1)&0xff;						\
	SETSZ(cpu, val);						\
    } while(0)


#define BITMACRO(cpu,val)						\
    do									\
    {									\
	cpu->P = (cpu->P & 0x3f) | ((val) & 0xc0);			\
	SET_Z(cpu, cpu->A&val);						\
    } while(0)


#define CMPMACRO(cpu,val)						\
    do									\
    {									\
	C6502Word w;							\
	w=((C6502Word)cpu->A)-((C6502Word)val);				\
	SET_C(cpu, w<0x0100);						\
	SETSZ(cpu, w&0xff);						\
    } while(0)


#define CPXMACRO(cpu,val)						\
    do									\
    {									\
	C6502Word w;							\
	w=((C6502Word)cpu->X)-((C6502Word)val);				\
	SET_C(cpu, w<0x100);						\
	SETSZ(cpu, w&0xff);						\
    } while(0)


#define CPYMACRO(cpu,val)						\
    do									\
    {									\
	C6502Word w;							\
	w=((C6502Word)cpu->Y)-((C6502Word)val);				\
	SET_C(cpu, w<0x100);						\
	SETSZ(cpu, w&0xff);						\
    } while(0)


#define DECMACRO(cpu,val)						\
    do									\
    {									\
	val--;								\
	SETSZ(cpu, val);						\
    } while(0)


#define EORMACRO(cpu,val)						\
    do									\
    {									\
	cpu->A^=val;							\
	SETSZ(cpu, cpu->A);						\
    } while(0)


#define INCMACRO(cpu,val)						\
    do									\
    {									\
	val++;								\
	SETSZ(cpu, val);						\
    } while(0)


#define LDAMACRO(cpu,val)						\
    do									\
    {									\
	cpu->A=val;							\
	SETSZ(cpu, cpu->A);						\
    } while(0)


#define LDXMACRO(cpu,val)						\
    do									\
    {									\
	cpu->X=val;							\
	SETSZ(cpu, cpu->X);						\
    } while(0)


#define LDYMACRO(cpu,val)						\
    do									\
    {									\
	cpu->Y=val;							\
	SETSZ(cpu, cpu->Y);						\
    } while(0)


#define LSRMACRO(cpu,val)						\
    do									\
    {									\
	SET_C(cpu, val&0x01);						\
	val=(val>>1);							\
	SETSZ(cpu, val);						\
    } while(0)


#define ORAMACRO(cpu,val)						\
    do									\
    {									\
	cpu->A|=val;							\
	SETSZ(cpu, cpu->A);						\
    } while(0)


#define ROLMACRO(cpu,val)						\
    do									\
    {									\
	C6502Byte nc;							\
	nc=(val&0x80);							\
	val=(val<<1)|CARRY(cpu);					\
	SETSZ(cpu, val);						\
	SET_C(cpu, nc);							\
    } while(0)


#define RORMACRO(cpu,val)						\
    do									\
    {									\
	C6502Byte nc;							\
	nc=(val&0x01);							\
	val=(val>>1)|(CARRY(cpu) ? 0x80 : 0x00);			\
	SETSZ(cpu, val);						\
	SET_C(cpu, nc);							\
    } while(0)


#define SBCMACRO(cpu,val)						\
    do									\
    {									\
	C6502Byte carry = CARRY(cpu) ^ 1;				\
	C6502Word w;							\
	int r;								\
									\
	w=(C6502Word)cpu->A-(C6502Word)val-carry;			\
									\
	SETSZ(cpu, w&0xff);						\
	r = (C6502Relative)cpu->A - (C6502Relative)(val) - carry;	\
	SET_V(cpu, r < -128 || r > 127);				\
									\
	if (cpu->P & e6502_Decimal)					\
	{								\
	    if (((cpu->A&0x0f)-carry)<(val&0x0f))			\
		w-=6;							\
									\
	    if (w>0x99)							\
		w-=0x60;						\
	}								\
									\
	SET_C(cpu, w<0x100);						\
									\
	cpu->A=(C6502Byte)w;						\
    } while(0)


#define BRAMACRO(cpu,cond)						\
    do									\
    {									\
	C6502Relative r;						\
	C6502Word addr;							\
									\
	r=(C6502Relative)cpu->mread(cpu, cpu->PC++);			\
									\
	if ((cond))							\
	{								\
	    addr=cpu->PC+r;						\
	    if (DPAGE(cpu->PC,addr))					\
		TSTATE(cpu,4);						\
	    else							\
		TSTATE(cpu,3);						\
	    cpu->PC=addr;						\
	}								\
	else								\
	{								\
	    TSTATE(cpu,2);						\
	}								\
    } while(0)


/* UNDOCUMENTED COMMANDS
*/

#define ANCMACRO(cpu,val)						\
    do									\
    {									\
	cpu->A&=val;							\
	SETSZ(cpu, cpu->A);						\
	SET_C(cpu, cpu->A&0x80);					\
    } while(0)


#define ARRMACRO(cpu,val)						\
    do									\
    {									\
	C6502Word t1,t2;						\
									\
	t1=cpu->A&val;							\
									\
	if (cpu->P & e6502_Decimal)					\
	{								\
	    t2=t1|(CARRY(cpu)<<8);					\
	    t2>>=1;							\
									\
	    SET_S(cpu, CARRY(cpu));					\
	    SET_V(cpu, (t2^t1)&0x40);					\
									\
	    if (((t1&0xf)+(t1&0x1))>0x5)				\
		t2=(t2&0xf0)|((t2+0x6)&0xf);				\
									\
	    if (((t1&0xf0)+(t1&0x10))>0x50)				\
	    {								\
		t2=(t2&0x0f)|((t2+0x60)&0xf0);				\
		SET_C(cpu, 1);						\
	    }								\
	    else							\
		SET_C(cpu, 0);						\
									\
	    cpu->A=t2;							\
	    SETSZ(cpu, cpu->A);						\
	}								\
	else								\
	{								\
	    t1=t1|(CARRY(cpu)<<8);					\
	    t1>>=1;							\
									\
	    SET_C(cpu, t1&0x40);					\
	    SET_V(cpu, (t1&0x40)^((t1&0x20)<<1));			\
									\
	    cpu->A=t1;							\
	    SETSZ(cpu, cpu->A);						\
	}								\
    } while(0)


#define ASRMACRO(cpu,val)						\
    do									\
    {									\
	C6502Byte b;							\
									\
	b=cpu->A&val;							\
	SETSZ(cpu, cpu->A);						\
	SET_C(cpu, b&0x01);						\
	cpu->A=b>>1;							\
    } while(0)


#define DCPMACRO(cpu,val)						\
    do									\
    {									\
	val--;								\
	SETSZ(cpu, cpu->A-val);						\
	SET_C(cpu, cpu->A>=val);					\
    } while(0)


#define ISBMACRO(cpu,val)						\
    do									\
    {									\
	val++;								\
	SBCMACRO(cpu,val);						\
    } while(0)


#define LASMACRO(cpu,val)						\
    do									\
    {									\
	cpu->A = cpu->X = cpu->S = (cpu->S&val);			\
	SETSZ(cpu, cpu->A);						\
    } while(0)


#define LAXMACRO(cpu,val)						\
    do									\
    {									\
	cpu->A=cpu->X=val;						\
	SETSZ(cpu, cpu->A);						\
    } while(0)


#define RLAMACRO(cpu,val)						\
    do									\
    {									\
	C6502Byte nc;							\
									\
	nc=(val&0x80);							\
	val=(val<<1)|CARRY(cpu);					\
	cpu->A&=val;							\
	SET_C(cpu, nc);							\
	SETSZ(cpu, cpu->A);						\
    } while(0)


#define RRAMACRO(cpu,val)						\
    do									\
    {									\
	C6502Byte nc;							\
									\
	nc=(val&0x01);							\
	val=(val>>1)|(CARRY(cpu)<<7);					\
	cpu->A&=val;							\
	SET_C(cpu, nc);							\
	ADCMACRO(cpu,val);						\
    } while(0)


#define SAXMACRO(cpu,val)						\
    val=cpu->A&cpu->X							\


#define SHAMACRO(cpu,val)						\
    val=cpu->A&cpu->X&((val+cpu->Y)>>8+1);				\


#define SLOMACRO(cpu,val)						\
    do									\
    {									\
	SET_C(cpu, val&0x80);						\
	val<<=1;							\
	cpu->A|=val;							\
	SETSZ(cpu, cpu->A);						\
    } while(0)


#define SREMACRO(cpu,val)						\
    do									\
    {									\
	SET_C(cpu, val&0x01);						\
	val>>=1;							\
	cpu->A^=val;							\
	SETSZ(cpu, cpu->A);						\
    } while(0)



/* ---------------------------------------- OPCODE FUNCTIONS
*/
static C6502Word GET_ZPX(C6502 *cpu)
{
    C6502Word addr;

    addr = FETCHB(cpu) + cpu->X;

    return addr & 0xff;
}

static C6502Word GET_ZPY(C6502 *cpu)
{
    C6502Word addr;

    addr = FETCHB(cpu) + cpu->Y;

    return addr & 0xff;
}

static C6502Word GET_ABX(C6502 *cpu)
{
    C6502Word base;
    C6502Word addr;

    base = addr = FETCHW(cpu);
    addr += cpu->X;

    if (DPAGE(addr, base))
    {
    	TSTATE(cpu,1);
    }

    return addr;
}

static C6502Word GET_ABY(C6502 *cpu)
{
    C6502Word base;
    C6502Word addr;

    base = addr = FETCHW(cpu);
    addr += cpu->Y;

    if (DPAGE(addr, base))
    {
    	TSTATE(cpu,1);
    }

    return addr;
}

static C6502Word GET_IX(C6502 *cpu)
{
    C6502Byte addr;
    C6502Word target;

    addr = FETCHB(cpu);
    addr += cpu->X;

    target = PEEKW(cpu, addr);

    return target;
}

static C6502Word GET_IY(C6502 *cpu)
{
    C6502Byte addr;
    C6502Word target;
    C6502Word target2;

    addr = FETCHB(cpu);

    target = PEEKW(cpu, addr);

    target2 = target + cpu->Y;

    if (DPAGE(target,target2))
    {
    	TSTATE(cpu,1);
    }

    return target2;
}


static void ADC_ABS(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHW(cpu);
    b = cpu->mread(cpu, a);

    ADCMACRO(cpu, b);

    TSTATE(cpu,4);
}

static void ADC_ABX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ABX(cpu);
    b = cpu->mread(cpu, a);

    ADCMACRO(cpu, b);

    TSTATE(cpu,4);
}

static void ADC_ABY(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ABY(cpu);
    b = cpu->mread(cpu, a);

    ADCMACRO(cpu, b);

    TSTATE(cpu,4);
}

static void ADC_IMM(C6502 *cpu)
{
    C6502Byte b;

    b = FETCHB(cpu);
    ADCMACRO(cpu, b);
    TSTATE(cpu,2);
}

static void ADC_IX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_IX(cpu);
    b = cpu->mread(cpu, a);
    ADCMACRO(cpu, b);
    TSTATE(cpu,6);
}

static void ADC_IY(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_IY(cpu);
    b = cpu->mread(cpu, a);
    ADCMACRO(cpu, b);
    TSTATE(cpu,5);
}

static void ADC_ZP(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHB(cpu);
    b = cpu->mread(cpu, a);
    ADCMACRO(cpu, b);
    TSTATE(cpu,3);
}

static void ADC_ZPX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ZPX(cpu);
    b = cpu->mread(cpu, a);
    ADCMACRO(cpu, b);
    TSTATE(cpu,4);
}

static void AND_ABS(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHW(cpu);
    b = cpu->mread(cpu, a);
    ANDMACRO(cpu, b);
    TSTATE(cpu,4);
}

static void AND_ABX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ABX(cpu);
    b = cpu->mread(cpu, a);
    ANDMACRO(cpu, b);
    TSTATE(cpu,4);
}

static void AND_ABY(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ABY(cpu);
    b = cpu->mread(cpu, a);
    ANDMACRO(cpu, b);
    TSTATE(cpu,4);
}

static void AND_IMM(C6502 *cpu)
{
    C6502Byte b;

    b = FETCHB(cpu);
    ANDMACRO(cpu, b);
    TSTATE(cpu,2);
}

static void AND_IX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_IX(cpu);
    b = cpu->mread(cpu, a);
    ANDMACRO(cpu, b);
    TSTATE(cpu,6);
}

static void AND_IY(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_IY(cpu);
    b = cpu->mread(cpu, a);
    ANDMACRO(cpu, b);
    TSTATE(cpu,5);
}

static void AND_ZP(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHB(cpu);
    b = cpu->mread(cpu, a);
    ANDMACRO(cpu, b);
    TSTATE(cpu,3);
}

static void AND_ZPX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ZPX(cpu);
    b = cpu->mread(cpu, a);
    ANDMACRO(cpu, b);
    TSTATE(cpu,4);
}

static void ASL_ABS(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHW(cpu);
    b = cpu->mread(cpu, a);
    ASLMACRO(cpu, b);
    cpu->mwrite(cpu, a, b);

    TSTATE(cpu,6);
}

static void ASL_ABX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ABX(cpu);
    b = cpu->mread(cpu, a);
    ASLMACRO(cpu, b);
    cpu->mwrite(cpu, a, b);

    TSTATE(cpu,7);
}

static void ASL_ACC(C6502 *cpu)
{
    ASLMACRO(cpu, cpu->A);
    TSTATE(cpu,2);
}

static void ASL_ZP(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHB(cpu);
    b = cpu->mread(cpu, a);
    ASLMACRO(cpu, b);
    cpu->mwrite(cpu, a, b);

    TSTATE(cpu,5);
}

static void ASL_ZPX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ZPX(cpu);
    b = cpu->mread(cpu, a);
    ASLMACRO(cpu, b);
    cpu->mwrite(cpu, a, b);

    TSTATE(cpu,6);
}

static void BCC(C6502 *cpu)
{
    BRAMACRO(cpu, !(cpu->P & e6502_Carry));
}

static void BCS(C6502 *cpu)
{
    BRAMACRO(cpu, cpu->P & e6502_Carry);
}

static void BEQ(C6502 *cpu)
{
    BRAMACRO(cpu, cpu->P & e6502_Zero);
}

static void BIT_ABS(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHW(cpu);
    b = cpu->mread(cpu, a);
    BITMACRO(cpu, b);
    TSTATE(cpu,4);
}

static void BIT_ZP(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHB(cpu);
    b = cpu->mread(cpu, a);
    BITMACRO(cpu, b);
    TSTATE(cpu,3);
}

static void BMI(C6502 *cpu)
{
    BRAMACRO(cpu, cpu->P & e6502_Negative);
}

static void BNE(C6502 *cpu)
{
    BRAMACRO(cpu, !(cpu->P & e6502_Zero));
}

static void BPL(C6502 *cpu)
{
    BRAMACRO(cpu, !(cpu->P & e6502_Negative));
}

static void BRK(C6502 *cpu)
{
    CALLBACK(cpu, e6502_BRK, cpu->cycles);

    cpu->PC++;
    PUSH(cpu, cpu->PC>>8);
    PUSH(cpu, cpu->PC&0xff);
    PUSH(cpu, cpu->P | e6502_Break);
    SET(cpu->P, e6502_InterruptDisable);
    CLR(cpu->P, e6502_Decimal);
    cpu->PC = PEEKW(cpu, IRQVEC);
    TSTATE(cpu,7);
}

static void BVC(C6502 *cpu)
{
    BRAMACRO(cpu, !(cpu->P & e6502_Overflow));
}

static void BVS(C6502 *cpu)
{
    BRAMACRO(cpu, cpu->P & e6502_Overflow);
}

static void CLC(C6502 *cpu)
{
    CLR(cpu->P, e6502_Carry);
    TSTATE(cpu,2);
}

static void CLD(C6502 *cpu)
{
    CLR(cpu->P, e6502_Decimal);
    TSTATE(cpu,2);
}

static void CLI(C6502 *cpu)
{
    CLR(cpu->P, e6502_InterruptDisable);
    TSTATE(cpu,2);
}

static void CLV(C6502 *cpu)
{
    CLR(cpu->P, e6502_Overflow);
    TSTATE(cpu,2);
}

static void CMP_ABS(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHW(cpu);
    b = cpu->mread(cpu, a);
    CMPMACRO(cpu, b);
    TSTATE(cpu,4);
}

static void CMP_ABX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ABX(cpu);
    b = cpu->mread(cpu, a);
    CMPMACRO(cpu, b);
    TSTATE(cpu,4);
}

static void CMP_ABY(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ABY(cpu);
    b = cpu->mread(cpu, a);
    CMPMACRO(cpu, b);
    TSTATE(cpu,4);
}

static void CMP_IMM(C6502 *cpu)
{
    C6502Byte b;

    b = FETCHB(cpu);
    CMPMACRO(cpu, b);
    TSTATE(cpu,2);
}

static void CMP_IX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_IX(cpu);
    b = cpu->mread(cpu, a);
    CMPMACRO(cpu, b);
    TSTATE(cpu,6);
}

static void CMP_IY(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_IY(cpu);
    b = cpu->mread(cpu, a);
    CMPMACRO(cpu, b);
    TSTATE(cpu,5);
}

static void CMP_ZP(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHB(cpu);
    b = cpu->mread(cpu, a);
    CMPMACRO(cpu, b);
    TSTATE(cpu,3);
}

static void CMP_ZPX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ZPX(cpu);
    b = cpu->mread(cpu, a);
    CMPMACRO(cpu, b);
    TSTATE(cpu,4);
}

static void CPX_ABS(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHW(cpu);
    b = cpu->mread(cpu, a);
    CPXMACRO(cpu, b);
    TSTATE(cpu,4);
}

static void CPX_IMM(C6502 *cpu)
{
    C6502Byte b;

    b = FETCHB(cpu);
    CPXMACRO(cpu, b);
    TSTATE(cpu,2);
}

static void CPX_ZP(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHB(cpu);
    b = cpu->mread(cpu, a);
    CPXMACRO(cpu, b);
    TSTATE(cpu,3);
}

static void CPY_ABS(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHW(cpu);
    b = cpu->mread(cpu, a);
    CPYMACRO(cpu, b);
    TSTATE(cpu,4);
}

static void CPY_IMM(C6502 *cpu)
{
    C6502Byte b;

    b = FETCHB(cpu);
    CPYMACRO(cpu, b);
    TSTATE(cpu,2);
}

static void CPY_ZP(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHB(cpu);
    b = cpu->mread(cpu, a);
    CPYMACRO(cpu, b);
    TSTATE(cpu,3);
}

static void DEC_ABS(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHW(cpu);
    b = cpu->mread(cpu, a);
    DECMACRO(cpu, b);
    cpu->mwrite(cpu, a, b);
    TSTATE(cpu,6);
}

static void DEC_ABX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ABX(cpu);
    b = cpu->mread(cpu, a);
    DECMACRO(cpu, b);
    cpu->mwrite(cpu, a, b);
    TSTATE(cpu,6);
}

static void DEC_ZP(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHB(cpu);
    b = cpu->mread(cpu, a);
    DECMACRO(cpu, b);
    cpu->mwrite(cpu, a, b);
    TSTATE(cpu,5);
}

static void DEC_ZPX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ZPX(cpu);
    b = cpu->mread(cpu, a);
    DECMACRO(cpu, b);
    cpu->mwrite(cpu, a, b);
    TSTATE(cpu,6);
}

static void DEX(C6502 *cpu)
{
    DECMACRO(cpu, cpu->X);
    TSTATE(cpu,2);
}

static void DEY(C6502 *cpu)
{
    DECMACRO(cpu, cpu->Y);
    TSTATE(cpu,2);
}

static void EOR_ABS(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHW(cpu);
    b = cpu->mread(cpu, a);
    EORMACRO(cpu, b);
    TSTATE(cpu,4);
}

static void EOR_ABX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ABX(cpu);
    b = cpu->mread(cpu, a);
    EORMACRO(cpu, b);
    TSTATE(cpu,4);
}

static void EOR_ABY(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ABY(cpu);
    b = cpu->mread(cpu, a);
    EORMACRO(cpu, b);
    TSTATE(cpu,4);
}

static void EOR_IMM(C6502 *cpu)
{
    C6502Byte b;

    b = FETCHB(cpu);
    EORMACRO(cpu, b);
    TSTATE(cpu,2);
}

static void EOR_IX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_IX(cpu);
    b = cpu->mread(cpu, a);
    EORMACRO(cpu, b);
    TSTATE(cpu,6);
}

static void EOR_IY(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_IY(cpu);
    b = cpu->mread(cpu, a);
    EORMACRO(cpu, b);
    TSTATE(cpu,5);
}

static void EOR_ZP(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHB(cpu);
    b = cpu->mread(cpu, a);
    EORMACRO(cpu, b);
    TSTATE(cpu,3);
}

static void EOR_ZPX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ZPX(cpu);
    b = cpu->mread(cpu, a);
    EORMACRO(cpu, b);
    TSTATE(cpu,4);
}

static void INC_ABS(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHW(cpu);
    b = cpu->mread(cpu, a);
    INCMACRO(cpu, b);
    cpu->mwrite(cpu, a, b);
    TSTATE(cpu,6);
}

static void INC_ABX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ABX(cpu);
    b = cpu->mread(cpu, a);
    INCMACRO(cpu, b);
    cpu->mwrite(cpu, a, b);
    TSTATE(cpu,6);
}

static void INC_ZP(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHB(cpu);
    b = cpu->mread(cpu, a);
    INCMACRO(cpu, b);
    cpu->mwrite(cpu, a, b);
    TSTATE(cpu,5);
}

static void INC_ZPX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ZPX(cpu);
    b = cpu->mread(cpu, a);
    INCMACRO(cpu, b);
    cpu->mwrite(cpu, a, b);
    TSTATE(cpu,6);
}

static void INX(C6502 *cpu)
{
    INCMACRO(cpu, cpu->X);
    TSTATE(cpu,2);
}

static void INY(C6502 *cpu)
{
    INCMACRO(cpu, cpu->Y);
    TSTATE(cpu,2);
}

static void JMP_ABS(C6502 *cpu)
{
    cpu->PC = PEEKW(cpu, cpu->PC);
    TSTATE(cpu,3);
}

static void JMP_IND(C6502 *cpu)
{
    C6502Word addr;

    addr = FETCHW(cpu);
    cpu->PC = PEEKW(cpu, addr);
    TSTATE(cpu,5);
}

static void JSR(C6502 *cpu)
{
    C6502Word addr;

    addr = FETCHW(cpu);
    cpu->PC--;
    PUSH(cpu, cpu->PC >> 8);
    PUSH(cpu, cpu->PC & 0xff);
    cpu->PC = addr;
    TSTATE(cpu,6);
}

static void LDA_ABS(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHW(cpu);
    b = cpu->mread(cpu, a);
    LDAMACRO(cpu, b);
    TSTATE(cpu,4);
}

static void LDA_ABX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ABX(cpu);
    b = cpu->mread(cpu, a);
    LDAMACRO(cpu, b);
    TSTATE(cpu,4);
}

static void LDA_ABY(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a=GET_ABY(cpu);
    b = cpu->mread(cpu, a);
    LDAMACRO(cpu, b);
    TSTATE(cpu,4);
}

static void LDA_IMM(C6502 *cpu)
{
    C6502Byte b;

    b = FETCHB(cpu);
    LDAMACRO(cpu, b);
    TSTATE(cpu,2);
}

static void LDA_IX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_IX(cpu);
    b = cpu->mread(cpu, a);
    LDAMACRO(cpu, b);
    TSTATE(cpu,6);
}

static void LDA_IY(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_IY(cpu);
    b = cpu->mread(cpu, a);
    LDAMACRO(cpu, b);
    TSTATE(cpu,5);
}

static void LDA_ZP(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHB(cpu);
    b = cpu->mread(cpu, a);
    LDAMACRO(cpu, b);
    TSTATE(cpu,3);
}

static void LDA_ZPX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ZPX(cpu);
    b = cpu->mread(cpu, a);
    LDAMACRO(cpu, b);
    TSTATE(cpu,4);
}

static void LDX_ABS(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHW(cpu);
    b = cpu->mread(cpu, a);
    LDXMACRO(cpu, b);
    TSTATE(cpu,4);
}

static void LDX_ABY(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a=GET_ABY(cpu);
    b = cpu->mread(cpu, a);
    LDXMACRO(cpu, b);
    TSTATE(cpu,4);
}

static void LDX_IMM(C6502 *cpu)
{
    C6502Byte b;

    b = FETCHB(cpu);
    LDXMACRO(cpu, b);
    TSTATE(cpu,2);
}

static void LDX_ZP(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHB(cpu);
    b = cpu->mread(cpu, a);
    LDXMACRO(cpu, b);
    TSTATE(cpu,3);
}

static void LDX_ZPY(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a=GET_ZPY(cpu);
    b = cpu->mread(cpu, a);
    LDXMACRO(cpu, b);
    TSTATE(cpu,4);
}

static void LDY_ABS(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHW(cpu);
    b = cpu->mread(cpu, a);
    LDYMACRO(cpu, b);
    TSTATE(cpu,4);
}

static void LDY_ABX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ABX(cpu);
    b = cpu->mread(cpu, a);
    LDYMACRO(cpu, b);
    TSTATE(cpu,4);
}

static void LDY_IMM(C6502 *cpu)
{
    C6502Byte b;

    b = FETCHB(cpu);
    LDYMACRO(cpu, b);
    TSTATE(cpu,2);
}

static void LDY_ZP(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHB(cpu);
    b = cpu->mread(cpu, a);
    LDYMACRO(cpu, b);
    TSTATE(cpu,3);
}

static void LDY_ZPX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ZPX(cpu);
    b = cpu->mread(cpu, a);
    LDYMACRO(cpu, b);
    TSTATE(cpu,4);
}

static void LSR_ABS(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHW(cpu);
    b = cpu->mread(cpu, a);
    LSRMACRO(cpu, b);
    cpu->mwrite(cpu, a, b);
    TSTATE(cpu,6);
}

static void LSR_ABX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ABX(cpu);
    b = cpu->mread(cpu, a);
    LSRMACRO(cpu, b);
    cpu->mwrite(cpu, a, b);
    TSTATE(cpu,7);
}

static void LSR_ACC(C6502 *cpu)
{
    LSRMACRO(cpu, cpu->A);
    TSTATE(cpu,2);
}

static void LSR_ZP(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHB(cpu);
    b = cpu->mread(cpu, a);
    LSRMACRO(cpu, b);
    cpu->mwrite(cpu, a, b);
    TSTATE(cpu,5);
}

static void LSR_ZPX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ZPX(cpu);
    b = cpu->mread(cpu, a);
    LSRMACRO(cpu, b);
    cpu->mwrite(cpu, a, b);
    TSTATE(cpu,6);
}

static void NOP(C6502 *cpu)
{
    TSTATE(cpu,2);
}

static void ORA_ABS(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHW(cpu);
    b = cpu->mread(cpu, a);
    ORAMACRO(cpu, b);
    TSTATE(cpu,4);
}

static void ORA_ABX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ABX(cpu);
    b = cpu->mread(cpu, a);
    ORAMACRO(cpu, b);
    TSTATE(cpu,4);
}

static void ORA_ABY(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a=GET_ABY(cpu);
    b = cpu->mread(cpu, a);
    ORAMACRO(cpu, b);
    TSTATE(cpu,4);
}

static void ORA_IMM(C6502 *cpu)
{
    C6502Byte b;

    b = FETCHB(cpu);
    ORAMACRO(cpu, b);
    TSTATE(cpu,2);
}

static void ORA_IX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_IX(cpu);
    b = cpu->mread(cpu, a);
    ORAMACRO(cpu, b);
    TSTATE(cpu,6);
}

static void ORA_IY(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_IY(cpu);
    b = cpu->mread(cpu, a);
    ORAMACRO(cpu, b);
    TSTATE(cpu,5);
}

static void ORA_ZP(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHB(cpu);
    b = cpu->mread(cpu, a);
    ORAMACRO(cpu, b);
    TSTATE(cpu,3);
}

static void ORA_ZPX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ZPX(cpu);
    b = cpu->mread(cpu, a);
    ORAMACRO(cpu, b);
    TSTATE(cpu,4);
}

static void PHA(C6502 *cpu)
{
    PUSH(cpu, cpu->A);
    TSTATE(cpu, 4);
}

static void PHP(C6502 *cpu)
{
    PUSH(cpu, cpu->P | e6502_Break);
    TSTATE(cpu, 4);
}

static void PLA(C6502 *cpu)
{
    cpu->A = POP(cpu);
    SETSZ(cpu, cpu->A);
    TSTATE(cpu, 4);
}

static void PLP(C6502 *cpu)
{
    cpu->P = POP(cpu) & ~e6502_Break | e6502_Flag5;
    TSTATE(cpu, 4);
}

static void ROL_ABS(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHW(cpu);
    b = cpu->mread(cpu, a);
    ROLMACRO(cpu, b);
    cpu->mwrite(cpu, a, b);
    TSTATE(cpu,6);
}

static void ROL_ABX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ABX(cpu);
    b = cpu->mread(cpu, a);
    ROLMACRO(cpu, b);
    cpu->mwrite(cpu, a, b);
    TSTATE(cpu,7);
}

static void ROL_ACC(C6502 *cpu)
{
    ROLMACRO(cpu, cpu->A);
    TSTATE(cpu,2);
}

static void ROL_ZP(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHB(cpu);
    b = cpu->mread(cpu, a);
    ROLMACRO(cpu, b);
    cpu->mwrite(cpu, a, b);
    TSTATE(cpu,5);
}

static void ROL_ZPX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ZPX(cpu);
    b = cpu->mread(cpu, a);
    ROLMACRO(cpu, b);
    cpu->mwrite(cpu, a, b);
    TSTATE(cpu,6);
}

static void ROR_ABS(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHW(cpu);
    b = cpu->mread(cpu, a);
    RORMACRO(cpu, b);
    cpu->mwrite(cpu, a, b);
    TSTATE(cpu,6);
}

static void ROR_ABX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ABX(cpu);
    b = cpu->mread(cpu, a);
    RORMACRO(cpu, b);
    cpu->mwrite(cpu, a, b);
    TSTATE(cpu,7);
}

static void ROR_ACC(C6502 *cpu)
{
    RORMACRO(cpu, cpu->A);
    TSTATE(cpu,2);
}

static void ROR_ZP(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHB(cpu);
    b = cpu->mread(cpu, a);
    RORMACRO(cpu, b);
    cpu->mwrite(cpu, a, b);
    TSTATE(cpu,5);
}

static void ROR_ZPX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ZPX(cpu);
    b = cpu->mread(cpu, a);
    RORMACRO(cpu, b);
    cpu->mwrite(cpu, a, b);
    TSTATE(cpu,6);
}

static void RTI(C6502 *cpu)
{
    cpu->P = POP(cpu) & ~e6502_Break | e6502_Flag5;
    cpu->PC = (C6502Word)POP(cpu);
    cpu->PC += (C6502Word)POP(cpu)<<8;
    TSTATE(cpu,6);
}

static void RTS(C6502 *cpu)
{
    cpu->PC = (C6502Word)POP(cpu);
    cpu->PC += (C6502Word)POP(cpu)<<8;
    cpu->PC++;
    TSTATE(cpu,6);
}

static void SBC_ABS(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHW(cpu);
    b = cpu->mread(cpu, a);
    SBCMACRO(cpu, b);
    TSTATE(cpu,4);
}

static void SBC_ABX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ABX(cpu);
    b = cpu->mread(cpu, a);
    SBCMACRO(cpu, b);
    TSTATE(cpu,4);
}

static void SBC_ABY(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a=GET_ABY(cpu);
    b = cpu->mread(cpu, a);
    SBCMACRO(cpu, b);
    TSTATE(cpu,4);
}

static void SBC_IMM(C6502 *cpu)
{
    C6502Byte b;

    b = FETCHB(cpu);
    SBCMACRO(cpu, b);
    TSTATE(cpu,2);
}

static void SBC_IX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_IX(cpu);
    b = cpu->mread(cpu, a);
    SBCMACRO(cpu, b);
    TSTATE(cpu,6);
}

static void SBC_IY(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_IY(cpu);
    b = cpu->mread(cpu, a);
    SBCMACRO(cpu, b);
    TSTATE(cpu,5);
}

static void SBC_ZP(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHB(cpu);
    b = cpu->mread(cpu, a);
    SBCMACRO(cpu, b);
    TSTATE(cpu,3);
}

static void SBC_ZPX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ZPX(cpu);
    b = cpu->mread(cpu, a);
    SBCMACRO(cpu, b);
    TSTATE(cpu,4);
}

static void SEC(C6502 *cpu)
{
    SET(cpu->P, e6502_Carry);
    TSTATE(cpu,2);
}

static void SED(C6502 *cpu)
{
    SET(cpu->P, e6502_Decimal);
    TSTATE(cpu,2);
}

static void SEI(C6502 *cpu)
{
    SET(cpu->P, e6502_InterruptDisable);
    TSTATE(cpu,2);
}

static void STA_ABS(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHW(cpu);
    cpu->mwrite(cpu, a, cpu->A);
    TSTATE(cpu,4);
}

static void STA_ABX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ABX(cpu);
    cpu->mwrite(cpu, a, cpu->A);
    TSTATE(cpu,5);
}

static void STA_ABY(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ABY(cpu);
    cpu->mwrite(cpu, a, cpu->A);
    TSTATE(cpu,5);
}

static void STA_IX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_IX(cpu);
    cpu->mwrite(cpu, a, cpu->A);
    TSTATE(cpu,6);
}

static void STA_IY(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_IY(cpu);
    cpu->mwrite(cpu, a, cpu->A);
    TSTATE(cpu,6);
}

static void STA_ZP(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHB(cpu);
    cpu->mwrite(cpu, a, cpu->A);
    TSTATE(cpu,3);
}

static void STA_ZPX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ZPX(cpu);
    cpu->mwrite(cpu, a, cpu->A);
    TSTATE(cpu,4);
}

static void STX_ABS(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHW(cpu);
    cpu->mwrite(cpu, a, cpu->X);
    TSTATE(cpu,4);
}

static void STX_ZP(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHB(cpu);
    cpu->mwrite(cpu, a, cpu->X);
    TSTATE(cpu,3);
}

static void STX_ZPY(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a=GET_ZPY(cpu);
    cpu->mwrite(cpu, a, cpu->X);
    TSTATE(cpu,4);
}

static void STY_ABS(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHW(cpu);
    cpu->mwrite(cpu, a, cpu->Y);
    TSTATE(cpu,4);
}

static void STY_ZP(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHB(cpu);
    cpu->mwrite(cpu, a, cpu->Y);
    TSTATE(cpu,3);
}

static void STY_ZPX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ZPX(cpu);
    cpu->mwrite(cpu, a, cpu->Y);
    TSTATE(cpu,4);
}

static void TAX(C6502 *cpu)
{
    SETSZ(cpu, cpu->A);
    cpu->X = cpu->A;
    TSTATE(cpu,2);
}

static void TAY(C6502 *cpu)
{
    SETSZ(cpu, cpu->A);
    cpu->Y = cpu->A;
    TSTATE(cpu,2);
}

static void TSX(C6502 *cpu)
{
    cpu->X = cpu->S;
    SETSZ(cpu, cpu->X);
    TSTATE(cpu,2);
}

static void TXA(C6502 *cpu)
{
    SETSZ(cpu, cpu->X);
    cpu->A = cpu->X;
    TSTATE(cpu,2);
}

static void TXS(C6502 *cpu)
{
    cpu->S = cpu->X;
    TSTATE(cpu,2);
}

static void TYA(C6502 *cpu)
{
    SETSZ(cpu, cpu->Y);
    cpu->A = cpu->Y;
    TSTATE(cpu,2);
}


static void I_JAM(C6502 *cpu)
{
    CALLBACK(cpu, e6502_JAM, cpu->cycles);

    cpu->PC--;
}


static void I_NOP(C6502 *cpu)
{
    TSTATE(cpu,2);
}

static void I_NOP_2(C6502 *cpu)
{
    FETCHB(cpu);

    /* TODO: Not all are 2-cycles, it depends on addressing mode and values
    */
    TSTATE(cpu,2);
}

static void I_NOP_3(C6502 *cpu)
{
    FETCHB(cpu);
    FETCHB(cpu);

    /* TODO: Not all are 4-cycles, it depends on addressing mode and values
    */
    TSTATE(cpu,4);
}

static void I_ANC_IMM(C6502 *cpu)
{
    C6502Byte b;

    b = FETCHB(cpu);
    ANCMACRO(cpu, b);
    TSTATE(cpu,2);
}

static void I_ANE_IMM(C6502 *cpu)
{
    C6502Byte b;

    b = FETCHB(cpu);

    cpu->A = (cpu->A & 0xee) & cpu->X & b;
    SET_Z(cpu, cpu->A);
    SET_S(cpu, cpu->A);

    TSTATE(cpu,4);
}

static void I_ARR_IMM(C6502 *cpu)
{
    C6502Byte b;

    b = FETCHB(cpu);
    ARRMACRO(cpu, b);
    TSTATE(cpu,2);
}

static void I_ASR_IMM(C6502 *cpu)
{
    C6502Byte b;

    b = FETCHB(cpu);
    ASRMACRO(cpu, b);
    TSTATE(cpu,2);
}

static void I_DCP_ABS(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHW(cpu);
    b = cpu->mread(cpu, a);
    DCPMACRO(cpu, b);
    TSTATE(cpu,4);
}

static void I_DCP_ABY(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a=GET_ABY(cpu);
    b = cpu->mread(cpu, a);
    DCPMACRO(cpu, b);
    TSTATE(cpu,4);
}

static void I_DCP_ABX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ABX(cpu);
    b = cpu->mread(cpu, a);
    DCPMACRO(cpu, b);
    TSTATE(cpu,4);
}

static void I_DCP_IX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_IX(cpu);
    b = cpu->mread(cpu, a);
    DCPMACRO(cpu, b);
    TSTATE(cpu,6);
}

static void I_DCP_IY(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_IY(cpu);
    b = cpu->mread(cpu, a);
    DCPMACRO(cpu, b);
    TSTATE(cpu,5);
}

static void I_DCP_ZP(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHB(cpu);
    b = cpu->mread(cpu, a);
    DCPMACRO(cpu, b);
    TSTATE(cpu,3);
}

static void I_DCP_ZPX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ZPX(cpu);
    b = cpu->mread(cpu, a);
    DCPMACRO(cpu, b);
    TSTATE(cpu,6);
}

static void I_ISB_ABS(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHW(cpu);
    b = cpu->mread(cpu, a);
    ISBMACRO(cpu, b);
    TSTATE(cpu,6);
}

static void I_ISB_ABY(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a=GET_ABY(cpu);
    b = cpu->mread(cpu, a);
    ISBMACRO(cpu, b);
    TSTATE(cpu,6);
}

static void I_ISB_ABX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ABX(cpu);
    b = cpu->mread(cpu, a);
    ISBMACRO(cpu, b);
    TSTATE(cpu,6);
}

static void I_ISB_IX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_IX(cpu);
    b = cpu->mread(cpu, a);
    ISBMACRO(cpu, b);
    TSTATE(cpu,8);
}

static void I_ISB_IY(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_IY(cpu);
    b = cpu->mread(cpu, a);
    ISBMACRO(cpu, b);
    TSTATE(cpu,8);
}

static void I_ISB_ZP(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHB(cpu);
    b = cpu->mread(cpu, a);
    ISBMACRO(cpu, b);
    TSTATE(cpu,5);
}

static void I_ISB_ZPX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ZPX(cpu);
    b = cpu->mread(cpu, a);
    ISBMACRO(cpu, b);
    TSTATE(cpu,6);
}

static void I_LAS_ABY(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ABY(cpu);
    b = cpu->mread(cpu, a);
    cpu->A = cpu->X = cpu->S = (cpu->S&b);
    SET_S(cpu, cpu->A);
    SET_Z(cpu, cpu->A);
    TSTATE(cpu,4);
}

static void I_LAX_ABS(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHW(cpu);
    b = cpu->mread(cpu, a);
    LAXMACRO(cpu, b);
    TSTATE(cpu,4);
}

static void I_LAX_ABY(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ABY(cpu);
    b = cpu->mread(cpu, a);
    LAXMACRO(cpu, b);
    TSTATE(cpu,4);
}

static void I_LAX_IX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_IX(cpu);
    b = cpu->mread(cpu, a);
    LAXMACRO(cpu, b);
    TSTATE(cpu,6);
}

static void I_LAX_IY(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_IY(cpu);
    b = cpu->mread(cpu, a);
    LAXMACRO(cpu, b);
    TSTATE(cpu,5);
}

static void I_LAX_ZP(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHB(cpu);
    b = cpu->mread(cpu, a);
    LAXMACRO(cpu, b);
    TSTATE(cpu,3);
}

static void I_LAX_ZPY(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ZPY(cpu);
    b = cpu->mread(cpu, a);
    LAXMACRO(cpu, b);
    TSTATE(cpu,4);
}

static void I_LXA_IMM(C6502 *cpu)
{
    C6502Byte b;

    b = FETCHB(cpu);
    cpu->A = cpu->X = (cpu->A & 0xee) | b;
    SET_S(cpu, cpu->A);
    SET_Z(cpu, cpu->A);
    TSTATE(cpu,4);
}

static void I_RLA_ABS(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHW(cpu);
    b = cpu->mread(cpu, a);
    RLAMACRO(cpu, b);
    cpu->mwrite(cpu, a, b);
    TSTATE(cpu,6);
}

static void I_RLA_ABX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ABX(cpu);
    b = cpu->mread(cpu, a);
    RLAMACRO(cpu, b);
    cpu->mwrite(cpu, a, b);
    TSTATE(cpu,6);
}

static void I_RLA_ABY(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ABY(cpu);
    b = cpu->mread(cpu, a);
    RLAMACRO(cpu, b);
    cpu->mwrite(cpu, a, b);
    TSTATE(cpu,6);
}

static void I_RLA_IX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_IX(cpu);
    b = cpu->mread(cpu, a);
    RLAMACRO(cpu, b);
    cpu->mwrite(cpu, a, b);
    TSTATE(cpu,8);
}

static void I_RLA_IY(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_IY(cpu);
    b = cpu->mread(cpu, a);
    RLAMACRO(cpu, b);
    cpu->mwrite(cpu, a, b);
    TSTATE(cpu,8);
}

static void I_RLA_ZP(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHB(cpu);
    b = cpu->mread(cpu, a);
    RLAMACRO(cpu, b);
    cpu->mwrite(cpu, a, b);
    TSTATE(cpu,5);
}

static void I_RLA_ZPX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ZPX(cpu);
    b = cpu->mread(cpu, a);
    RLAMACRO(cpu, b);
    cpu->mwrite(cpu, a, b);
    TSTATE(cpu,6);
}

static void I_RRA_ABS(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHW(cpu);
    b = cpu->mread(cpu, a);
    RRAMACRO(cpu, b);
    cpu->mwrite(cpu, a, b);
    TSTATE(cpu,6);
}

static void I_RRA_ABX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ABX(cpu);
    b = cpu->mread(cpu, a);
    RRAMACRO(cpu, b);
    cpu->mwrite(cpu, a, b);
    TSTATE(cpu,6);
}

static void I_RRA_ABY(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ABY(cpu);
    b = cpu->mread(cpu, a);
    RRAMACRO(cpu, b);
    cpu->mwrite(cpu, a, b);
    TSTATE(cpu,6);
}

static void I_RRA_IX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_IX(cpu);
    b = cpu->mread(cpu, a);
    RRAMACRO(cpu, b);
    cpu->mwrite(cpu, a, b);
    TSTATE(cpu,8);
}

static void I_RRA_IY(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_IY(cpu);
    b = cpu->mread(cpu, a);
    RRAMACRO(cpu, b);
    cpu->mwrite(cpu, a, b);
    TSTATE(cpu,8);
}

static void I_RRA_ZP(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHB(cpu);
    b = cpu->mread(cpu, a);
    RRAMACRO(cpu, b);
    cpu->mwrite(cpu, a, b);
    TSTATE(cpu,5);
}

static void I_RRA_ZPX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ZPX(cpu);
    b = cpu->mread(cpu, a);
    RRAMACRO(cpu, b);
    cpu->mwrite(cpu, a, b);
    TSTATE(cpu,6);
}

static void I_SAX_ABS(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHW(cpu);
    b = cpu->mread(cpu, a);
    SAXMACRO(cpu, b);
    cpu->mwrite(cpu, a, b);
    TSTATE(cpu,4);
}

static void I_SAX_IX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_IX(cpu);
    b = cpu->mread(cpu, a);
    SAXMACRO(cpu, b);
    cpu->mwrite(cpu, a, b);
    TSTATE(cpu,6);
}

static void I_SAX_ZP(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHB(cpu);
    b = cpu->mread(cpu, a);
    SAXMACRO(cpu, b);
    cpu->mwrite(cpu, a, b);
    TSTATE(cpu,6);
}

static void I_SAX_ZPY(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ZPY(cpu);
    b = cpu->mread(cpu, a);
    SAXMACRO(cpu, b);
    cpu->mwrite(cpu, a, b);
    TSTATE(cpu,4);
}

static void I_SBC_IMM(C6502 *cpu)
{
    C6502Byte b;

    b = FETCHB(cpu);
    SBCMACRO(cpu, b);
    TSTATE(cpu,2);
}

static void I_SBX_IMM(C6502 *cpu)
{
    C6502Word t;
    C6502Byte b;

    b = FETCHB(cpu);
    t = (cpu->A & cpu->X) - b;
    SET_C(cpu, t<0x0100);
    cpu->X = (C6502Byte)t;
    TSTATE(cpu,2);
}

static void I_SHA_ABY(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ABY(cpu);
    b = cpu->mread(cpu, a);
    SHAMACRO(cpu, b);
    cpu->mwrite(cpu, a, b);
    TSTATE(cpu,5);
}

static void I_SHA_IY(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_IY(cpu);
    b = cpu->mread(cpu, a);
    SHAMACRO(cpu, b);
    cpu->mwrite(cpu, a, b);
    TSTATE(cpu,5);
}

static void I_SHS_ABY(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ABY(cpu);
    cpu->mwrite(cpu, a, cpu->A & cpu->X & (((cpu->Y+b)>>8)+1));
    cpu->S = cpu->A & cpu->X;
    TSTATE(cpu,5);
}

static void I_SHY_ABX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ABX(cpu);
    cpu->mwrite(cpu, a, cpu->Y&(((cpu->X+b)>>8)+1));
    TSTATE(cpu,5);
}

static void I_SHX_ABY(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ABY(cpu);
    cpu->mwrite(cpu, a, cpu->X&(((cpu->Y+b)>>8)+1));
    TSTATE(cpu,5);
}

static void I_SLO_ABS(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHW(cpu);
    b = cpu->mread(cpu, a);
    SLOMACRO(cpu, b);
    cpu->mwrite(cpu, a, cpu->A);
    TSTATE(cpu,6);
}

static void I_SLO_ABY(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ABY(cpu);
    b = cpu->mread(cpu, a);
    SLOMACRO(cpu, b);
    cpu->mwrite(cpu, a, cpu->A);
    TSTATE(cpu,6);
}

static void I_SLO_ABX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ABX(cpu);
    b = cpu->mread(cpu, a);
    SLOMACRO(cpu, b);
    cpu->mwrite(cpu, a, cpu->A);
    TSTATE(cpu,6);
}

static void I_SLO_IX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_IX(cpu);
    b = cpu->mread(cpu, a);
    SLOMACRO(cpu, b);
    cpu->mwrite(cpu, a, cpu->A);
    TSTATE(cpu,8);
}

static void I_SLO_IY(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_IY(cpu);
    b = cpu->mread(cpu, a);
    SLOMACRO(cpu, b);
    cpu->mwrite(cpu, a, cpu->A);
    TSTATE(cpu,8);
}

static void I_SLO_ZP(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHB(cpu);
    b = cpu->mread(cpu, a);
    SLOMACRO(cpu, b);
    cpu->mwrite(cpu, a, cpu->A);
    TSTATE(cpu,5);
}

static void I_SLO_ZPX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ZPX(cpu);
    b = cpu->mread(cpu, a);
    SLOMACRO(cpu, b);
    cpu->mwrite(cpu, a, cpu->A);
    TSTATE(cpu,6);
}

static void I_SRE_ABS(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHW(cpu);
    b = cpu->mread(cpu, a);
    SREMACRO(cpu, b);
    cpu->mwrite(cpu, a, cpu->A);
    TSTATE(cpu,6);
}

static void I_SRE_ABY(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ABY(cpu);
    b = cpu->mread(cpu, a);
    SREMACRO(cpu, b);
    cpu->mwrite(cpu, a, cpu->A);
    TSTATE(cpu,6);
}

static void I_SRE_ABX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ABX(cpu);
    b = cpu->mread(cpu, a);
    SREMACRO(cpu, b);
    cpu->mwrite(cpu, a, cpu->A);
    TSTATE(cpu,6);
}

static void I_SRE_IX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_IX(cpu);
    b = cpu->mread(cpu, a);
    SREMACRO(cpu, b);
    cpu->mwrite(cpu, a, cpu->A);
    TSTATE(cpu,8);
}

static void I_SRE_IY(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_IY(cpu);
    b = cpu->mread(cpu, a);
    SREMACRO(cpu, b);
    cpu->mwrite(cpu, a, cpu->A);
    TSTATE(cpu,8);
}

static void I_SRE_ZP(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = FETCHB(cpu);
    b = cpu->mread(cpu, a);
    SREMACRO(cpu, b);
    cpu->mwrite(cpu, a, cpu->A);
    TSTATE(cpu,5);
}

static void I_SRE_ZPX(C6502 *cpu)
{
    C6502Word a;
    C6502Byte b;

    a = GET_ZPX(cpu);
    b = cpu->mread(cpu, a);
    SREMACRO(cpu, b);
    cpu->mwrite(cpu, a, cpu->A);
    TSTATE(cpu,6);
}



/* ---------------------------------------- OPCODE TABLE
*/
static OpcodeFunc	opcode_table[256] = 
{
/* 0x00 - 0x03 */    BRK,	ORA_IX,		I_JAM,		I_SLO_IX,
/* 0x04 - 0x07 */    I_NOP_2,	ORA_ZP,		ASL_ZP,		I_SLO_ZP,
/* 0x08 - 0x0b */    PHP,	ORA_IMM,	ASL_ACC,	I_ANC_IMM,
/* 0x0c - 0x0f */    I_NOP_3,	ORA_ABS,	ASL_ABS,	I_SLO_ABS,

/* 0x10 - 0x13 */    BPL,	ORA_IY,		I_JAM,		I_SLO_IY,
/* 0x14 - 0x17 */    I_NOP_2,	ORA_ZPX,	ASL_ZPX,	I_SLO_ZPX,
/* 0x18 - 0x1b */    CLC,	ORA_ABY,	I_NOP,		I_SLO_ABY,
/* 0x1c - 0x1f */    I_NOP_3,	ORA_ABX,	ASL_ABX,	I_SLO_ABX,

/* 0x20 - 0x23 */    JSR,	AND_IX,		I_JAM,		I_RLA_IX,
/* 0x24 - 0x27 */    BIT_ZP,	AND_ZP,		ROL_ZP,		I_RLA_ZP,
/* 0x28 - 0x2b */    PLP,	AND_IMM,	ROL_ACC,	I_ANC_IMM,
/* 0x2c - 0x2f */    BIT_ABS,	AND_ABS,	ROL_ABS,	I_RLA_ABS,

/* 0x30 - 0x33 */    BMI,	AND_IY,		I_JAM,		I_RLA_IY,
/* 0x34 - 0x37 */    I_NOP_2,	AND_ZPX,	ROL_ZPX,	I_RLA_ZPX,
/* 0x38 - 0x3b */    SEC,	AND_ABY,	I_NOP,		I_RLA_ABY,
/* 0x3c - 0x3f */    I_NOP_3,	AND_ABX,	ROL_ABX,	I_RLA_ABX,

/* 0x40 - 0x43 */    RTI,	EOR_IX,		I_JAM,		I_SRE_IX,
/* 0x44 - 0x47 */    I_NOP_2,	EOR_ZP,		LSR_ZP,		I_SRE_ZP,
/* 0x48 - 0x4b */    PHA,	EOR_IMM,	LSR_ACC,	I_ASR_IMM,
/* 0x4c - 0x4f */    JMP_ABS,	EOR_ABS,	LSR_ABS,	I_SRE_ABS,

/* 0x50 - 0x53 */    BVC,	EOR_IY,		I_JAM,		I_SRE_IY,
/* 0x54 - 0x57 */    I_NOP_2,	EOR_ZPX,	LSR_ZPX,	I_SRE_ZPX,
/* 0x58 - 0x5b */    CLI,	EOR_ABY,	I_NOP,		I_SRE_ABY,
/* 0x5c - 0x5f */    I_NOP_3,	EOR_ABX,	LSR_ABX,	I_SRE_ABX,

/* 0x60 - 0x63 */    RTS,	ADC_IX,		I_JAM,		I_RRA_IX,
/* 0x64 - 0x67 */    I_NOP_2,	ADC_ZP,		ROR_ZP,		I_RRA_ZP,
/* 0x68 - 0x6b */    PLA,	ADC_IMM,	ROR_ACC,	I_ARR_IMM,
/* 0x6c - 0x6f */    JMP_IND,	ADC_ABS,	ROR_ABS,	I_RRA_ABS,

/* 0x70 - 0x73 */    BVS,	ADC_IY,		I_JAM,		I_RRA_IY,
/* 0x74 - 0x77 */    I_NOP_2,	ADC_ZPX,	ROR_ZPX,	I_RRA_ZPX,
/* 0x78 - 0x7b */    SEI,	ADC_ABY,	I_NOP,		I_RRA_ABY,
/* 0x7c - 0x7f */    I_NOP_3,	ADC_ABX,	ROR_ABX,	I_RRA_ABX,

/* 0x80 - 0x83 */    I_NOP_2,	STA_IX,		I_NOP_2,	I_SAX_IX,
/* 0x84 - 0x87 */    STY_ZP,	STA_ZP,		STX_ZP,		I_SAX_ZP,
/* 0x88 - 0x8b */    DEY,	I_NOP_2,	TXA,		I_ANE_IMM,
/* 0x8c - 0x8f */    STY_ABS,	STA_ABS,	STX_ABS,	I_SAX_ABS,

/* 0x90 - 0x93 */    BCC,	STA_IY,		I_JAM,		I_SHA_IY,
/* 0x94 - 0x97 */    STY_ZPX,	STA_ZPX,	STX_ZPY,	I_SAX_ZPY,
/* 0x98 - 0x9b */    TYA,	STA_ABY,	TXS,		I_SHS_ABY,
/* 0x9c - 0x9f */    I_SHY_ABX,	STA_ABX,	I_SHX_ABY,	I_SHA_ABY,

/* 0xa0 - 0xa3 */    LDY_IMM,	LDA_IX,		LDX_IMM,	I_LAX_IX,
/* 0xa4 - 0xa7 */    LDY_ZP,	LDA_ZP,		LDX_ZP,		I_LAX_ZP,
/* 0xa8 - 0xab */    TAY,	LDA_IMM,	TAX,		I_LXA_IMM,
/* 0xac - 0xaf */    LDY_ABS,	LDA_ABS,	LDX_ABS,	I_LAX_ABS,

/* 0xb0 - 0xb3 */    BCS,	LDA_IY,		I_JAM,		I_LAX_IY,
/* 0xb4 - 0xb7 */    LDY_ZPX,	LDA_ZPX,	LDX_ZPY,	I_LAX_ZPY,
/* 0xb8 - 0xbb */    CLV,	LDA_ABY,	TSX,		I_LAS_ABY,
/* 0xbc - 0xbf */    LDY_ABX,	LDA_ABX,	LDX_ABY,	I_LAX_ABY,

/* 0xc0 - 0xc3 */    CPY_IMM,	CMP_IX,		I_NOP_2,	I_DCP_IX,
/* 0xc4 - 0xc7 */    CPY_ZP,	CMP_ZP,		DEC_ZP,		I_DCP_ZP,
/* 0xc8 - 0xcb */    INY,	CMP_IMM,	DEX,		I_SBX_IMM,
/* 0xcc - 0xcf */    CPY_ABS,	CMP_ABS,	DEC_ABS,	I_DCP_ABS,

/* 0xd0 - 0xd3 */    BNE,	CMP_IY,		I_JAM,		I_DCP_IY,
/* 0xd4 - 0xd7 */    I_NOP_2,	CMP_ZPX,	DEC_ZPX,	I_DCP_ZPX,
/* 0xd8 - 0xdb */    CLD,	CMP_ABY,	I_NOP,		I_DCP_ABY,
/* 0xdc - 0xdf */    I_NOP_3,	CMP_ABX,	DEC_ABX,	I_DCP_ABX,

/* 0xe0 - 0xe3 */    CPX_IMM,	SBC_IX,		I_NOP_2,	I_ISB_IX,
/* 0xe4 - 0xe7 */    CPX_ZP,	SBC_ZP,		INC_ZP,		I_ISB_ZP,
/* 0xe8 - 0xeb */    INX,	SBC_IMM,	NOP,		I_SBC_IMM,
/* 0xec - 0xef */    CPX_ABS,	SBC_ABS,	INC_ABS,	I_ISB_ABS,

/* 0xf0 - 0xf3 */    BEQ,	SBC_IY,		I_JAM,		I_ISB_IY,
/* 0xf4 - 0xf7 */    I_NOP_2,	SBC_ZPX,	INC_ZPX,	I_ISB_ZPX,
/* 0xf8 - 0xfb */    SED,	SBC_ABY,	I_NOP,		I_ISB_ABY,
/* 0xfc - 0xff */    I_NOP_3,	SBC_ABX,	INC_ABX,	I_ISB_ABX,
};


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

    for(int f = 0; f < 256; f++)
    {
	if (f == 0)
	{
	    zs_table[f] = e6502_Zero;
	}
	else if (f&0x80)
	{
	    zs_table[f] = e6502_Negative;
	}
	else
	{
	    zs_table[f] = 0;
	}
    }
}

static void C6502_CheckInterrupt(C6502 *cpu)
{
    /* TODO */
}


static C6502Label *FindLabel(C6502 *cpu, C6502Word address)
{
    if (cpu->labels)
    {
    	int f = 0;

	while(cpu->labels[f].label)
	{
	    if (cpu->labels[f].address == address)
	    {
	    	return cpu->labels + f;
	    }

	    f++;
	}
    }

    return NULL;
}


static const void ReplaceNumber(char *output, size_t size, const char *format,
				const char *label)
{
    size_t p = 0;
    size_t len = strlen(label);

    size--;

    while(p < size && *format)
    {
    	if (*format == '$')
	{
	    while(*format && *format != 'x')
	    {
	    	format++;
	    }

	    if (*format)
	    {
	    	format++;
	    }

	    for(size_t f = 0; f < len && p < size; f++)
	    {
		output[p++] = *label++;
	    }
	}
	else
	{
	    output[p++] = *format++;
	}
    }

    output[p] = 0;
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
	{
	    for(r = 0; r < MAX_PER_CALLBACK; r++)
	    {
		cpu->callback[f][r] = NULL;
	    }
	}

	cpu->labels = NULL;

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

    cpu->PC = PEEKW(cpu, RESETVEC);

    /* The values are meant to be largely random, except for I being set.
    */
    cpu->A = 0;
    cpu->X = 0;
    cpu->Y = 0;
    cpu->S = 0xff;
    cpu->P = e6502_InterruptDisable | e6502_Flag5;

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

    opcode_table[opcode](cpu);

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


const char *C6502Disassemble(C6502 *cpu, C6502Word *pc, int include_address)
{
    char output[80];
    DisassemblyOpcode *op;
    C6502Word old;
    C6502Word new;
    C6502Byte opcode;
    C6502Byte byte;
    C6502Relative relative;
    C6502Word word;
    C6502Label *label;

    old = *pc;

    opcode = cpu->disread(cpu, (*pc)++);

    op = disassembly_opcode + opcode;

    switch(op->argtype)
    {
        case eImplied:
	    snprintf(output, sizeof output, op->format, (unsigned)old);
            break;

        case eByte:
	    byte = cpu->disread(cpu, (*pc)++);

	    label = FindLabel(cpu, byte);

	    if (label)
	    {
	    	ReplaceNumber(output, sizeof output, op->format, label->label);
	    }
	    else
	    {
		snprintf(output, sizeof output, op->format, (unsigned)byte);
	    }

            break;

        case eWord:
	    word = cpu->disread(cpu, (*pc)++);
	    word |= (C6502Word)cpu->disread(cpu, (*pc)++) << 8;

	    label = FindLabel(cpu, word);

	    if (label)
	    {
	    	ReplaceNumber(output, sizeof output, op->format, label->label);
	    }
	    else
	    {
		snprintf(output, sizeof output, op->format, (unsigned)word);
	    }

            break;

        case eRelative:
	    relative = (C6502Relative)cpu->disread(cpu, (*pc)++);
	    word = *pc + relative;

	    label = FindLabel(cpu, word);

	    if (label)
	    {
	    	ReplaceNumber(output, sizeof output, op->format, label->label);
	    }
	    else
	    {
		snprintf(output, sizeof output, op->format, (unsigned)word);
	    }

            break;
    }

    if (include_address)
    {
	snprintf(cpu->disassem, sizeof cpu->disassem, "$%4.4x: %-34s;",
    							(unsigned)old, output);
    }
    else
    {
	snprintf(cpu->disassem, sizeof cpu->disassem, "%-34s;", output);
    }

    new = *pc;

    for(; old != new; old++)
    {
    	char hex[8];

	snprintf(hex, sizeof hex, " $%2.2x", (unsigned)cpu->disread(cpu, old));
	strcat(cpu->disassem, hex);
    }

    return cpu->disassem;
}


void C6502GetState(C6502 *cpu, C6502State *state)
{
    state->PC = cpu->PC;
    state->A = cpu->A;
    state->X = cpu->X;
    state->Y = cpu->Y;
    state->S = cpu->S;
    state->P = cpu->P;
    state->cycles = cpu->cycles;
}


void C6502SetState(C6502 *cpu, const C6502State *state)
{
    cpu->PC = state->PC;
    cpu->A = state->A;
    cpu->X = state->X;
    cpu->Y = state->Y;
    cpu->S = state->S;
    cpu->P = state->P & ~(e6502_Break | e6502_Flag5);
    cpu->cycles = state->cycles;
}
