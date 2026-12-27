#!/usr/bin/env python3
"""Minimal ELF -> DOL converter for Nintendo Wii homebrew.

Reads a PowerPC ELF (powerpc-eabi, 32-bit; also handles 64-bit) and writes a
.dol executable loadable by the Homebrew Channel / Dolphin / USB loaders.
The DOL format is a fixed 0x100-byte header followed by 7 text + 11 data
sections.

Usage: elf2dol.py input.elf output.dol
"""
import struct
import sys


def parse_elf(path):
    with open(path, "rb") as f:
        data = f.read()
    if data[:4] != b"\x7fELF":
        raise SystemExit("not an ELF file: %s" % path)
    elfclass = data[4]
    endian = "<" if data[5] == 1 else ">"  # PowerPC ELF is big-endian
    if elfclass == 1:
        # 32-bit
        e_entry = struct.unpack_from(endian + "I", data, 0x18)[0]
        e_phoff = struct.unpack_from(endian + "I", data, 0x1C)[0]
        e_phentsize = struct.unpack_from(endian + "H", data, 0x2A)[0]
        e_phnum = struct.unpack_from(endian + "H", data, 0x2C)[0]
        segs = []
        for i in range(e_phnum):
            off = e_phoff + i * e_phentsize
            p_type, p_offset, p_vaddr = struct.unpack_from(endian + "III", data, off)
            if p_type != 1:  # PT_LOAD
                continue
            p_paddr, p_filesz, p_memsz, p_flags = struct.unpack_from(endian + "IIII", data, off + 0x0C)
            segs.append({
                "flags": p_flags,
                "file_off": p_offset,
                "addr": p_vaddr,
                "filesz": p_filesz,
                "memsz": p_memsz,
            })
        return data, e_entry, segs
    elif elfclass == 2:
        # 64-bit
        e_phoff = struct.unpack_from(endian + "Q", data, 0x20)[0]
        e_entry = struct.unpack_from(endian + "Q", data, 0x18)[0]
        e_phentsize = struct.unpack_from(endian + "H", data, 0x36)[0]
        e_phnum = struct.unpack_from(endian + "H", data, 0x38)[0]
        segs = []
        for i in range(e_phnum):
            off = e_phoff + i * e_phentsize
            p_type, p_flags = struct.unpack_from(endian + "II", data, off)
            if p_type != 1:
                continue
            p_offset, p_vaddr, p_paddr, p_filesz, p_memsz, p_align = struct.unpack_from(endian + "QQQQQQ", data, off + 8)
            segs.append({
                "flags": p_flags,
                "file_off": p_offset,
                "addr": p_vaddr,
                "filesz": p_filesz,
                "memsz": p_memsz,
            })
        return data, e_entry, segs
    raise SystemExit("unsupported ELF class %d" % elfclass)


def main():
    if len(sys.argv) != 3:
        raise SystemExit("usage: elf2dol.py input.elf output.dol")
    elf_data, entry, segs = parse_elf(sys.argv[1])
    if not segs:
        raise SystemExit("no PT_LOAD segments found")

    # Split into text (read/exec, not writable) and data (writable).
    # Skip zero-file-size segments (e.g. the ELF's placeholder/PHDR segment
    # or the bss-only segment).
    text = [s for s in segs if not (s["flags"] & 0x2) and s["filesz"] > 0]
    data = [s for s in segs if (s["flags"] & 0x2) and s["filesz"] > 0]
    text.sort(key=lambda s: s["addr"])
    data.sort(key=lambda s: s["addr"])
    if len(text) > 7:
        raise SystemExit("too many text segments (%d, max 7)" % len(text))
    if len(data) > 11:
        raise SystemExit("too many data segments (%d, max 11)" % len(data))

    out = bytearray()
    header = bytearray(0x100)

    # DOL header layout (big-endian):
    #   0x000..0x01B  7  text file offsets      (offsets[0..6])
    #   0x01C..0x047  11 data file offsets      (offsets[7..17])
    #   0x048..0x063  7  text load addresses
    #   0x064..0x08F  11 data load addresses
    #   0x090..0x0AB  7  text sizes
    #   0x0AC..0x0C7  11 data sizes  (ends at 0xD8)
    #   0x0D8 bss address, 0x0DC bss size, 0x0E0 entry point
    payloads = []
    cur = 0x100
    for i, s in enumerate(text):
        struct.pack_into(">I", header, 0x000 + i * 4, cur)        # file offset
        struct.pack_into(">I", header, 0x048 + i * 4, s["addr"])  # load address
        struct.pack_into(">I", header, 0x090 + i * 4, s["filesz"])  # size
        payload = elf_data[s["file_off"]:s["file_off"] + s["filesz"]]
        payloads.append(payload)
        cur += len(payload)
    for i, s in enumerate(data):
        struct.pack_into(">I", header, 0x01C + i * 4, cur)        # file offset
        struct.pack_into(">I", header, 0x064 + i * 4, s["addr"])  # load address
        struct.pack_into(">I", header, 0x0AC + i * 4, s["filesz"])  # size
        payload = elf_data[s["file_off"]:s["file_off"] + s["filesz"]]
        payloads.append(payload)
        cur += len(payload)

    # BSS: difference between memsz and filesz of the last segment that has one.
    bss_addr = 0
    bss_size = 0
    for s in segs:
        if s["memsz"] > s["filesz"]:
            bss_addr = s["addr"] + s["filesz"]
            bss_size = s["memsz"] - s["filesz"]
    if bss_size:
        bss_size = (bss_size + 31) & ~31
    struct.pack_into(">I", header, 0xD8, bss_addr)
    struct.pack_into(">I", header, 0xDC, bss_size)
    struct.pack_into(">I", header, 0xE0, entry)

    out += header
    for p in payloads:
        out += p
    with open(sys.argv[2], "wb") as f:
        f.write(out)
    print("elf2dol: %s -> %s (entry %08x, %d text, %d data, bss %08x+%x)"
          % (sys.argv[1], sys.argv[2], entry, len(text), len(data), bss_addr, bss_size))


if __name__ == "__main__":
    main()
