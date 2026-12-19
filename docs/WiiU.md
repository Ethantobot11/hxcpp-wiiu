# Nintendo Wii U (wut) target

hxcpp can cross-compile Haxe/C++ code for the Wii U with devkitPPC and wut.

## Requirements

- devkitPro with `devkitPPC`, `wut` and the Wii U portlibs
- `DEVKITPRO` pointing at the install (or pass `-D DKP_PATH=C:/devkitPro`)

## Building the build tool

The build tool is written in Haxe and compiled to `hxcpp.n`:

```sh
cd tools/hxcpp
haxe compile.hxml
```

## Compiling an app

Add the Wii U defines to a normal `-cpp` build:

```hxml
-D wiiu
-D cafe
-D HAXEWIIU
-cpp build
```

`wiiu`, `cafe` or `wut` selects the `wiiu` toolchain, which:

- sets `DKP_PATH` (from `-D DKP_PATH`, `DEVKITPRO`, or `C:/devkitPro`)
- uses `powerpc-eabi-g++` / `ar` / `ranlib` / `strip`
- compiles for the Espresso PowerPC 750 in big endian mode
- links with `wut.specs` and `libwut`
- converts the linked ELF to `Main.rpx` with `elf2rpl`

The linker output is `Main.elf`; the RPX is written next to it.

## RPX and WUHB

- `.rpx` is the executable format loaded by Aroma / the Wii U menu.
  It is produced by `elf2rpl` after linking.
- `.wuhb` is a bundle with the RPX, romfs content and metadata.
  It is produced by `wuhbtool`.

Add `-D wuhb` to also create `Main.wuhb`:

```hxml
-D wuhb
-D WUHB_NAME="My app"
-D WUHB_SHORT_NAME="MyApp"
-D WUHB_AUTHOR="Me"
```

For a WUHB that contains romfs files, use `wuhbtool --content=romfs`
(see the G2X-WiiU Makefile).

## Optional libraries

| Define | Links |
|--------|-------|
| `-D sdl` | SDL2 |
| `-D sdl_image` | SDL2_image (+ webp, png, jpeg, z) |
| `-D sdl_ttf` | SDL2_ttf (+ freetype, harfbuzz, brotli, bz2, png, z) |
| `-D sdl_mixer` | SDL2_mixer (+ modplug, mpg123, vorbis) |
| `-D romfs` | romfs-wiiu |

## Notes

- The Wii U is big endian; `HXCPP_BIG_ENDIAN` is set automatically.
- RPX files cannot contain TLS segments, so avoid `thread_local` in code
  linked into an RPX (`src/hx/Thread.cpp` already uses the pthread path).
- Dynamic library loading (`dlopen`) is not available.
