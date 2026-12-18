#!/usr/bin/env python3
"""SAM3DS Build 24 (patch 31, registry class 77) link check.

Fails (exit 1) if the linked ELF contains any weak-UNDEFINED SAMMP_
destructor symbol (SAMMP_...D0Ev/D1Ev/D2Ev). That was the class-77
defect: COMDAT group-signature collision discarded the MP copy of
every shared entity class's destructor group, the symbols bound to
0, and every affected vtable's deleting-destructor slot was NULL --
CEntity::Destroy's inlined RemReference tail-jumped to address 0 at
TSE session start (B23 dump 35).

Usage: sam3ds-check-dtors.py <binutils-dir> <elf>
"""
import subprocess, sys

def main():
    bindir, elf = sys.argv[1], sys.argv[2]
    nm = bindir + "/arm-none-eabi-nm"
    out = subprocess.check_output([nm, elf]).decode()
    bad = []
    for line in out.splitlines():
        parts = line.split()
        # weak undefined symbols print as: "         w NAME"
        if len(parts) == 2 and parts[0] == "w":
            name = parts[1]
            if name.startswith("SAMMP_") and (name.endswith("D0Ev") or
                                              name.endswith("D1Ev") or
                                              name.endswith("D2Ev")):
                bad.append(name)
    if bad:
        print(f"sam3ds-check-dtors: FATAL: {len(bad)} weak-undefined SAMMP_ "
              f"destructor symbols in {elf} (class 77):", file=sys.stderr)
        for b in bad[:10]:
            print(f"  {b}", file=sys.stderr)
        return 1
    print("sam3ds-check-dtors: OK -- no weak-undefined SAMMP_ destructors")
    return 0

if __name__ == "__main__":
    sys.exit(main())
