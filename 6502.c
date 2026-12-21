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


typedef	void		(*OpcodeFunc)(C6502 *cpu, C6502Byte opcode);


static DisassemblyOpcode disassembly_opcode[256] =
{
    {/* 00 */   "$%4.4x: brk",                  eImplied},
    {/* 01 */   "$%4.4x: ora ($%2.2x,x)",       eByte},
    {/* 02 */   "$%4.4x: jam",                  eImplied},
    {/* 03 */   "$%4.4x: slo ($%2.2x,x)",       eByte},
    {/* 04 */   "$%4.4x: nop $%2.2x",           eByte},
    {/* 05 */   "$%4.4x: ora $%2.2x",           eByte},
    {/* 06 */   "$%4.4x: asl $%2.2x",           eByte},
    {/* 07 */   "$%4.4x: slo $%2.2x",           eByte},
    {/* 08 */   "$%4.4x: php",                  eImplied},
    {/* 09 */   "$%4.4x: ora #$%2.2x",          eByte},
    {/* 0a */   "$%4.4x: asl a",                eImplied},
    {/* 0b */   "$%4.4x: anc #$%2.2x",          eByte},
    {/* 0c */   "$%4.4x: nop $%4.4x",           eWord},
    {/* 0d */   "$%4.4x: ora $%4.4x",           eWord},
    {/* 0e */   "$%4.4x: asl $%4.4x",           eWord},
    {/* 0f */   "$%4.4x: slo $%4.4x",           eWord},

    {/* 10 */   "$%4.4x: bpl $%4.4x",           eRelative},
    {/* 11 */   "$%4.4x: ora ($%2.2x),y",       eByte},
    {/* 12 */   "$%4.4x: jam",                  eImplied},
    {/* 13 */   "$%4.4x: slo ($%2.2x),y",       eByte},
    {/* 14 */   "$%4.4x: nop $%2.2x,x",         eByte},
    {/* 15 */   "$%4.4x: ora $%2.2x,x",         eByte},
    {/* 16 */   "$%4.4x: asl $%2.2x,x",         eByte},
    {/* 17 */   "$%4.4x: slo $%2.2x,x",         eByte},
    {/* 18 */   "$%4.4x: clc",                  eImplied},
    {/* 19 */   "$%4.4x: ora $%4.4x,y",         eWord},
    {/* 1a */   "$%4.4x: nop",                  eImplied},
    {/* 1b */   "$%4.4x: slo $%4.4x,y",         eWord},
    {/* 1c */   "$%4.4x: nop $%4.4x,x",         eWord},
    {/* 1d */   "$%4.4x: ora $%4.4x,x",         eWord},
    {/* 1e */   "$%4.4x: asl $%4.4x,x",         eWord},
    {/* 1f */   "$%4.4x: slo $%4.4x,x",         eWord},

    {/* 20 */   "$%4.4x: jsr $%4.4x",           eWord},
    {/* 21 */   "$%4.4x: and ($%2.2x,x)",       eByte},
    {/* 22 */   "$%4.4x: jam",                  eImplied},
    {/* 23 */   "$%4.4x: rla ($%2.2x,x)",       eByte},
    {/* 24 */   "$%4.4x: bit $%2.2x",           eByte},
    {/* 25 */   "$%4.4x: and $%2.2x",           eByte},
    {/* 26 */   "$%4.4x: rol $%2.2x",           eByte},
    {/* 27 */   "$%4.4x: rla $%2.2x",           eByte},
    {/* 28 */   "$%4.4x: plp",                  eImplied},
    {/* 29 */   "$%4.4x: and #$%2.2x",          eByte},
    {/* 2a */   "$%4.4x: rol a",                eImplied},
    {/* 2b */   "$%4.4x: anc2 #$%2.2x",         eByte},
    {/* 2c */   "$%4.4x: bit $%4.4x",           eWord},
    {/* 2d */   "$%4.4x: and $%4.4x",           eWord},
    {/* 2e */   "$%4.4x: rol $%4.4x",           eWord},
    {/* 2f */   "$%4.4x: rla $%4.4x",           eWord},

    {/* 30 */   "$%4.4x: bmi $%4.4x",           eRelative},
    {/* 31 */   "$%4.4x: and ($%2.2x),y",       eByte},
    {/* 32 */   "$%4.4x: jam",                  eImplied},
    {/* 33 */   "$%4.4x: rla ($%2.2x),y",       eByte},
    {/* 34 */   "$%4.4x: nop $%2.2x,x",         eByte},
    {/* 35 */   "$%4.4x: and $%2.2x,x",         eByte},
    {/* 36 */   "$%4.4x: rol $%2.2x,x",         eByte},
    {/* 37 */   "$%4.4x: rla $%2.2x,x",         eByte},
    {/* 38 */   "$%4.4x: sec",                  eImplied},
    {/* 39 */   "$%4.4x: and $%4.4x,y",         eWord},
    {/* 3a */   "$%4.4x: nop",                  eImplied},
    {/* 3b */   "$%4.4x: rla $%4.4x,y",         eWord},
    {/* 3c */   "$%4.4x: nop $%4.4x,x",         eWord},
    {/* 3d */   "$%4.4x: and $%4.4x,x",         eWord},
    {/* 3e */   "$%4.4x: rol $%4.4x,x",         eWord},
    {/* 3f */   "$%4.4x: rla $%4.4x,x",         eWord},

    {/* 40 */   "$%4.4x: rti",                  eImplied},
    {/* 41 */   "$%4.4x: eor ($%2.2x,x)",       eByte},
    {/* 42 */   "$%4.4x: jam",                  eImplied},
    {/* 43 */   "$%4.4x: sre ($%2.2x,x)",       eByte},
    {/* 44 */   "$%4.4x: nop $%2.2x",           eByte},
    {/* 45 */   "$%4.4x: eor $%2.2x",           eByte},
    {/* 46 */   "$%4.4x: lsr $%2.2x",           eByte},
    {/* 47 */   "$%4.4x: sre $%2.2x",           eByte},
    {/* 48 */   "$%4.4x: pha",                  eImplied},
    {/* 49 */   "$%4.4x: eor #$%2.2x",          eByte},
    {/* 4a */   "$%4.4x: lsr a",                eImplied},
    {/* 4b */   "$%4.4x: alr #$%2.2x",          eByte},
    {/* 4c */   "$%4.4x: jmp $%4.4x",           eWord},
    {/* 4d */   "$%4.4x: eor $%4.4x",           eWord},
    {/* 4e */   "$%4.4x: lsr $%4.4x",           eWord},
    {/* 4f */   "$%4.4x: sre $%4.4x",           eWord},

    {/* 50 */   "$%4.4x: bvc $%4.4x",           eRelative},
    {/* 51 */   "$%4.4x: eor ($%2.2x),y",       eByte},
    {/* 52 */   "$%4.4x: jam",                  eImplied},
    {/* 53 */   "$%4.4x: sre ($%2.2x),y",       eByte},
    {/* 54 */   "$%4.4x: nop $%2.2x,x",         eByte},
    {/* 55 */   "$%4.4x: eor $%2.2x,x",         eByte},
    {/* 56 */   "$%4.4x: lsr $%2.2x,x",         eByte},
    {/* 57 */   "$%4.4x: sre $%2.2x,x",         eByte},
    {/* 58 */   "$%4.4x: cli",                  eImplied},
    {/* 59 */   "$%4.4x: eor $%4.4x,y",         eWord},
    {/* 5a */   "$%4.4x: nop",                  eImplied},
    {/* 5b */   "$%4.4x: sre $%4.4x,y",         eWord},
    {/* 5c */   "$%4.4x: nop $%4.4x,x",         eWord},
    {/* 5d */   "$%4.4x: eor $%4.4x,x",         eWord},
    {/* 5e */   "$%4.4x: lsr $%4.4x,x",         eWord},
    {/* 5f */   "$%4.4x: sre $%4.4x,x",         eWord},

    {/* 60 */   "$%4.4x: rts",                  eImplied},
    {/* 61 */   "$%4.4x: adc ($%2.2x,x)",       eByte},
    {/* 62 */   "$%4.4x: jam",                  eImplied},
    {/* 63 */   "$%4.4x: rra ($%2.2x,x)",       eByte},
    {/* 64 */   "$%4.4x: nop $%2.2x",           eByte},
    {/* 65 */   "$%4.4x: adc $%2.2x",           eByte},
    {/* 66 */   "$%4.4x: ror $%2.2x",           eByte},
    {/* 67 */   "$%4.4x: rra $%2.2x",           eByte},
    {/* 68 */   "$%4.4x: pla",                  eImplied},
    {/* 69 */   "$%4.4x: adc #$%2.2x",          eByte},
    {/* 6a */   "$%4.4x: ror a",                eImplied},
    {/* 6b */   "$%4.4x: arr #$%2.2x",          eByte},
    {/* 6c */   "$%4.4x: jmp ($%4.4x)",         eWord},
    {/* 6d */   "$%4.4x: adc $%4.4x",           eWord},
    {/* 6e */   "$%4.4x: ror $%4.4x",           eWord},
    {/* 6f */   "$%4.4x: rra $%4.4x",           eWord},

    {/* 70 */   "$%4.4x: bvs $%4.4x",           eRelative},
    {/* 71 */   "$%4.4x: adc ($%2.2x),y",       eByte},
    {/* 72 */   "$%4.4x: jam",                  eImplied},
    {/* 73 */   "$%4.4x: rra ($%2.2x),y",       eByte},
    {/* 74 */   "$%4.4x: nop $%2.2x,x",         eByte},
    {/* 75 */   "$%4.4x: adc $%2.2x,x",         eByte},
    {/* 76 */   "$%4.4x: ror $%2.2x,x",         eByte},
    {/* 77 */   "$%4.4x: rra $%2.2x,x",         eByte},
    {/* 78 */   "$%4.4x: sei",                  eImplied},
    {/* 79 */   "$%4.4x: adc $%4.4x,y",         eWord},
    {/* 7a */   "$%4.4x: nop",                  eImplied},
    {/* 7b */   "$%4.4x: rra $%4.4x,y",         eWord},
    {/* 7c */   "$%4.4x: nop $%4.4x,x",         eWord},
    {/* 7d */   "$%4.4x: adc $%4.4x,x",         eWord},
    {/* 7e */   "$%4.4x: ror $%4.4x,x",         eWord},
    {/* 7f */   "$%4.4x: rra $%4.4x,x",         eWord},

    {/* 80 */   "$%4.4x: nop #$%2.2x",          eByte},
    {/* 81 */   "$%4.4x: sta ($%2.2x,x)",       eByte},
    {/* 82 */   "$%4.4x: nop #$%2.2x",          eByte},
    {/* 83 */   "$%4.4x: sax ($%2.2x,x)",       eByte},
    {/* 84 */   "$%4.4x: sty $%2.2x",           eByte},
    {/* 85 */   "$%4.4x: sta $%2.2x",           eByte},
    {/* 86 */   "$%4.4x: stx $%2.2x",           eByte},
    {/* 87 */   "$%4.4x: sax $%2.2x",           eByte},
    {/* 88 */   "$%4.4x: dey",                  eImplied},
    {/* 89 */   "$%4.4x: nop #$%2.2x",          eByte},
    {/* 8a */   "$%4.4x: txa",                  eImplied},
    {/* 8b */   "$%4.4x: ane #$%2.2x",          eByte},
    {/* 8c */   "$%4.4x: sty $%4.4x",           eWord},
    {/* 8d */   "$%4.4x: sta $%4.4x",           eWord},
    {/* 8e */   "$%4.4x: stx $%4.4x",           eWord},
    {/* 8f */   "$%4.4x: sax $%4.4x",           eWord},

    {/* 90 */   "$%4.4x: bcc $%4.4x",           eRelative},
    {/* 91 */   "$%4.4x: sta ($%2.2x),y",       eByte},
    {/* 92 */   "$%4.4x: jam",                  eImplied},
    {/* 93 */   "$%4.4x: sha ($%2.2x),y",       eByte},
    {/* 94 */   "$%4.4x: sty $%2.2x,x",         eByte},
    {/* 95 */   "$%4.4x: sta $%2.2x,x",         eByte},
    {/* 96 */   "$%4.4x: stx $%2.2x,y",         eByte},
    {/* 97 */   "$%4.4x: sax $%2.2x,y",         eByte},
    {/* 98 */   "$%4.4x: tya",                  eImplied},
    {/* 99 */   "$%4.4x: sta $%4.4x,y",         eWord},
    {/* 9a */   "$%4.4x: txs",                  eImplied},
    {/* 9b */   "$%4.4x: tas $%4.4x,y",         eWord},
    {/* 9c */   "$%4.4x: shy $%4.4x,x",         eWord},
    {/* 9d */   "$%4.4x: sta $%4.4x,x",         eWord},
    {/* 9e */   "$%4.4x: shx $%4.4x,y",         eWord},
    {/* 9f */   "$%4.4x: sha $%4.4x,y",         eWord},

    {/* a0 */   "$%4.4x: ldy #$%2.2x",          eByte},
    {/* a1 */   "$%4.4x: lda ($%2.2x,x)",       eByte},
    {/* a2 */   "$%4.4x: ldx #$%2.2x",          eByte},
    {/* a3 */   "$%4.4x: lax ($%2.2x,x)",       eByte},
    {/* a4 */   "$%4.4x: ldy $%2.2x",           eByte},
    {/* a5 */   "$%4.4x: lda $%2.2x",           eByte},
    {/* a6 */   "$%4.4x: ldx $%2.2x",           eByte},
    {/* a7 */   "$%4.4x: lax $%2.2x",           eByte},
    {/* a8 */   "$%4.4x: tay",                  eImplied},
    {/* a9 */   "$%4.4x: lda #$%2.2x",          eByte},
    {/* aa */   "$%4.4x: tax",                  eImplied},
    {/* ab */   "$%4.4x: lxa #$%2.2x",          eByte},
    {/* ac */   "$%4.4x: ldy $%4.4x",           eWord},
    {/* ad */   "$%4.4x: lda $%4.4x",           eWord},
    {/* ae */   "$%4.4x: ldx $%4.4x",           eWord},
    {/* af */   "$%4.4x: lax $%4.4x",           eWord},

    {/* b0 */   "$%4.4x: bcs $%4.4x",           eRelative},
    {/* b1 */   "$%4.4x: lda ($%2.2x),y",       eByte},
    {/* b2 */   "$%4.4x: jam",                  eImplied},
    {/* b3 */   "$%4.4x: lax ($%2.2x),y",       eByte},
    {/* b4 */   "$%4.4x: ldy $%2.2x,x",         eByte},
    {/* b5 */   "$%4.4x: lda $%2.2x,x",         eByte},
    {/* b6 */   "$%4.4x: ldx $%2.2x,y",         eByte},
    {/* b7 */   "$%4.4x: lax $%2.2x,y",         eByte},
    {/* b8 */   "$%4.4x: clv",                  eImplied},
    {/* b9 */   "$%4.4x: lda $%4.4x,y",         eWord},
    {/* ba */   "$%4.4x: tsx",                  eImplied},
    {/* bb */   "$%4.4x: las $%4.4x,y",         eWord},
    {/* bc */   "$%4.4x: ldy $%4.4x,x",         eWord},
    {/* bd */   "$%4.4x: lda $%4.4x,x",         eWord},
    {/* be */   "$%4.4x: ldx $%4.4x,y",         eWord},
    {/* bf */   "$%4.4x: lax $%4.4x,y",         eWord},

    {/* c0 */   "$%4.4x: cpy #$%2.2x",          eByte},
    {/* c1 */   "$%4.4x: cmp ($%2.2x,x)",       eByte},
    {/* c2 */   "$%4.4x: nop #$%2.2x",          eByte},
    {/* c3 */   "$%4.4x: dcp ($%2.2x,x)",       eByte},
    {/* c4 */   "$%4.4x: cpy $%2.2x",           eByte},
    {/* c5 */   "$%4.4x: cmp $%2.2x",           eByte},
    {/* c6 */   "$%4.4x: dec $%2.2x",           eByte},
    {/* c7 */   "$%4.4x: dcp $%2.2x",           eByte},
    {/* c8 */   "$%4.4x: iny",                  eImplied},
    {/* c9 */   "$%4.4x: cmp #$%2.2x",          eByte},
    {/* ca */   "$%4.4x: dex",                  eImplied},
    {/* cb */   "$%4.4x: sbx #$%2.2x",          eByte},
    {/* cc */   "$%4.4x: cpy $%4.4x",           eWord},
    {/* cd */   "$%4.4x: cmp $%4.4x",           eWord},
    {/* ce */   "$%4.4x: dec $%4.4x",           eWord},
    {/* cf */   "$%4.4x: dcp $%4.4x",           eWord},

    {/* d0 */   "$%4.4x: bne $%4.4x",           eRelative},
    {/* d1 */   "$%4.4x: cmp ($%2.2x),y",       eByte},
    {/* d2 */   "$%4.4x: jam",                  eImplied},
    {/* d3 */   "$%4.4x: dcp ($%2.2x),y",       eByte},
    {/* d4 */   "$%4.4x: nop $%2.2x,x",         eByte},
    {/* d5 */   "$%4.4x: cmp $%2.2x,x",         eByte},
    {/* d6 */   "$%4.4x: dec $%2.2x,x",         eByte},
    {/* d7 */   "$%4.4x: dcp $%2.2x,x",         eByte},
    {/* d8 */   "$%4.4x: cld",                  eImplied},
    {/* d9 */   "$%4.4x: cmp $%4.4x,y",         eWord},
    {/* da */   "$%4.4x: nop",                  eImplied},
    {/* db */   "$%4.4x: dcp $%4.4x,y",         eWord},
    {/* dc */   "$%4.4x: nop $%4.4x,x",         eWord},
    {/* dd */   "$%4.4x: cmp $%4.4x,x",         eWord},
    {/* de */   "$%4.4x: dec $%4.4x,x",         eWord},
    {/* df */   "$%4.4x: dcp $%4.4x,x",         eWord},

    {/* e0 */   "$%4.4x: cpx #$%2.2x",          eByte},
    {/* e1 */   "$%4.4x: sbc ($%2.2x,x)",       eByte},
    {/* e2 */   "$%4.4x: nop #$%2.2x",          eByte},
    {/* e3 */   "$%4.4x: isc ($%2.2x,x)",       eByte},
    {/* e4 */   "$%4.4x: cpx $%2.2x",           eByte},
    {/* e5 */   "$%4.4x: sbc $%2.2x",           eByte},
    {/* e6 */   "$%4.4x: inc $%2.2x",           eByte},
    {/* e7 */   "$%4.4x: isc $%2.2x",           eByte},
    {/* e8 */   "$%4.4x: inx",                  eImplied},
    {/* e9 */   "$%4.4x: sbc #$%2.2x",          eByte},
    {/* ea */   "$%4.4x: nop",                  eImplied},
    {/* eb */   "$%4.4x: usbc #$%2.2x",         eByte},
    {/* ec */   "$%4.4x: cpx $%4.4x",           eWord},
    {/* ed */   "$%4.4x: sbc $%4.4x",           eWord},
    {/* ee */   "$%4.4x: inc $%4.4x",           eWord},
    {/* ef */   "$%4.4x: isc $%4.4x",           eWord},

    {/* f0 */   "$%4.4x: beq $%4.4x",           eRelative},
    {/* f1 */   "$%4.4x: sbc ($%2.2x),y",       eByte},
    {/* f2 */   "$%4.4x: jam",                  eImplied},
    {/* f3 */   "$%4.4x: isc ($%2.2x),y",       eByte},
    {/* f4 */   "$%4.4x: nop $%2.2x,x",         eByte},
    {/* f5 */   "$%4.4x: sbc $%2.2x,x",         eByte},
    {/* f6 */   "$%4.4x: inc $%2.2x,x",         eByte},
    {/* f7 */   "$%4.4x: isc $%2.2x,x",         eByte},
    {/* f8 */   "$%4.4x: sed",                  eImplied},
    {/* f9 */   "$%4.4x: sbc $%4.4x,y",         eWord},
    {/* fa */   "$%4.4x: nop",                  eImplied},
    {/* fb */   "$%4.4x: isc $%4.4x,y",         eWord},
    {/* fc */   "$%4.4x: nop $%4.4x,x",         eWord},
    {/* fd */   "$%4.4x: sbc $%4.4x,x",         eWord},
    {/* fe */   "$%4.4x: inc $%4.4x,x",         eWord},
    {/* ff */   "$%4.4x: isc $%4.4x,x",         eWord},
};


static C6502Byte	zs_table[256];


/* ---------------------------------------- OPCODE MACROS
*/
#define HIBYTE(w)	((w)>>8)
#define LOBYTE(w)	((w)&0xff)

#define SET(v,b)	(v) |= (b)
#define CLR(v,b)	(v) &= ~(b)

#define DPAGE(a,b)	(((a) & 0xff00) != ((b) & 0xff00))

#define TSTATE(cpu,c)	cpu->cycles += c

#define SET_Z(cpu, val)	do						\
			{						\
			    if (val)					\
			    {						\
			    	CLR(cpu->SR, e6502_Zero);		\
			    }						\
			    else					\
			    {						\
			    	SET(cpu->SR, e6502_Zero);		\
			    }						\
			} while(0)

#define SET_S(cpu, val)	do						\
			{						\
			    if ((val) & 0x80)				\
			    {						\
			    	CLR(cpu->SR, e6502_Negative);		\
			    }						\
			    else					\
			    {						\
			    	SET(cpu->SR, e6502_Negative);		\
			    }						\
			} while(0)

#define SET_V(cpu, con)	do						\
			{						\
			    if (con)					\
			    {						\
			    	CLR(cpu->SR, e6502_Overflow);		\
			    }						\
			    else					\
			    {						\
			    	SET(cpu->SR, e6502_Overflow);		\
			    }						\
			} while(0)

#define SET_C(cpu, con)	do						\
			{						\
			    if (con)					\
			    {						\
			    	SET(cpu->SR, e6502_Carry);		\
			    }						\
			    else					\
			    {						\
			    	CLR(cpu->SR, e6502_Carry);		\
			    }						\
			} while(0)

#define SETSZ(cpu, val)	cpu->SR = cpu->SR & ~(e6502_Zero|e6502_Negative) \
					| zs_table[val]


#define ADCMACRO(cpu,val)						\
    do									\
    {									\
	C6502Word w;							\
									\
	w=(C6502Word)cpu->A+(C6502Word)val+CARRY(cpu);			\
									\
	/* Check decimal mode						\
	*/								\
	if (cpu->SR & e6502_Decimal)					\
	{								\
	    if (((cpu->A&0xf)+(val&0xf)+CARRY(cpu))>9)			\
		w+=6;							\
									\
	    SET_S(w);							\
	    SET_V(!((cpu->A^val)&0x80)&&((cpu->A^w)&0x80));		\
									\
	    if (w>0x90)							\
		w+=96;							\
	    SET_C((w&0xff0)>0xf0);					\
	}								\
	else								\
	{								\
	    SETSZ(w&0xff);						\
	    SET_V(!((cpu->A^val)&0x80)&&((cpu->A^w)&0x80));		\
	    SET_C(w&0x100);						\
	}								\
									\
	cpu->A=(C6502Byte)w;						\
    } while(0)


#define ANDMACRO(cpu,val)						\
    do									\
    {									\
	cpu->A&=val;							\
	SETSZ(cpu->A);							\
    } while(0)


#define ASLMACRO(cpu,val)						\
    do									\
    {									\
	SET_C(val&0x80);						\
	val=(val<<1)&0xff;						\
	SETSZ(val);							\
    } while(0)


#define BITMACRO(cpu,val)						\
    do									\
    {									\
	SET_S(val);							\
	SET_V(val&0x40);						\
	SET_Z(cpu->A&val);						\
    } while(0)


#define CMPMACRO(cpu,val)						\
    do									\
    {									\
	C6502Word w;							\
	w=((C6502Word)m6510->A)-((C6502Word)val);			\
	SET_C(w<0x0100);						\
	SETSZ(w&0xff);							\
    } while(0)


#define CPXMACRO(cpu,val)						\
    do									\
    {									\
	C6502Word w;							\
	w=((C6502Word)m6510->X)-((C6502Word)val);			\
	SET_C(w<0x100);							\
	SETSZ(w&0xff);							\
    } while(0)


#define CPYMACRO(cpu,val)						\
    do									\
    {									\
	C6502Word w;							\
	w=((C6502Word)m6510->Y)-((C6502Word)val);			\
	SET_C(w<0x100);							\
	SETSZ(w&0xff);							\
    } while(0)


#define DECMACRO(cpu,val)						\
    do									\
    {									\
	val--;								\
	SETSZ(val);							\
    } while(0)


#define EORMACRO(cpu,val)						\
    do									\
    {									\
	cpu->A^=val;							\
	SETSZ(cpu->A);							\
    } while(0)


#define INCMACRO(cpu,val)						\
    do									\
    {									\
	val++;								\
	SETSZ(val);							\
    } while(0)


#define LDAMACRO(cpu,val)						\
    do									\
    {									\
	cpu->A=val;							\
	SETSZ(cpu->A);							\
    } while(0)


#define LDXMACRO(cpu,val)						\
    do									\
    {									\
	cpu->X=val;							\
	SETSZ(cpu->X);							\
    } while(0)


#define LDYMACRO(cpu,val)						\
    do									\
    {									\
	cpu->Y=val;							\
	SETSZ(cpu->Y);							\
    } while(0)


#define LSRMACRO(cpu,val)						\
    do									\
    {									\
	SET_C(val&0x01);						\
	val=(val>>1);							\
	SETSZ(val);							\
    } while(0)


#define ORAMACRO(cpu,val)						\
    do									\
    {									\
	cpu->A|=val;							\
	SETSZ(cpu->A);							\
    } while(0)


#define ROLMACRO(cpu,val)						\
    do									\
    {									\
	C6502Byte nc;							\
	nc=(val&0x80);							\
	val=(val<<1)|CARRY(cpu);					\
	SETSZ(val);							\
	SET_C(nc);							\
    } while(0)


#define RORMACRO(cpu,val)						\
    do									\
    {									\
	C6502Byte nc;							\
	nc=(val&0x01);							\
	val=(val>>1)|(CARRY(m6510) ? 0x80 : 0x00);			\
	SETSZ(val);							\
	SET_C(nc);							\
    } while(0)


#define SBCMACRO(cpu,val)						\
    do									\
    {									\
	C6502Word w;							\
									\
	w=(C6502Word)cpu->A-(C6502Word)val-(CARRY(cpu)^1);		\
									\
	SETSZ(w&0xff);							\
	SET_V(!((cpu->A^w)&0x80)&&((cpu->A^val)&0x80));			\
									\
	if (cpu->SR & e6502_Decimal)					\
	{								\
	    if (((cpu->A&0x0f)-(CARRY(cpu)^1))<(val&0x0f))		\
		w-=6;							\
									\
	    if (w>0x99)							\
		w-=0x60;						\
	}								\
									\
	SET_C(w<0x100);							\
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
	SETSZ(cpu->A);							\
	SET_C(cpu->A&0x80);						\
    } while(0)


#define ARRMACRO(cpu,val)						\
    do									\
    {									\
	C6502Word t1,t2;						\
									\
	t1=cpu->A&val;							\
									\
	if (cpu->SR & e6502_Decimal)					\
	{								\
	    t2=t1|(CARRY(cpu)<<8);					\
	    t2>>=1;							\
									\
	    SET_S(CARRY(cpu));						\
	    SET_Z(!t2);							\
	    SET_V((t2^t1)&0x40);					\
									\
	    if (((t1&0xf)+(t1&0x1))>0x5)				\
		t2=(t2&0xf0)|((t2+0x6)&0xf);				\
									\
	    if (((t1&0xf0)+(t1&0x10))>0x50)				\
	    {								\
		t2=(t2&0x0f)|((t2+0x60)&0xf0);				\
		SET_C(1);						\
	    }								\
	    else							\
		SET_C(0);						\
									\
	    m6510->A=t2;						\
	}								\
	else								\
	{								\
	    t1=t1|(CARRY(m6510)<<8);					\
	    t1>>=1;							\
									\
	    SET_S(t1);							\
	    SET_Z(t1);							\
	    SET_C(t1&0x40);						\
	    SET_V((t1&0x40)^((t1&0x20)<<1));				\
									\
	    m6510->A=t1;						\
	}								\
    } while(0)


#define ASRMACRO(cpu,val)						\
    do									\
    {									\
	C6502Byte b;							\
									\
	b=cpu->A&val;							\
	SETSZ(cpu->A);							\
	SET_C(b&0x01);							\
	cpu->A=b>>1;							\
    } while(0)


#define DCPMACRO(cpu,val)						\
    do									\
    {									\
	val--;								\
	SETSZ((cpu->A-val));						\
	SET_C(cpu->A>=val);						\
    } while(0)


#define ISBMACRO(cpu,val)						\
    do									\
    {									\
	val++;								\
	_SBC(cpu,val);							\
    } while(0)


#define LASMACRO(cpu,val)						\
    do									\
    {									\
	cpu->Acpum6510->X=cpu->S=(cpu->SP&val);				\
	SETSZ(cpu->A);							\
    } while(0)


#define LAXMACRO(cpu,val)						\
    do									\
    {									\
	cpu->A=cpu->X=val;						\
	SETSZ(cpu->A);							\
    } while(0)


#define RLAMACRO(cpu,val)						\
    do									\
    {									\
	C6502Byte nc;							\
									\
	nc=(val&0x80);							\
	val=(val<<1)|CARRY(cpu);					\
	cpu->A&=val;							\
	SET_C(nc);							\
	SETSZ(cpu->A);							\
    } while(0)


#define RRAMACRO(cpu,val)						\
    do									\
    {									\
	C6502Byte nc;							\
									\
	nc=(val&0x01);							\
	val=(val>>1)|(CARRY(m6510)<<7);					\
	cpu->A&=val;							\
	SET_C(nc);							\
	ADCMACRO(cpu,val);						\
    } while(0)


#define SAXMACRO(cpu,val)						\
    val=cpu->A&cpu->X							\


#define SHAMACRO(cpu,val)						\
    val=cpu->A&cpu->X&((val+cpu->Y)>>8+1);				\


#define SLOMACRO(cpu,val)						\
    do									\
    {									\
	SET_C(val&0x80);						\
	val<<=1;							\
	cpu->A|=val;							\
	SETSZ(cpu->A);							\
    } while(0)


#define SREMACRO(cpu,val)						\
    do									\
    {									\
	SET_C(val&0x01);						\
	val>>=1;							\
	cpu->A^=val;							\
	SETSZ(cpu->A);							\
    } while(0)



/* ---------------------------------------- OPCODE FUNCTIONS
*/


/* ---------------------------------------- FUNCTION TABLES
*/
static OpcodeFunc	opcode_table[256];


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
    char output[80];
    DisassemblyOpcode *op;
    C6502Word old;
    C6502Word new;
    C6502Byte opcode;
    C6502Byte byte;
    C6502Relative relative;
    C6502Word word;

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
	    snprintf(output, sizeof output, op->format,
	    		(unsigned)old, (unsigned)byte);
            break;

        case eWord:
	    word = cpu->disread(cpu, (*pc)++);
	    word |= (C6502Word)cpu->disread(cpu, (*pc)++) << 8;
	    snprintf(output, sizeof output, op->format,
	    		(unsigned)old, (unsigned)word);
            break;

        case eRelative:
	    relative = (C6502Relative)cpu->disread(cpu, (*pc)++);
	    word = *pc + relative;
	    snprintf(output, sizeof output, op->format,
			(unsigned)old, (unsigned)word);
            break;
    }

    snprintf(cpu->disassem, sizeof cpu->disassem, "%-40s;", output);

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
    state->SP = cpu->SP;
    state->SR = cpu->SR;
    state->cycles = cpu->cycles;
}


void C6502SetState(C6502 *cpu, const C6502State *state)
{
    cpu->PC = state->PC;
    cpu->A = state->A;
    cpu->X = state->X;
    cpu->Y = state->Y;
    cpu->SP = state->SP;
    cpu->SR = state->SR;
    cpu->cycles = state->cycles;
}
