# Developer Architecture: Map & Player Separation

This repository is configured so **maps** and **player systems** can evolve independently with minimal coupling to the original `sm64ex` codebase.

## Quick Start

```sh
# Build (incremental) and boot straight into the 100m x 200m sandbox
sh ./dev.sh --sandbox

# Boot straight into any existing or custom level folder
sh ./dev.sh --level bob
sh ./dev.sh --level castle_grounds

# Regenerate sandbox geometry after editing levels/sandbox/map_spec.py
sh ./dev.sh --sandbox --regen-map

# Debug build + lldb launch
sh ./dev.sh --sandbox --debug
```

## Separation of Concerns

### 1. Player (`src/game/mario*.c`, `src/game/camera.c`, `src/pc/controller/`)
- Mario's movement, actions, health/damage, swimming, climbing, cap powers, default keyboard bindings, and free-orbit mouse camera (`camera.c`) are completely decoupled from specific maps.
- No `mario*.c` file references `LEVEL_SANDBOX` or any custom map symbol.
- When booting via `--sandbox` or `--level`, `lvl_init_cli_start_level()` selects **Save Slot D** (`gCurrSaveFileNum = 4`), which already initializes with 120 stars and all 3 caps unlocked (`save_file_init_all_stars()`).

### 2. Maps (`levels/<name>/` + `tools/mapgen.py`)
- Every map lives self-contained inside `levels/<name>/` (`header.h`, `script.c`, `geo.c`, `leveldata.c`, `areas/1/*`).
- The engine supports **2× Extended Bounds** (`LEVEL_BOUNDARY_MAX = 0x4000`, `CELL_SIZE = 0x800`), allowing arenas up to `327m × 327m` (`±16384` units, where `100 units ≈ 1m` relative to Mario's `160`-unit height).
- `tools/mapgen.py` provides a reusable `MapBuilder` API (`add_checkerboard_floor`, `add_box`, `add_ramp_z`, `add_water_basin`) that outputs synchronized F3DEX2E display lists and collision meshes.

### 3. Direct-Boot & Respawn Hook (`src/pc/cliopts.*`, `levels/entry.c`, `src/game/level_update.c`)
- `levels/entry.c` calls `lvl_init_cli_start_level()` once at startup. If `--level <folder>` or `--sandbox` was passed, it resolves the level dynamically from `levels/level_defines.h` and jumps straight to `level_main_scripts_entry`.
- With `--dev-respawn` (enabled automatically by `--sandbox`), running out of lives restores lives instead of triggering Game Over, and in-level death warps reload the level cleanly so health, enemies, and breakable objects reset.

## Adding a New Map in 3 Steps

1. Create `levels/<my_map>/` (copy `levels/sandbox/` as a template, or write a `map_spec.py` using `tools/mapgen.py`).
2. Add one `DEFINE_LEVEL(...)` line in `levels/level_defines.h` and update `sZoomOutAreaMasks` in `src/game/camera.c` if `LEVEL_MAX / 2` grows.
3. Launch directly with `sh ./dev.sh --level <my_map>`.

## Sandbox Layout (`100m × 200m`)

- **Water Basin (1/3 of map, `Z ∈ [-10000, -3360]`):** Walkable beach slope (`Z = -3200 → -5600`), deep pool (`Y = -1200`), diving pier, central island, and underwater coins.
- **Center Pad (`Z ≈ 2000..5000`):** Mario spawn `(0, 100, 3500)` facing `-Z`, Wing/Metal/Vanish Cap `!` boxes, Koopa Shell, breakable/pushable boxes, climbable trees, and a Recovery Heart.
- **West Course:** 6 calibration stairs (`1.4m` to `12m`), progressive long-jump gap pads (`6m`, `9m`, `12m`), lava pool (`SURFACE_BURNING`), and marked death pit (`SURFACE_DEATH_PLANE`).
- **East Course:** Wall-kick chimney (`500u` shaft to `20m` top deck), walkable & slippery ramps, mega butt-slide (`SURFACE_VERY_SLIPPERY`), and a `22m` pole + fall-damage tower.
- **Regular Enemies (no bosses):** Goombas (solo + triplet spawner), Bob-ombs, Circling Amps, Fly Guys, and a Chuckya.
