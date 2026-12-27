# hxcpp-wiiu

Haxe C++ runtime + build toolchain for Nintendo consoles - **Wii U (wut)** and
**Wii (libogc)**.

Fork of [hxcpp](https://github.com/HaxeFoundation/hxcpp) with console support,
used by [G2X-WiiU](https://github.com/Ethantobot11/G2X-WiiU) and
[G2X-Wii](https://github.com/Ethantobot11/G2X-Wii).

## Targets

| Target | Define | Toolchain file | Outputs |
|--------|--------|----------------|---------|
| Wii U  | `-D wiiu -D cafe -D HAXEWIIU` | `toolchain/wiiu-toolchain.xml` | `.elf` → `.rpx` (+ `.wuhb` with `-D wuhb`) |
| Wii    | `-D wii` | `toolchain/wii-toolchain.xml`  | `.elf` → `.dol` |

Both share the PowerPC big-endian runtime paths. Wii U-only code (wut `whb`
logging, `coreinit` crash handler) stays guarded by `__WIIU__`/`HAXEWIIU`; the
Wii build uses libogc (`__WII__`/`HAXEWII`) with FAT (`sd:/`) init in `main()`.

### Wii U requirements

- devkitPro with `wut`, `wut-tools`, `devkitPPC` and `wiiu-sdl2*` portlibs.
- Output via `elf2rpl` (RPX) and `wuhbtool` (WUHB).

### Wii requirements

- devkitPro with `devkitPPC`, and pacman packages:

      pacman -S libogc libfat-ogc wii-sdl2 wii-sdl2_image wii-sdl2_mixer

- `python3` on PATH: the `.elf → .dol` postlink runs `tools/elf2dol.py`
  (a small ELF→DOL converter included in this repo). Build via
  `powerpc-eabi-g++ -mrvl -mcpu=750 ...` (see `toolchain/wii-toolchain.xml`).

## Using it

```
haxelib dev hxcpp <path to this repo>
haxelib run hxcpp setup       # compile the build tool (needs haxe + neko)
```

Then in a project:

```
# Wii U
haxe build.hxml               # -D wiiu -D cafe -D HAXEWIIU -D sdl -D sdl_image -D sdl_mixer

# Wii
haxe build.hxml               # -D wii -D sdl -D sdl_image -D sdl_mixer
```

## Notes

- Both consoles are big-endian PowerPC (`-DHXCPP_BIG_ENDIAN`).
- RPX files cannot contain TLS segments, so the runtime avoids `thread_local`
  on Wii U (and uses the same static-storage paths on Wii).
- `-D HXCPP_WIIU_UDP_LOG` / `-D HXCPP_WIIU_CONSOLE` add Wii U boot logging.
