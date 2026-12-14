#!/usr/bin/env python3
"""Print flash / RAM use of the firmware ELF against the CH32V003 budget."""
import subprocess, sys
elf = sys.argv[1]
out = subprocess.run(["llvm-size", "-A", elf], capture_output=True, text=True).stdout
sec = {l.split()[0]: int(l.split()[1]) for l in out.splitlines() if l.startswith(".")}
flash = sec.get(".init", 0) + sec.get(".text", 0) + sec.get(".data", 0)
ram = sec.get(".data", 0) + sec.get(".bss", 0)
print(f"Flash: {flash} / 15360 bytes ({100*flash/15360:.0f} %)  [last 1 KB = settings store]")
print(f"RAM:   {ram} / 2048 bytes ({100*ram/2048:.0f} %), stack gets {2048-ram} bytes")
sys.exit(0 if flash <= 15360 and ram <= 2048 - 400 else 1)
