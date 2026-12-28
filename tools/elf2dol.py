#!/usr/bin/env python3
"""Minimal ELF -> DOL converter for Nintendo Wii homebrew.

Reads a PowerPC ELF (powerpc-eabi, 32-bit; also handles 64-bit) and writes a
.dol executable loadable by the Homebrew Channel / Dolphin / USB loaders.
The DOL format is a fixed 0x100-byte header followed by 7 text + 11 data
sections.

Wii Menu channels need one extra piece: a Wii starts a channel's program at
physical 0x3400 with translation off, while a vWii (the Wii U's BC-NAND)
jumps to the DOL's entry field with translation on. Neither starts libogc's
entry directly. A small boot stub (tools/wii_channel_start.S) is placed at
0x80003400 as the first text section; the DOL entry field points at its
vWii entry (0x80003408) and the stub sets up caches/BATs and jumps to the
application's original entry (0x80003f00). The same DOL then works from the
Wii Menu (Wii and vWii), the Homebrew Channel and Dolphin.

Usage: elf2dol.py input.elf output.dol
"""
import os
import shutil
import struct
import subprocess
import sys
import tempfile

CHANNEL_STUB_ADDR = 0x80003400
CHANNEL_STUB_MARK = b"RFTW"
CHANNEL_STUB_VWII_ENTRY = CHANNEL_STUB_ADDR + 8
# A Wii channel's first code starts here; our stub must stay below it.
LIBOGC_ENTRY_MIN = 0x80003f00
LIBOGC_ENTRY_MAX = 0x80004000


def find_tool(name):
    """Locate a devkitPPC tool (as / ld / objcopy)."""
    exe = name + (".exe" if os.name == "nt" else "")
    candidates = []
    for env in ("DEVKITPPC", "DEVKITPRO"):
        base = os.environ.get(env)
        if not base:
            continue
        if env == "DEVKITPRO":
            base = os.path.join(base, "devkitPPC")
        candidates.append(os.path.join(base, "bin", exe))
    for c in candidates:
        if os.path.isfile(c):
            return c
    found = shutil.which(name)
    if found:
        return found
    raise SystemExit("elf2dol: could not find %s (is devkitPPC on PATH?)" % name)


def build_channel_stub(entry):
    """Assemble tools/wii_channel_start.S with `channel_entry` = entry."""
    src = os.path.join(os.path.dirname(os.path.abspath(__file__)), "wii_channel_start.S")
    if not os.path.isfile(src):
        raise SystemExit("elf2dol: channel stub source missing: %s" % src)
    asm = find_tool("powerpc-eabi-as")
    ld = find_tool("powerpc-eabi-ld")
    objcopy = find_tool("powerpc-eabi-objcopy")
    tmp = tempfile.mkdtemp(prefix="elf2dol_")
    try:
        obj = os.path.join(tmp, "stub.o")
        elf = os.path.join(tmp, "stub.elf")
        raw = os.path.join(tmp, "stub.bin")
        subprocess.check_call([asm, "-mbig", "--defsym", "channel_entry=0x%08x" % entry,
                               "-o", obj, src])
        subprocess.check_call([ld, "-m", "elf32ppc", "-Ttext=0x%08x" % CHANNEL_STUB_ADDR,
                               "-n", "-o", elf, obj])
        subprocess.check_call([objcopy, "-O", "binary", "-j", ".text", elf, raw])
        with open(raw, "rb") as f:
            stub = bytearray(f.read())
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    if len(stub) < 12 or bytes(stub[4:8]) != CHANNEL_STUB_MARK:
        raise SystemExit("elf2dol: channel stub is malformed (missing RFTW mark)")
    # DOL section sizes are 32-byte aligned, like retail channels.
    stub += bytes(-len(stub) % 32)
    return bytes(stub)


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

    # BSS: difference between memsz and filesz of the last segment that has one.
    bss_addr = 0
    bss_size = 0
    for s in segs:
        if s["memsz"] > s["filesz"]:
            bss_addr = s["addr"] + s["filesz"]
            bss_size = s["memsz"] - s["filesz"]
    if bss_size:
        bss_size = (bss_size + 31) & ~31

    # Add the Wii/vWii channel boot stub at 0x80003400 unless a section is
    # already there. libogc links the application at 0x80003f00.
    stub = None
    dol_entry = entry
    if not any(s["addr"] == CHANNEL_STUB_ADDR for s in text):
        if not (LIBOGC_ENTRY_MIN <= entry < LIBOGC_ENTRY_MAX):
            raise SystemExit("elf2dol: unexpected entry %08x for a libogc Wii app" % entry)
        stub = build_channel_stub(entry)
        stub_end = CHANNEL_STUB_ADDR + len(stub)
        for s in segs:
            lo, hi = s["addr"], s["addr"] + max(s["filesz"], s["memsz"])
            if s["filesz"] and lo < stub_end and CHANNEL_STUB_ADDR < hi:
                raise SystemExit("elf2dol: section %08x+%x overlaps the channel stub" % (lo, s["filesz"]))
        if bss_size and bss_addr < stub_end and CHANNEL_STUB_ADDR < bss_addr + bss_size:
            raise SystemExit("elf2dol: bss overlaps the channel stub")
        text.insert(0, {"flags": 0, "file_off": 0, "addr": CHANNEL_STUB_ADDR,
                        "filesz": len(stub), "memsz": len(stub), "stub": True})
        dol_entry = CHANNEL_STUB_VWII_ENTRY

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
        payload = stub if s.get("stub") else elf_data[s["file_off"]:s["file_off"] + s["filesz"]]
        if s.get("stub"):
            cur += -cur % 32
        struct.pack_into(">I", header, 0x000 + i * 4, cur)        # file offset
        struct.pack_into(">I", header, 0x048 + i * 4, s["addr"])  # load address
        struct.pack_into(">I", header, 0x090 + i * 4, s["filesz"])  # size
        payloads.append((cur, payload))
        cur += len(payload)
    for i, s in enumerate(data):
        payload = elf_data[s["file_off"]:s["file_off"] + s["filesz"]]
        struct.pack_into(">I", header, 0x01C + i * 4, cur)        # file offset
        struct.pack_into(">I", header, 0x064 + i * 4, s["addr"])  # load address
        struct.pack_into(">I", header, 0x0AC + i * 4, s["filesz"])  # size
        payloads.append((cur, payload))
        cur += len(payload)

    struct.pack_into(">I", header, 0xD8, bss_addr)
    struct.pack_into(">I", header, 0xDC, bss_size)
    struct.pack_into(">I", header, 0xE0, dol_entry)

    out += header
    for off, payload in payloads:
        if len(out) < off:
            out += bytes(off - len(out))
        out += payload
    with open(sys.argv[2], "wb") as f:
        f.write(out)
    print("elf2dol: %s -> %s (entry %08x%s, %d text, %d data, bss %08x+%x)"
          % (sys.argv[1], sys.argv[2], dol_entry,
             " [app %08x]" % entry if stub is not None else "",
             len(text), len(data), bss_addr, bss_size))


if __name__ == "__main__":
    main()
