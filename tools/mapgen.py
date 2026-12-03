#!/usr/bin/env python3
"""
Reusable procedural map generator for sm64ex.

Generates self-contained N64 F3DEX2E vertex/display-list geometry (`model.inc.c`)
and collision geometry + water boxes (`collision.inc.c`) from simple Python
primitives (boxes, grids, ramps, water basins).
"""

from __future__ import annotations

from dataclasses import dataclass
from pathlib import Path
from typing import Iterable, Sequence, Tuple

Vec3 = Tuple[int, int, int]
Color3 = Tuple[int, int, int]
Color4 = Tuple[int, int, int, int]

SURFACE_DEFAULT = "SURFACE_DEFAULT"
SURFACE_BURNING = "SURFACE_BURNING"
SURFACE_DEATH_PLANE = "SURFACE_DEATH_PLANE"
SURFACE_VERY_SLIPPERY = "SURFACE_VERY_SLIPPERY"
SURFACE_SLIPPERY = "SURFACE_SLIPPERY"
SURFACE_NOT_SLIPPERY = "SURFACE_NOT_SLIPPERY"

MAX_VERTICES_PER_LOAD = 24  # Safe <= 32 F3DEX2 vertex cache limit


@dataclass
class RenderTri:
    v0: Vec3
    v1: Vec3
    v2: Vec3
    color: Color4
    uv0: Tuple[int, int] = (0, 0)
    uv1: Tuple[int, int] = (0, 0)
    uv2: Tuple[int, int] = (0, 0)


@dataclass
class ColTri:
    v0: Vec3
    v1: Vec3
    v2: Vec3
    surface_type: str


@dataclass
class WaterBox:
    box_id: int
    x1: int
    z1: int
    x2: int
    z2: int
    y: int


def _sub(a: Vec3, b: Vec3) -> Tuple[float, float, float]:
    return (float(a[0] - b[0]), float(a[1] - b[1]), float(a[2] - b[2]))


def _cross(a: Tuple[float, float, float], b: Tuple[float, float, float]) -> Tuple[float, float, float]:
    return (
        a[1] * b[2] - a[2] * b[1],
        a[2] * b[0] - a[0] * b[2],
        a[0] * b[1] - a[1] * b[0],
    )


def _dot(a: Tuple[float, float, float], b: Tuple[float, float, float]) -> float:
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def _shade_color(base: Color3, normal: Tuple[float, float, float]) -> Color4:
    """Apply simple directional shading so 3D faces read clearly without lighting."""
    nx, ny, nz = normal
    mag = (nx * nx + ny * ny + nz * nz) ** 0.5
    if mag < 1e-6:
        factor = 1.0
    else:
        nx, ny, nz = nx / mag, ny / mag, nz / mag
        # Top faces brightest, sides differentiated by X/Z orientation, bottom darkest
        light = nx * 0.25 + ny * 0.80 + nz * 0.35
        factor = 0.62 + 0.38 * max(-1.0, min(1.0, light))
    return (
        max(0, min(255, int(base[0] * factor))),
        max(0, min(255, int(base[1] * factor))),
        max(0, min(255, int(base[2] * factor))),
        255,
    )


class MapBuilder:
    """Builds synchronized visual and collision meshes for an sm64ex level."""

    def __init__(self, prefix: str = "sandbox_seg7") -> None:
        self.prefix = prefix
        self.opaque_tris: list[RenderTri] = []
        self.water_tris: list[RenderTri] = []
        self.col_tris: list[ColTri] = []
        self.water_boxes: list[WaterBox] = []

    def add_quad(
        self,
        p0: Vec3,
        p1: Vec3,
        p2: Vec3,
        p3: Vec3,
        color: Color3,
        *,
        expected_normal: Tuple[float, float, float] | None = None,
        surface_type: str = SURFACE_DEFAULT,
        visual: bool = True,
        collidable: bool = True,
    ) -> None:
        """
        Add a quad (p0, p1, p2, p3) in CCW order when viewed from the front side.
        If expected_normal is provided and the computed normal opposes it, vertices are flipped.
        """
        n = _cross(_sub(p1, p0), _sub(p2, p1))
        if expected_normal is not None and _dot(n, expected_normal) < 0:
            p1, p3 = p3, p1
            n = _cross(_sub(p1, p0), _sub(p2, p1))

        if visual:
            c4 = _shade_color(color, n)
            self.opaque_tris.append(RenderTri(p0, p1, p2, c4))
            self.opaque_tris.append(RenderTri(p0, p2, p3, c4))
        if collidable:
            self.col_tris.append(ColTri(p0, p1, p2, surface_type))
            self.col_tris.append(ColTri(p0, p2, p3, surface_type))

    def add_floor_rect(
        self,
        x1: int,
        z1: int,
        x2: int,
        z2: int,
        y: int,
        color: Color3,
        *,
        surface_type: str = SURFACE_DEFAULT,
        visual: bool = True,
        collidable: bool = True,
    ) -> None:
        """Add an upward-facing horizontal rectangle [x1..x2] x [z1..z2] at height y."""
        x_lo, x_hi = min(x1, x2), max(x1, x2)
        z_lo, z_hi = min(z1, z2), max(z1, z2)
        p0 = (x_lo, y, z_lo)
        p1 = (x_lo, y, z_hi)
        p2 = (x_hi, y, z_hi)
        p3 = (x_hi, y, z_lo)
        self.add_quad(
            p0,
            p1,
            p2,
            p3,
            color,
            expected_normal=(0.0, 1.0, 0.0),
            surface_type=surface_type,
            visual=visual,
            collidable=collidable,
        )

    def add_checkerboard_floor(
        self,
        x1: int,
        z1: int,
        x2: int,
        z2: int,
        y: int,
        tile_size: int,
        color_a: Color3,
        color_b: Color3,
        *,
        surface_type: str = SURFACE_DEFAULT,
        collidable: bool = True,
    ) -> None:
        """
        Add a tiled visual checkerboard floor backed by a single optimized collision quad.
        """
        x_lo, x_hi = min(x1, x2), max(x1, x2)
        z_lo, z_hi = min(z1, z2), max(z1, z2)

        if collidable:
            self.add_floor_rect(
                x_lo,
                z_lo,
                x_hi,
                z_hi,
                y,
                color_a,
                surface_type=surface_type,
                visual=False,
                collidable=True,
            )

        xs = list(range(x_lo, x_hi, tile_size)) + [x_hi]
        zs = list(range(z_lo, z_hi, tile_size)) + [z_hi]
        for ix in range(len(xs) - 1):
            for iz in range(len(zs) - 1):
                col = color_a if (ix + iz) % 2 == 0 else color_b
                self.add_floor_rect(
                    xs[ix],
                    zs[iz],
                    xs[ix + 1],
                    zs[iz + 1],
                    y,
                    col,
                    visual=True,
                    collidable=False,
                )

    def add_box(
        self,
        x1: int,
        y1: int,
        z1: int,
        x2: int,
        y2: int,
        z2: int,
        color: Color3,
        *,
        top_surface_type: str = SURFACE_DEFAULT,
        side_surface_type: str = SURFACE_DEFAULT,
        include_bottom: bool = False,
        visual: bool = True,
        collidable: bool = True,
    ) -> None:
        """Add an axis-aligned solid box from (x1,y1,z1) to (x2,y2,z2)."""
        xl, xh = min(x1, x2), max(x1, x2)
        yl, yh = min(y1, y2), max(y1, y2)
        zl, zh = min(z1, z2), max(z1, z2)

        # Top (+Y)
        self.add_quad(
            (xl, yh, zl),
            (xl, yh, zh),
            (xh, yh, zh),
            (xh, yh, zl),
            color,
            expected_normal=(0.0, 1.0, 0.0),
            surface_type=top_surface_type,
            visual=visual,
            collidable=collidable,
        )
        # Front (+Z)
        self.add_quad(
            (xl, yh, zh),
            (xl, yl, zh),
            (xh, yl, zh),
            (xh, yh, zh),
            color,
            expected_normal=(0.0, 0.0, 1.0),
            surface_type=side_surface_type,
            visual=visual,
            collidable=collidable,
        )
        # Back (-Z)
        self.add_quad(
            (xh, yh, zl),
            (xh, yl, zl),
            (xl, yl, zl),
            (xl, yh, zl),
            color,
            expected_normal=(0.0, 0.0, -1.0),
            surface_type=side_surface_type,
            visual=visual,
            collidable=collidable,
        )
        # Left (-X)
        self.add_quad(
            (xl, yh, zl),
            (xl, yl, zl),
            (xl, yl, zh),
            (xl, yh, zh),
            color,
            expected_normal=(-1.0, 0.0, 0.0),
            surface_type=side_surface_type,
            visual=visual,
            collidable=collidable,
        )
        # Right (+X)
        self.add_quad(
            (xh, yh, zh),
            (xh, yl, zh),
            (xh, yl, zl),
            (xh, yh, zl),
            color,
            expected_normal=(1.0, 0.0, 0.0),
            surface_type=side_surface_type,
            visual=visual,
            collidable=collidable,
        )
        if include_bottom:
            self.add_quad(
                (xl, yl, zh),
                (xl, yl, zl),
                (xh, yl, zl),
                (xh, yl, zh),
                color,
                expected_normal=(0.0, -1.0, 0.0),
                surface_type=side_surface_type,
                visual=visual,
                collidable=collidable,
            )

    def add_ramp_z(
        self,
        x1: int,
        x2: int,
        z_start: int,
        y_start: int,
        z_end: int,
        y_end: int,
        y_base: int,
        color: Color3,
        *,
        slope_surface_type: str = SURFACE_DEFAULT,
        side_surface_type: str = SURFACE_DEFAULT,
        visual: bool = True,
        collidable: bool = True,
    ) -> None:
        """
        Add a solid ramp along the Z axis from (z_start, y_start) to (z_end, y_end),
        extruded down to y_base.
        """
        xl, xh = min(x1, x2), max(x1, x2)
        if z_start > z_end:
            z_start, z_end = z_end, z_start
            y_start, y_end = y_end, y_start

        # Slope top face (normal always has +Y component)
        self.add_quad(
            (xl, y_start, z_start),
            (xl, y_end, z_end),
            (xh, y_end, z_end),
            (xh, y_start, z_start),
            color,
            expected_normal=(0.0, 1.0, 0.0),
            surface_type=slope_surface_type,
            visual=visual,
            collidable=collidable,
        )

        # Left (-X) triangle or quad
        if y_start > y_base and y_end > y_base:
            self.add_quad(
                (xl, y_start, z_start),
                (xl, y_base, z_start),
                (xl, y_base, z_end),
                (xl, y_end, z_end),
                color,
                expected_normal=(-1.0, 0.0, 0.0),
                surface_type=side_surface_type,
                visual=visual,
                collidable=collidable,
            )
            self.add_quad(
                (xh, y_end, z_end),
                (xh, y_base, z_end),
                (xh, y_base, z_start),
                (xh, y_start, z_start),
                color,
                expected_normal=(1.0, 0.0, 0.0),
                surface_type=side_surface_type,
                visual=visual,
                collidable=collidable,
            )
        else:
            # Handle wedge starting or ending at y_base cleanly as quad with collapsed edge or tri
            self._add_tri_auto((xl, y_start, z_start), (xl, y_base, z_start), (xl, y_end, z_end), (-1.0, 0.0, 0.0), color, side_surface_type, visual, collidable)
            self._add_tri_auto((xl, y_end, z_end), (xl, y_base, z_start), (xl, y_base, z_end), (-1.0, 0.0, 0.0), color, side_surface_type, visual, collidable)
            self._add_tri_auto((xh, y_start, z_start), (xh, y_end, z_end), (xh, y_base, z_start), (1.0, 0.0, 0.0), color, side_surface_type, visual, collidable)
            self._add_tri_auto((xh, y_end, z_end), (xh, y_base, z_end), (xh, y_base, z_start), (1.0, 0.0, 0.0), color, side_surface_type, visual, collidable)

        # Vertical end caps if elevated above y_base
        if y_start > y_base:
            self.add_quad(
                (xh, y_start, z_start),
                (xh, y_base, z_start),
                (xl, y_base, z_start),
                (xl, y_start, z_start),
                color,
                expected_normal=(0.0, 0.0, -1.0),
                surface_type=side_surface_type,
                visual=visual,
                collidable=collidable,
            )
        if y_end > y_base:
            self.add_quad(
                (xl, y_end, z_end),
                (xl, y_base, z_end),
                (xh, y_base, z_end),
                (xh, y_end, z_end),
                color,
                expected_normal=(0.0, 0.0, 1.0),
                surface_type=side_surface_type,
                visual=visual,
                collidable=collidable,
            )

    def _add_tri_auto(
        self,
        a: Vec3,
        b: Vec3,
        c: Vec3,
        expected_normal: Tuple[float, float, float],
        color: Color3,
        surface_type: str,
        visual: bool,
        collidable: bool,
    ) -> None:
        # Skip degenerate zero-area triangles
        if a == b or b == c or a == c:
            return
        n = _cross(_sub(b, a), _sub(c, b))
        if _dot(n, n) < 1e-3:
            return
        if _dot(n, expected_normal) < 0:
            b, c = c, b
            n = _cross(_sub(b, a), _sub(c, b))
        if visual:
            self.opaque_tris.append(RenderTri(a, b, c, _shade_color(color, n)))
        if collidable:
            self.col_tris.append(ColTri(a, b, c, surface_type))

    def add_water_basin(
        self,
        x1: int,
        z1: int,
        x2: int,
        z2: int,
        water_y: int,
        *,
        box_id: int = 0,
        tile_size: int = 1000,
        color: Color4 = (140, 210, 255, 165),
    ) -> None:
        """
        Register an SM64 water box and subdivide a matching translucent water surface
        so UV coordinates never overflow s16 fixed-point limits.
        """
        xl, xh = min(x1, x2), max(x1, x2)
        zl, zh = min(z1, z2), max(z1, z2)
        self.water_boxes.append(WaterBox(box_id, xl, zl, xh, zh, water_y))

        xs = list(range(xl, xh, tile_size)) + [xh]
        zs = list(range(zl, zh, tile_size)) + [zh]
        uv_max = 4096  # 4 repeats of 32x32 texture per 1000-unit tile
        for ix in range(len(xs) - 1):
            for iz in range(len(zs) - 1):
                xa, xb = xs[ix], xs[ix + 1]
                za, zb = zs[iz], zs[iz + 1]
                u_end = int(uv_max * (xb - xa) / tile_size)
                v_end = int(uv_max * (zb - za) / tile_size)
                p0 = (xa, water_y, za)
                p1 = (xa, water_y, zb)
                p2 = (xb, water_y, zb)
                p3 = (xb, water_y, za)
                self.water_tris.append(RenderTri(p0, p1, p2, color, (0, 0), (0, v_end), (u_end, v_end)))
                self.water_tris.append(RenderTri(p0, p2, p3, color, (0, 0), (u_end, v_end), (u_end, 0)))

    def _pack_batches(self, tris: Sequence[RenderTri]) -> list[tuple[list[tuple[Vec3, Tuple[int, int], Color4]], list[Tuple[int, int, int]]]]:
        batches = []
        cur_verts: list[tuple[Vec3, Tuple[int, int], Color4]] = []
        cur_map: dict[tuple[Vec3, Tuple[int, int], Color4], int] = {}
        cur_tris: list[Tuple[int, int, int]] = []

        for t in tris:
            keys = [
                (t.v0, t.uv0, t.color),
                (t.v1, t.uv1, t.color),
                (t.v2, t.uv2, t.color),
            ]
            new_needed = sum(1 for k in keys if k not in cur_map)
            if len(cur_verts) + new_needed > MAX_VERTICES_PER_LOAD and cur_tris:
                batches.append((cur_verts, cur_tris))
                cur_verts = []
                cur_map = {}
                cur_tris = []

            idxs = []
            for k in keys:
                if k not in cur_map:
                    cur_map[k] = len(cur_verts)
                    cur_verts.append(k)
                idxs.append(cur_map[k])
            cur_tris.append((idxs[0], idxs[1], idxs[2]))

        if cur_tris:
            batches.append((cur_verts, cur_tris))
        return batches

    def write_model_c(self, out_path: Path) -> None:
        lines: list[str] = [
            "// Generated by tools/mapgen.py — do not edit manually.",
            "",
        ]

        opaque_batches = self._pack_batches(self.opaque_tris)
        for bi, (verts, _) in enumerate(opaque_batches):
            lines.append(f"static const Vtx {self.prefix}_vtx_opaque_{bi}[] = {{")
            for pos, uv, col in verts:
                lines.append(
                    f"    {{{{{{ {pos[0]:6d}, {pos[1]:6d}, {pos[2]:6d} }}, 0, {{ {uv[0]:5d}, {uv[1]:5d} }}, {{ 0x{col[0]:02x}, 0x{col[1]:02x}, 0x{col[2]:02x}, 0x{col[3]:02x} }}}}}},"
                )
            lines.append("};")
            lines.append("")

        lines.append(f"const Gfx {self.prefix}_dl_opaque[] = {{")
        lines.append("    gsDPPipeSync(),")
        lines.append("    gsSPClearGeometryMode(G_LIGHTING),")
        lines.append("    gsDPSetCombineMode(G_CC_SHADE, G_CC_SHADE),")
        for bi, (verts, tris) in enumerate(opaque_batches):
            lines.append(f"    gsSPVertex({self.prefix}_vtx_opaque_{bi}, {len(verts)}, 0),")
            for ti in range(0, len(tris), 2):
                a = tris[ti]
                if ti + 1 < len(tris):
                    b = tris[ti + 1]
                    lines.append(
                        f"    gsSP2Triangles({a[0]:2d}, {a[1]:2d}, {a[2]:2d}, 0x0, {b[0]:2d}, {b[1]:2d}, {b[2]:2d}, 0x0),"
                    )
                else:
                    lines.append(f"    gsSP1Triangle({a[0]:2d}, {a[1]:2d}, {a[2]:2d}, 0x0),")
        lines.append("    gsSPSetGeometryMode(G_LIGHTING),")
        lines.append("    gsSPEndDisplayList(),")
        lines.append("};")
        lines.append("")

        water_batches = self._pack_batches(self.water_tris)
        for bi, (verts, _) in enumerate(water_batches):
            lines.append(f"static const Vtx {self.prefix}_vtx_transparent_{bi}[] = {{")
            for pos, uv, col in verts:
                lines.append(
                    f"    {{{{{{ {pos[0]:6d}, {pos[1]:6d}, {pos[2]:6d} }}, 0, {{ {uv[0]:5d}, {uv[1]:5d} }}, {{ 0x{col[0]:02x}, 0x{col[1]:02x}, 0x{col[2]:02x}, 0x{col[3]:02x} }}}}}},"
                )
            lines.append("};")
            lines.append("")

        lines.append(f"const Gfx {self.prefix}_dl_transparent[] = {{")
        if water_batches:
            lines.append("    gsDPPipeSync(),")
            lines.append("    gsSPDisplayList(dl_waterbox_rgba16_begin),")
            lines.append(
                "    gsDPLoadTextureBlock(texture_waterbox_water, G_IM_FMT_RGBA, G_IM_SIZ_16b, 32, 32, 0,"
            )
            lines.append(
                "                         G_TX_WRAP | G_TX_NOMIRROR, G_TX_WRAP | G_TX_NOMIRROR, 5, 5, G_TX_NOLOD, G_TX_NOLOD),"
            )
            for bi, (verts, tris) in enumerate(water_batches):
                lines.append(f"    gsSPVertex({self.prefix}_vtx_transparent_{bi}, {len(verts)}, 0),")
                for ti in range(0, len(tris), 2):
                    a = tris[ti]
                    if ti + 1 < len(tris):
                        b = tris[ti + 1]
                        lines.append(
                            f"    gsSP2Triangles({a[0]:2d}, {a[1]:2d}, {a[2]:2d}, 0x0, {b[0]:2d}, {b[1]:2d}, {b[2]:2d}, 0x0),"
                        )
                    else:
                        lines.append(f"    gsSP1Triangle({a[0]:2d}, {a[1]:2d}, {a[2]:2d}, 0x0),")
            lines.append("    gsSPDisplayList(dl_waterbox_end),")
        lines.append("    gsSPEndDisplayList(),")
        lines.append("};")
        lines.append("")

        out_path.write_text("\n".join(lines), encoding="utf-8")

    def write_collision_c(self, out_path: Path) -> None:
        verts: list[Vec3] = []
        vmap: dict[Vec3, int] = {}
        grouped: dict[str, list[Tuple[int, int, int]]] = {}

        for t in self.col_tris:
            idxs = []
            for p in (t.v0, t.v1, t.v2):
                if p not in vmap:
                    vmap[p] = len(verts)
                    verts.append(p)
                idxs.append(vmap[p])
            grouped.setdefault(t.surface_type, []).append((idxs[0], idxs[1], idxs[2]))

        lines: list[str] = [
            "// Generated by tools/mapgen.py — do not edit manually.",
            "",
            f"const Collision {self.prefix}_collision[] = {{",
            "    COL_INIT(),",
            f"    COL_VERTEX_INIT({len(verts)}),",
        ]
        for v in verts:
            lines.append(f"    COL_VERTEX({v[0]}, {v[1]}, {v[2]}),")

        for stype, tris in grouped.items():
            lines.append(f"    COL_TRI_INIT({stype}, {len(tris)}),")
            for a, b, c in tris:
                lines.append(f"    COL_TRI({a}, {b}, {c}),")

        lines.append("    COL_TRI_STOP(),")
        if self.water_boxes:
            lines.append(f"    COL_WATER_BOX_INIT({len(self.water_boxes)}),")
            for wb in self.water_boxes:
                lines.append(f"    COL_WATER_BOX({wb.box_id}, {wb.x1}, {wb.z1}, {wb.x2}, {wb.z2}, {wb.y}),")
        lines.append("    COL_END(),")
        lines.append("};")
        lines.append("")

        out_path.write_text("\n".join(lines), encoding="utf-8")

    def export(self, area_dir: Path) -> dict[str, int]:
        area_dir.mkdir(parents=True, exist_ok=True)
        self.write_model_c(area_dir / "model.inc.c")
        self.write_collision_c(area_dir / "collision.inc.c")
        return {
            "opaque_tris": len(self.opaque_tris),
            "water_tris": len(self.water_tris),
            "collision_tris": len(self.col_tris),
            "water_boxes": len(self.water_boxes),
        }
