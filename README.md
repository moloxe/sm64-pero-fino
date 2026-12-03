# sm64ex (macOS native ARM64)

> **Note:** This repository is a very dirty fork of an existing project (`sm64ex`), published solely for visibility.

Native Super Mario 64 build for Apple Silicon macOS with all dependencies isolated inside `.local-tools/`.

## Local Requirements
- `baserom.us.z64` in the project root (to extract assets).
- `.local-tools/` with locally compiled GNU Make, `pkgconf`, SDL2, and GLEW.

## Build
```zsh
./build.sh
```
Clean build:
```zsh
./build.sh clean
```

## Run
```zsh
./run.sh
```
By default, it uses `--savepath '!'`, so configuration and save files (`sm64config.txt` and `sm64_save_file.bin`) are stored inside `build/us_pc/` without writing outside the project.

Useful options:
```zsh
./run.sh --skip-intro
./run.sh --fullscreen
```

## Debug
1. Build with debug symbols (`DEBUG=1`):
```zsh
./build.sh clean && ./build.sh debug
```
2. Launch the binary under `lldb`:
```zsh
./run.sh debug
```
Inside `lldb`, use `run` to start, `bt` to print the backtrace if it stops, and `quit` to exit.

---
_The original README was intentionally deprecated in [README.deprecated.md](README.deprecated.md)._
