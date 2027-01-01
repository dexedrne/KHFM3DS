# The New 3DS port

Status, 2026-12-31 (beta 1): the game runs on the console with sound, films, scenes and saves. What is not finished is in the repository's README.

- `main.c`: start-up, memory and disc checks, the top screen, the pacing, the log. It starts the same runner as the PC and ARM11
  builds (`host/null/main.c`).
- `pad.c`: the console's buttons in the PS2 pad's layout.
- `gpu.c`, `gpu.v.pica`: the 3D renderer for the console's graphics chip. It takes the draw list the Vita's GPU renderer takes (`kf3.h`).
- `render.c`: the running game's frames into `gpu.c` (the frame hook of `host/null/pipes.c`). Built with the game's flags and headers.
- `threads.c`: the graphics side of a frame on the third core (`KH1_HOST_GPUQ=1`, `KH1_HOST_GSWORKER=0`).
- `viewer/`: the graphics test (out of date: its build script lacks files `gpu.c` needs today). It draws frames captured by `tools/n3ds/framedump.c` from the SD card and times them.
  `tools/n3ds/frameview.c` draws the same files on a PC, for comparison.
- `testapp/`: a small app that checks memory, speed, cores, SD card, disc image and buttons.
- Build: `tools/n3ds/build.py` (all, about a minute; `--only FILES`, seconds), then `tools/n3ds/package.sh OUTDIR`.

**Pacing.** The game keeps 59.94 vblanks a second. Late, it is slow: nothing is left out yet.

**Memory.** Of 124 MiB: about 78 fixed, 18 linear (textures up to 9, two frames of vertices 5, cut runs, command lists), the rest heap (25 to 29
used). Settled textures move to the chip's own 6 MiB. Shapes that do not change are kept where the chip reads them (`KH1_HOST_NATVB=2`).

**What the real chip does not forgive, and the emulator does:** a shader output written in part, and numbers past its 24-bit floats (1 over a
stray 1.4e-45). It stops for good; `gpu_stopped` finds that out after 3 seconds.

**On the SD card**, in `/3ds/kh1/`: `kh1.iso` (the player's own disc), `log.txt`, `mc0/` (saves). For tests: `pad.txt` (a button
script), `shots.txt` (vblanks to keep the picture of, as `shot_N.ppm`) and `env.txt` (the runner's switches, a line each).

**No game data.** `tools/n3ds/release.sh` ends with `tools/vita/nodata_check.py`: the program holds no bytes of the disc but the C library's own
tables and one small table of code addresses.

## Threads (since test build 7)

| Core | Work |
|---|---|
| 0 | the game |
| 2 | the GS packets and the recorder (`threads.c`), then `render.c`, which turns a frame into orders |
| 1 (shared with the system, 80 % at most) | `draw.c`: carries the orders out through `gpu.c`: textures, the chip's command lists |

The system allows an application one thread on core 1. So the sound (`audio.c`) has no core: every thread with nothing to do mixes a step ahead, and a
thread on core 2 only when what is ahead runs low. A film (`movie.c`) reads and decodes on cores 0 and 2 while the game rests.

**A release** is compiled with the counts of recorded play (`tools/n3ds/profiled.py use tools/n3ds/counts`, after a full `build.py`).

`draw.h` says what may be freed when. `KH1_N3DS_ONETHREAD=1` in `env.txt` carries every order out at once instead.

## Looking at what a console does

- SELECT held and a tap on the lower screen saves `report_NN.*`: the picture, its draws and its textures as the chip reads them. `tools/n3ds/report.py` compares
  them with their sources.
- A chip that stops leaves its last picture's draws in `freeze.bin`. `tools/n3ds/freeze.py` looks for numbers that could stop it.
- `KH1_N3DS_SAMPLE=1`: where the graphics side's time goes, in the log.
- The real chip cuts colours to 8 bits where the emulator rounds: the GS's solid alpha 0x80 came out under 0x7F's limit (`gpu.v.pica`).

These files hold the game's pictures and models. They are for your own tests, never to be shared or committed.
