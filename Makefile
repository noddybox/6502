#
#    6502 - 6502 emulation
#
#    Copyright (C) 2027  Ian Cowburn <deathstation9000@gmail.com>
#
#    This program is free software; you can redistribute it and/or modify
#    it under the terms of the GNU General Public License as published by
#    the Free Software Foundation; either version 3 of the License, or
#    (at your option) any later version.
#
#    This program is distributed in the hope that it will be useful,
#    but WITHOUT ANY WARRANTY; without even the implied warranty of
#    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
#    GNU General Public License for more details.
#
#    You should have received a copy of the GNU General Public License
#    along with this program; if not, see <http://www.gnu.org/licenses/>
#
#    -------------------------------------------------------------------------
#
#    Makefile
#

emma: 6502.o emma.o expr.o
	$(CC) -g -o emma 6502.o emma.o expr.o

6502.o: 6502.c 6502.h
	$(CC) -g -c 6502.c

emma.o: emma.c 6502.h expr.h
	$(CC) -g -c emma.c

expr.o: expr.c expr.h
	$(CC) -g -c expr.c

clean:
	rm -f emma core *.o
