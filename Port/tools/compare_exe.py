"""Proves that the matching build did not change: compares two Ragexe.exe
builds section by section.

Usage:
    python Port/tools/compare_exe.py <new Ragexe.exe> <baseline Ragexe.exe> [pefile dir]

Build the baseline from a clean checkout before your change, keep a copy, then
rebuild after the change (a full clean build: delete build/exe and set
RODECOMP_OBJECT_CACHE=off) and compare. Only the debug directory (PDB GUID,
timestamps) may differ. Exit code 0 when the build is unchanged, 1 otherwise.

Needs `pefile` (pip install pefile); the optional third argument is a
directory to import it from.
"""
import sys

if len(sys.argv) > 3:
    sys.path.insert(0, sys.argv[3])
import pefile  # noqa: E402


def main() -> int:
    new, baseline = pefile.PE(sys.argv[1]), pefile.PE(sys.argv[2])
    new_sections = {s.Name.rstrip(b'\0').decode(): s for s in new.sections}
    old_sections = {s.Name.rstrip(b'\0').decode(): s for s in baseline.sections}

    # Ranges (RVAs) that legitimately differ between two links: the debug
    # data directory and the data the debug entries point to.
    directory = new.OPTIONAL_HEADER.DATA_DIRECTORY[6]
    allowed = [(directory.VirtualAddress, directory.VirtualAddress + directory.Size)]
    for entry in getattr(new, 'DIRECTORY_ENTRY_DEBUG', []):
        allowed.append((entry.struct.AddressOfRawData, entry.struct.AddressOfRawData + entry.struct.SizeOfData))

    unchanged = list(new_sections) == list(old_sections)
    if not unchanged:
        print('  section lists differ:', list(new_sections), list(old_sections))
    for name, section in new_sections.items():
        if name not in old_sections:
            continue
        x, y = section.get_data(), old_sections[name].get_data()
        diffs = [section.VirtualAddress + i for i in range(min(len(x), len(y))) if x[i] != y[i]]
        outside = [rva for rva in diffs if not any(lo <= rva < hi for lo, hi in allowed)]
        unchanged = unchanged and not outside and len(x) == len(y)
        if x == y:
            print(f'  {name:7} identical')
        else:
            print(f'  {name:7} {len(diffs)} bytes differ, {len(outside)} outside debug metadata')
    print('MATCHING BUILD UNCHANGED' if unchanged else 'MATCHING BUILD CHANGED')
    return 0 if unchanged else 1


if __name__ == '__main__':
    sys.exit(main())
