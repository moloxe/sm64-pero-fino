#!/usr/bin/env python3
"""
Procedural layout for the 100m x 200m developer sandbox level.
Scale: 100 SM64 units = 1 meter (Mario standing height = 160 units).
"""

from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))

from mapgen import (  # noqa: E402
    MapBuilder,
    SURFACE_BURNING,
    SURFACE_DEATH_PLANE,
    SURFACE_DEFAULT,
    SURFACE_NOT_SLIPPERY,
    SURFACE_SLIPPERY,
    SURFACE_VERY_SLIPPERY,
)


def build_sandbox() -> MapBuilder:
    m = MapBuilder(prefix="sandbox_seg7")

    # Colors
    GRASS_A = (96, 176, 88)
    GRASS_B = (82, 158, 76)
    STONE_A = (170, 175, 182)
    STONE_B = (145, 150, 158)
    SAND = (218, 198, 138)
    SAND_DEEP = (130, 148, 162)
    PLAT_BLUE = (84, 138, 212)
    PLAT_ORANGE = (224, 140, 62)
    PLAT_YELLOW = (224, 194, 68)
    WALL_BRICK = (176, 102, 78)
    PERIMETER = (118, 124, 132)
    SLIDE_CYAN = (76, 192, 214)
    LAVA_RED = (232, 74, 24)
    HAZARD_DARK = (58, 36, 42)
    POLE_GOLD = (228, 188, 56)

    # ------------------------------------------------------------------
    # 1. Base Ground (2/3 Land: Z in [-3200, 10000], X in [-5000, 5000])
    #    Leave an opening for the Death Pit at X in [-4500, -3500], Z in [7500, 8500].
    # ------------------------------------------------------------------
    land_rects = [
        (-5000, -3200, 5000, 7500),   # Main northern & central land
        (-5000, 8500, 5000, 10000),   # Southern strip behind pit
        (-5000, 7500, -4500, 8500),   # West of death pit
        (-3500, 7500, 5000, 8500),    # East of death pit
    ]
    for x1, z1, x2, z2 in land_rects:
        m.add_checkerboard_floor(x1, z1, x2, z2, 0, 500, GRASS_A, GRASS_B, surface_type=SURFACE_DEFAULT)

    # Central 5m-grid stone testing pad around spawn (0, 0, 3500)
    m.add_checkerboard_floor(-1500, 2000, 1500, 5000, 2, 500, STONE_A, STONE_B, surface_type=SURFACE_DEFAULT)

    # ------------------------------------------------------------------
    # 2. Water Zone (1/3 of map: Z in [-10000, -3200], X in [-5000, 5000])
    # ------------------------------------------------------------------
    # Walkable beach slope from (Z=-3200, Y=0) down to (Z=-5600, Y=-1200)
    m.add_ramp_z(-5000, 5000, -5600, -1200, -3200, 0, -1200, SAND, slope_surface_type=SURFACE_DEFAULT)
    # Deep basin floor (Z in [-10000, -5600], Y = -1200)
    m.add_checkerboard_floor(-5000, -10000, 5000, -5600, -1200, 1000, SAND_DEEP, (112, 130, 146))
    # Translucent water surface + collision water box at Y = -80 (Z in [-10000, -3360])
    m.add_water_basin(-5000, -10000, 5000, -3360, water_y=-80, box_id=0, tile_size=1000)

    # Diving pier over the pool
    m.add_box(-350, 0, -4500, 350, 180, -2900, PLAT_ORANGE)
    m.add_ramp_z(-350, 350, -2900, 180, -2400, 0, 0, PLAT_ORANGE)

    # Raised island in the middle of the water basin
    m.add_box(-700, -1200, -8200, 700, 120, -6800, SAND)

    # ------------------------------------------------------------------
    # 3. Perimeter Containment Walls (100m x 200m boundary)
    # ------------------------------------------------------------------
    m.add_box(-5200, -1200, -10200, -5000, 1200, 10200, PERIMETER)  # West wall
    m.add_box(5000, -1200, -10200, 5200, 1200, 10200, PERIMETER)    # East wall
    m.add_box(-5000, -1200, -10200, 5000, 1200, -10000, PERIMETER)  # North wall
    m.add_box(-5000, -1200, 10000, 5000, 1200, 10200, PERIMETER)    # South wall

    # ------------------------------------------------------------------
    # 4. West Zone: Jump Calibration Stairs & Long-Jump Gap Course
    # ------------------------------------------------------------------
    stairs = [
        (3400, 4200, 140),
        (2600, 3400, 280),
        (1800, 2600, 440),
        (1000, 1800, 640),
        (200, 1000, 900),
        (-800, 200, 1200),
    ]
    for idx, (z1, z2, top_y) in enumerate(stairs):
        col = PLAT_BLUE if idx % 2 == 0 else PLAT_YELLOW
        m.add_box(-4400, 0, z1, -3400, top_y, z2, col)

    # Long-jump pads (Y = 300) with progressive gaps: 6m, 9m, 12m
    m.add_ramp_z(-2900, -2100, 4000, 300, 4600, 0, 0, PLAT_ORANGE)
    long_jump_pads = [
        (3200, 4000),
        (2000, 2600),  # 600u gap
        (500, 1100),   # 900u gap
        (-1300, -700), # 1200u gap
    ]
    for z1, z2 in long_jump_pads:
        m.add_box(-2900, 0, z1, -2100, 300, z2, PLAT_ORANGE)

    # ------------------------------------------------------------------
    # 5. East Zone: Wall-Kick Chimney, Ramps, Butt-Slide & High Tower
    # ------------------------------------------------------------------
    # Wall-kick chimney (500u shaft between X=2400 and X=2900)
    m.add_box(2100, 0, -900, 2400, 2000, 400, WALL_BRICK)
    m.add_box(2900, 0, -900, 3200, 2000, 400, WALL_BRICK)
    # Top reward deck behind chimney
    m.add_box(2100, 0, -1900, 4400, 2000, -900, PLAT_YELLOW, top_surface_type=SURFACE_NOT_SLIPPERY)

    # Walkable ramp (gentle ~18 deg)
    m.add_ramp_z(2100, 2900, 2600, 600, 4400, 0, 0, PLAT_BLUE, slope_surface_type=SURFACE_DEFAULT)
    m.add_box(2100, 0, 1800, 2900, 600, 2600, PLAT_BLUE)

    # Slippery slope (~35 deg)
    m.add_ramp_z(3400, 4400, 2600, 1000, 4000, 0, 0, PLAT_ORANGE, slope_surface_type=SURFACE_SLIPPERY)
    m.add_box(3400, 0, 1800, 4400, 1000, 2600, PLAT_ORANGE)

    # Mega butt-slide from top deck (Y=2000) down to ground (Y=0)
    m.add_ramp_z(3400, 4400, -900, 2000, 1600, 0, 0, SLIDE_CYAN, slope_surface_type=SURFACE_VERY_SLIPPERY)

    # High fall-damage tower + visual pole mesh (pole behavior placed at (2050, 0, 5600))
    m.add_box(2200, 0, 5200, 3000, 2200, 6000, WALL_BRICK)
    m.add_box(2030, 0, 5580, 2070, 2200, 5620, POLE_GOLD, collidable=False)

    # ------------------------------------------------------------------
    # 6. South-West Hazard & Respawn Testing Zone
    # ------------------------------------------------------------------
    # Shallow lava basin (curbs + SURFACE_BURNING pad)
    m.add_box(-4500, 0, 5500, -2500, 30, 7000, LAVA_RED, top_surface_type=SURFACE_BURNING)
    m.add_box(-4550, 0, 5450, -2450, 70, 5550, STONE_B)
    m.add_box(-4550, 0, 6950, -2450, 70, 7050, STONE_B)
    m.add_box(-4550, 0, 5550, -4450, 70, 6950, STONE_B)
    m.add_box(-2550, 0, 5550, -2450, 70, 6950, STONE_B)

    # Death pit walls + death plane at Y = -900
    m.add_box(-4550, 0, 7450, -3450, 60, 7500, HAZARD_DARK)
    m.add_box(-4550, 0, 8500, -3450, 60, 8550, HAZARD_DARK)
    m.add_box(-4550, 0, 7500, -4500, 60, 8500, HAZARD_DARK)
    m.add_box(-3500, 0, 7500, -3450, 60, 8500, HAZARD_DARK)
    # Pit interior walls down to -900
    m.add_quad((-4500, 0, 7500), (-4500, -900, 7500), (-3500, -900, 7500), (-3500, 0, 7500), HAZARD_DARK, expected_normal=(0, 0, 1))
    m.add_quad((-3500, 0, 8500), (-3500, -900, 8500), (-4500, -900, 8500), (-4500, 0, 8500), HAZARD_DARK, expected_normal=(0, 0, -1))
    m.add_quad((-4500, 0, 8500), (-4500, -900, 8500), (-4500, -900, 7500), (-4500, 0, 7500), HAZARD_DARK, expected_normal=(1, 0, 0))
    m.add_quad((-3500, 0, 7500), (-3500, -900, 7500), (-3500, -900, 8500), (-3500, 0, 8500), HAZARD_DARK, expected_normal=(-1, 0, 0))
    m.add_floor_rect(-4550, 7450, -3450, 8550, -900, (16, 12, 16), surface_type=SURFACE_DEATH_PLANE)

    return m


def main() -> None:
    builder = build_sandbox()
    out_dir = Path(__file__).resolve().parent / "areas" / "1"
    stats = builder.export(out_dir)
    print(f"Generated sandbox level in {out_dir}: {stats}")


if __name__ == "__main__":
    main()
