# 6502

6502 is a simple CPU emulation that can be incorporated by adding 6520.h and
6502.c into your project and building them as part of your sources.  The code 
in the CPU emulation uses just ISO features though it does check that types are
as expected and calls an exit routine if they are not.

If you make in this directory, it will make `emma`, a testbed for the processor.

It includes the CPU test
[6502-tests-generic.20221022T231937.dat](https://github.com/tom-seddon/6502-tests/blob/main/releases/6502-tests-generic.20221022T231937.dat)
renamed to `test.dat`.
