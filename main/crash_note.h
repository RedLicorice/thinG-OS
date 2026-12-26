#pragma once
// THE NOTE OF THE LAST CRASH: the panic handler of ESP-IDF prints the backtrace on the USB port only. This keeps it over
// the restart (RTC memory; a power off clears it), for a board with no cable: a line in the log at the start, and
// "crash" of GET /api/boards. Decode it with the ELF file of that build: xtensa-esp32s3-elf-addr2line -pfiaC -e tfn_os.elf
// <pc> ... (a RISC-V chip: riscv32-esp-elf-addr2line; after the first two, the addresses are guesses from the stack)
void crash_note_init(void);         // main.c, first
const char *crash_note_text(void);  // "" = this start is not after a crash; else "<version> <kind>: <pc> <pc> ..."
