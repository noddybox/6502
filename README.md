# 6502

6502 is a simple CPU emulation that can be incorporated by adding 6520.h and
6502.c into your project and building them as part of your sources.  The code 
in the CPU emulation uses just ISO features though it does check that types are
as expected and calls an exit routine if they are not.

If you make in this directory, it will make `emma`, a testbed for the processor.

It includes the the functional tests and listing from
[Klaus Dormann's tests](https://github.com/Klaus2m5/6502_65C02_functional_tests)
which can be trapped in EMMA.

# Using

Simply add `6502.c` and `6502.h` to your project.  All other files in the
repository are just for testing the CPU.
