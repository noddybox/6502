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

    6502 definitions

*/

#ifndef C6502_H
#define C6502_H

/* ---------------------------------------- TYPES
*/

/* Large unsigned type
*/
typedef unsigned long C6502Val;


/* 8-bit type.  The emulation will exit via the exit routine if this isn't
   8 bits.
*/
typedef unsigned char C6502Byte;


/* 8-bit signed type.  The emulation will exit via the exit routine is this
   isn't 8-bits.  We assume this is 2's complement.
*/
typedef signed char C6502Relative;


/* 16-bit type.  The emulation will exit via the exit routine if this isn't
   16 bits.
*/
typedef unsigned short C6502Word;


/* The processor
*/
struct C6502;
typedef struct C6502 C6502;


/* The processor state
*/
typedef struct
{
    C6502Word		PC;	/* Program counter */

    C6502Byte		A;	/* Accumulator */
    C6502Byte		X;	/* X index */
    C6502Byte		Y;	/* Y index */
    C6502Byte		P;	/* Processor status */
    C6502Byte		S;	/* Stacvk pointer */

    C6502Val		cycles;
} C6502State;


/* Interfaces used to handle memory
*/
typedef	C6502Byte       (*C6502ReadMemory)(C6502 *cpu, C6502Word address);
typedef	void	        (*C6502WriteMemory)(C6502 *cpu,
                                            C6502Word address,
                                            C6502Byte value);



/* Exit routine.  Called if the emulation doesn't like the size of data
   types.  Should display the passed message if possible.
*/
typedef void	(*C6502Exit)(const char *message);


/* Callback.  Callback should return TRUE for processing to continue.
*/
typedef int	(*C6502Callback)(C6502 *cpu, C6502Val current_cycles);


/* Callback reasons

   e6502_Instruction	Called before the initial fetch for an instruction.

   e6502_BRK		Called when a BRK is executed.

   e6502_JAM		Called when the CPU hits an opcode that jams the CPU.

   e6502_RTI		Called when the RTI instruction is executed
*/
typedef enum
{
    e6502_Instruction,
    e6502_BRK,
    e6502_JAM,
    e6502_RTI,
    e6502_NO_CALLBACK
} C6502CallbackReason;

/* Defines cycle timers
*/
typedef enum
{
    e6502_TIMER_1,
    e6502_TIMER_2,
    e6502_TIMER_3,
    e6502_NO_TIMERS
} C6502Timer;


/* Flags in the F register
*/
typedef enum
{
    e6502_Carry			= 0x01,
    e6502_Zero			= 0x02,
    e6502_InterruptDisable	= 0x04,
    e6502_Decimal		= 0x08,
    e6502_Break			= 0x10,
    e6502_Flag5			= 0x20,
    e6502_Overflow		= 0x40,
    e6502_Negative		= 0x80
} C6502FlagRegister;


/* Labels are stored as an array, where a NULL in the label field marks
   the end of the list.  Each entry in the list is simply a mapping from
   an address to a symbolic name.
*/
typedef struct
{
    C6502Word	address;
    const char	*label;
} C6502Label;


/* ---------------------------------------- INTERFACES
*/


/* Initialises the processor.  
*/
C6502		*C6502Init(C6502ReadMemory read_memory,
			   C6502WriteMemory write_memory,
			   C6502ReadMemory read_for_disassem,
			   C6502Exit exit_routine);


/* Resets the processor.
*/
void		C6502Reset(C6502 *cpu);


/* Lodge a callback to be invoked after special events.  Returns FALSE
   if the callback couldn't be lodged (there is a max of 10 callbacks per
   reason).
*/
int		C6502LodgeCallback(C6502 *cpu,
				   C6502CallbackReason reason,
				   C6502Callback callback);


/* Remove a callback.  Does nothing if reason was not lodged with
   C6502LodgeCallback()
*/
void		C6502RemoveCallback(C6502 *cpu,
				    C6502CallbackReason reason,
				    C6502Callback callback);


/* Cause an interrupt before the next opcode.
*/
void		C6502Interrupt(C6502 *cpu);


/* Cause an NMI
*/
void		C6502NMI(C6502 *cpu);


/* Execute a single instruction.  Returns FALSE if any callback returned
   FALSE.
*/
int		C6502SingleStep(C6502 *cpu);


/* Executes until a callback returns FALSE (never returns otherwise)
*/
void		C6502Exec(C6502 *cpu);


/* Manipulate the program counter of the 6502
*/
C6502Word	C6502PC(C6502 *cpu);
void		C6502SetPC(C6502 *cpu, C6502Word pc);

/* Manipulate the cycle count of the 6502
*/
C6502Val	C6502Cycles(C6502 *cpu);
void		C6502ResetCycles(C6502 *cpu, C6502Val cycles);

/* Timers that count in cycle counts
*/
C6502Val	C6502GetTimer(C6502 *cpu, C6502Timer timer);
void		C6502SetTimer(C6502 *cpu, C6502Timer timer, C6502Val cycles);


/* Set address to label mappings for the disassembler
*/
void		C6502SetLabels(C6502 *cpu, C6502Label labels[]);


/* Simple disassembly of memory accessed through read_for_disassem.
   addr is updated on exit with the next opcode to disassemble.
   The return is internal static storage for each CPU instance and overwritten
   on a subsequent call.
   If include_address is TRUE then the address of the opcode is included in the
   output.
*/
const char	*C6502Disassemble(C6502 *cpu,
				  C6502Word *addr,
				  int include_address);

/* Get and set the state of the processor.
*/
void		C6502GetState(C6502 *cpu, C6502State *state);
void		C6502SetState(C6502 *cpu, const C6502State *state);

#endif
