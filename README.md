# DSbag — a tiny DS emulator that runs on very low-end phones

> **Goal:** boot and play Nintendo DS homebrew (and many 2D games) on a **Redmi A3-class phone** (MediaTek Helio G36, 3 GB RAM) — the kind of device most emulators ignore.
> Note: this is a **DS** (dual-screen, 2004) emulator, not a 3DS emulator.

[![CI](https://github.com/Junepo9/DSbag/actions/workflows/ci.yml/badge.svg)](https://github.com/Junepo9/DSbag/actions/workflows/ci.yml)

Pure **C++17, zero dependencies**. No JIT, no translation buffers, no heap churn in the hot loop. Total core RAM is ~10 MiB, so it coexists happily with Android itself on a 3 GB device.

---

## Status (honest)

| Subsystem | State |
|---|---|
| ARM9 (ARMv5TE) + ARM7 (ARMv4T) interpreters | ✅ ARM + Thumb |
| Memory map (WRAM, VRAM banks, IO, cart ROM window) | ✅ |
| 2D GPU — text BGs, affine BGs, OBJ sprites, palettes, both screens | ✅ |
| 3D GPU (GX) — software rasterizer, transforms, flat-shaded triangles | ⚠️ subset (see below) |
| Timers, basic IRQ dispatch, KEYINPUT, touch coordinates | ✅ minimal |
| SPU audio | ❌ stubbed (silent) |
| BIOS HLE (SWI) | ⚠️ vectors only; most SWIs are no-ops |
| Save files, Wi-Fi, camera, DSi features | ❌ not yet |

This is a **bootable 2D core with a basic 3D path**, not a finished commercial-game emulator. 2D homebrew demos and classic-style DS titles are the target; fully-featured 3D commercial games will need the GX/matrix work itemised under [Roadmap](#roadmap).

---

## Why it's fast enough for a Helio G36

- **Threaded interpreters, not a JIT.** One big `switch` per instruction with a small block cache. No code generation means no JIT memory, no W^X headaches, and tiny binary size.
- **Flat memory image.** Each CPU sees one contiguous buffer; VRAM bank registers are pointer remaps, never copies.
- **Software 2D rasterizer writes RGB555 directly** into a 256×192 framebuffer — no texture uploads, no GPU driver surprises on cheap Mali/PowerVR parts.
- **Fixed-step scheduling:** both CPUs + timers + IRQs are stepped per video frame (33.5 MHz / 60). Simple, deterministic, and cheap.
- **No exceptions, no RTTI, `-O2`.** Built with `-fno-exceptions -fno-rtti` (see `CMakeLists.txt`).

### Memory budget (approx.)

| Region | Size |
|---|---|
| ARM9 main RAM (4 MiB WRAM) + DTCM/ITCM | ~4.1 MiB |
| Shared WRAM + ARM7 IWRAM | ~128 KiB |
| VRAM image (all banks) | ~656 KiB |
| Framebuffers (2× 256×192×2) | ~192 KiB |
| Predecode caches | ~4 MiB |
| **Total core** | **~10 MiB** |

---

## Quick start

### Desktop / CI (headless — no display needed)

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j4
python3 test/make_test_rom.py build/test_text.nds
./build/dsbag-headless build/test_text.nds --frames 60 --out shot.ppm
```

The headless tool boots a ROM, runs N frames, dumps the top screen as a PPM image, and prints cycle counts + effective FPS. Every push runs this in GitHub Actions and uploads `shot.ppm` as an artifact — use it to eyeball progress without a phone.

### Try your own ROM

```sh
./build/dsbag-headless path/to/game.nds --frames 600 --out shot.ppm
```

You must supply your own legally-dumped ROMs. No ROMs or BIOS files are included or ever will be.

### Android (planned)

The core is frontend-agnostic: `dsbag::System` exposes `framebuffer()` / `subFramebuffer()` (RGB555) plus `setKeys()` / `setTouch()`. The intended Android frontend is a thin NDK `SurfaceView` app that blits those buffers and forwards touch input — no emulator changes needed. Contributions welcome.

---

## Architecture

```
                    ┌──────────────────────────────┐
  Cart ROM ────────►│  System (frame scheduler)    │
                    │  ARM9 ──┐   ARM7 ──┐         │
                    │  timers │   timers │         │
                    └────┬────┴────┬─────┴─────────┘
                         │ Bus (memory map, IO, VRAM banks)
              ┌──────────▼────┐  ┌▼──────────────┐
              │ GPU2D (×2)    │  │ GPU3D (GX FIFO)│
              │ text/affine/  │  │ software raster│
              │ OBJ           │  │ triangles      │
              └───────────────┘  └───────────────┘
```

- `core/dsbag.h` — public API (CPU, Bus, GPU2D, GPU3D, System)
- `core/cpu.cpp` — ARM + Thumb interpreter, banked registers, flags/shifter
- `core/bus.cpp` — DS memory map, VRAM bank windows, IO registers, timers, IRQ service, cart window, RTC stub
- `core/gpu2d.cpp` — both 2D engines: text BGs, affine BGs, OBJ sprites & palettes
- `core/gpu3d.cpp` — GX FIFO subset, matrix stacks, software triangle rasterizer
- `core/system.cpp` — NDS header parse, HLE boot (direct-to-RAM), frame loop, PPM dump
- `tools/headless.cpp` — CLI runner used by CI
- `test/make_test_rom.py` — synthetic test ROM generator (no copyrighted material)

---

## 3D support — what works, what's next

Works today (vertex-colour path): matrix identity/load/stack basics, `VTX_16`/`VTX_10`/`VTX_XY`, `BEGIN_VTXS`/`END_VTXS` (triangles/strips/quads), `COLOR`, `SWAP_BUFFERS`, projection of vertices to screen, depth test, flat shading.

Not yet: textures (`TEXIMAGE_PARAM`, TEX formats), lighting (diffuse/specular matrices), the full 4×4 multiply command stream, fog, alpha blending, and per-vertex colour interpolation. Expect simple 3D homebrew shapes to appear; textured commercial 3D will look wrong until these land.

---

## Roadmap

1. **HLE SWI services** real implementations (CdcWrite, Halt, etc.) so more homebrew boots without a BIOS.
2. **GX completion:** textures, lighting, 4×4 matrix multiply stream, vertex-colour interpolation.
3. **SPU audio** (ADPCM/PCM mixing) — silent until then.
4. **Save files** (EEPROM/flash emulation) + battery-backed RTC time.
5. **Android frontend** (NDK, touch overlay, D-pad) + on-device benchmark on a real Redmi A3.
6. **Optimisations:** cycle-approximate block cache, dirty-tile caching in GPU2D, NEON blit in the frontend.

---

## Legal / clean-room

Original code written from publicly documented hardware references (GBATEK). No Nintendo code, trademarks, ROMs, or BIOS dumps are included. Nintendo DS is a trademark of Nintendo; this project is not affiliated with Nintendo.

## License

MIT — see `LICENSE`.
