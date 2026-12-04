#!/usr/bin/env python3
"""
Deterministic 3D Asset Generator for AeroStudio Showcase: 3d_sentinel_outpost
Role 2 (3D Tech Artist): glTF 2.0 Skinned Rigs & Modular Meshes, 4-Channel PBR
Textures, .amat Materials, PulseShield.agraph Shader Graph, and 16-bit PCM WAVs.

Zero external dependencies (pure Python 3 stdlib: struct, json, zlib, math, hashlib).
"""

from __future__ import annotations

import hashlib
import json
import math
import struct
import sys
import zlib
from pathlib import Path
from typing import Dict, List, Optional, Sequence, Tuple

OUTPOST_ROOT = Path(__file__).resolve().parent.parent


# ============================================================================
# Deterministic Asset GUID Helper (RFC-4122 UUID format compatible with AssetGuid)
# ============================================================================
def make_guid(canonical_key: str) -> str:
    digest = bytearray(hashlib.sha256(f"aero.sentinel_outpost.3d:{canonical_key}".encode("utf-8")).digest()[:16])
    digest[6] = (digest[6] & 0x0F) | 0x40  # version 4 nibble
    digest[8] = (digest[8] & 0x3F) | 0x80  # variant 10xx
    hx = digest.hex()
    return f"{hx[0:8]}-{hx[8:12]}-{hx[12:16]}-{hx[16:20]}-{hx[20:32]}"


def write_bytes_deterministic(path: Path, data: bytes) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)


def write_text_deterministic(path: Path, text: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(text.replace("\r\n", "\n").encode("utf-8"))


# ============================================================================
# Math & Linear Algebra Helpers (Right-Handed Y-Up glTF 2.0 Convention)
# ============================================================================
Vec3 = Tuple[float, float, float]
Quat = Tuple[float, float, float, float]  # (x, y, z, w)


def clamp(v: float, lo: float, hi: float) -> float:
    return lo if v < lo else (hi if v > hi else v)


def smoothstep(edge0: float, edge1: float, x: float) -> float:
    if abs(edge1 - edge0) < 1e-8:
        return 1.0 if x >= edge1 else 0.0
    t = clamp((x - edge0) / (edge1 - edge0), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def v3_sub(a: Vec3, b: Vec3) -> Vec3:
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def v3_cross(a: Vec3, b: Vec3) -> Vec3:
    return (
        a[1] * b[2] - a[2] * b[1],
        a[2] * b[0] - a[0] * b[2],
        a[0] * b[1] - a[1] * b[0],
    )


def v3_dot(a: Vec3, b: Vec3) -> float:
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def v3_norm(v: Vec3) -> Vec3:
    ln = math.sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2])
    if ln < 1e-8:
        return (0.0, 1.0, 0.0)
    return (v[0] / ln, v[1] / ln, v[2] / ln)


def quat_from_euler_deg(rx_deg: float, ry_deg: float, rz_deg: float) -> Quat:
    hx = math.radians(rx_deg) * 0.5
    hy = math.radians(ry_deg) * 0.5
    hz = math.radians(rz_deg) * 0.5
    cx, sx = math.cos(hx), math.sin(hx)
    cy, sy = math.cos(hy), math.sin(hy)
    cz, sz = math.cos(hz), math.sin(hz)
    # Intrinsic Y * X * Z composition
    qw = cy * cx * cz + sy * sx * sz
    qx = cy * sx * cz + sy * cx * sz
    qy = sy * cx * cz - cy * sx * sz
    qz = cy * cx * sz - sy * sx * cz
    ln = math.sqrt(qx * qx + qy * qy + qz * qz + qw * qw)
    if ln < 1e-8:
        return (0.0, 0.0, 0.0, 1.0)
    return (qx / ln, qy / ln, qz / ln, qw / ln)


def quat_rotate_v3(q: Quat, v: Vec3) -> Vec3:
    qx, qy, qz, qw = q
    vx, vy, vz = v
    tx = 2.0 * (qy * vz - qz * vy)
    ty = 2.0 * (qz * vx - qx * vz)
    tz = 2.0 * (qx * vy - qy * vx)
    return (
        vx + qw * tx + (qy * tz - qz * ty),
        vy + qw * ty + (qz * tx - qx * tz),
        vz + qw * tz + (qx * ty - qy * tx),
    )


def mat4_trs_row_major(t: Vec3, q: Quat, s: Vec3 = (1.0, 1.0, 1.0)) -> List[float]:
    qx, qy, qz, qw = q
    sx, sy, sz = s
    xx, yy, zz = qx * qx, qy * qy, qz * qz
    xy, xz, yz = qx * qy, qx * qz, qy * qz
    wx, wy, wz = qw * qx, qw * qy, qw * qz
    return [
        (1.0 - 2.0 * (yy + zz)) * sx, (2.0 * (xy - wz)) * sy,       (2.0 * (xz + wy)) * sz,       t[0],
        (2.0 * (xy + wz)) * sx,       (1.0 - 2.0 * (xx + zz)) * sy, (2.0 * (yz - wx)) * sz,       t[1],
        (2.0 * (xz - wy)) * sx,       (2.0 * (yz + wx)) * sy,       (1.0 - 2.0 * (xx + yy)) * sz, t[2],
        0.0,                          0.0,                          0.0,                          1.0,
    ]


def mat4_mul_row_major(a: Sequence[float], b: Sequence[float]) -> List[float]:
    out = [0.0] * 16
    for r in range(4):
        for c in range(4):
            out[r * 4 + c] = (
                a[r * 4 + 0] * b[0 * 4 + c]
                + a[r * 4 + 1] * b[1 * 4 + c]
                + a[r * 4 + 2] * b[2 * 4 + c]
                + a[r * 4 + 3] * b[3 * 4 + c]
            )
    return out


def mat4_invert_rigid_or_affine(m: Sequence[float]) -> List[float]:
    # Upper-left 3x3 inverse + translation inverse for row-major affine matrix
    a00, a01, a02, tx = m[0], m[1], m[2], m[3]
    a10, a11, a12, ty = m[4], m[5], m[6], m[7]
    a20, a21, a22, tz = m[8], m[9], m[10], m[11]

    c00 = a11 * a22 - a12 * a21
    c01 = -(a10 * a22 - a12 * a20)
    c02 = a10 * a21 - a11 * a20
    c10 = -(a01 * a22 - a02 * a21)
    c11 = a00 * a22 - a02 * a20
    c12 = -(a00 * a21 - a01 * a20)
    c20 = a01 * a12 - a02 * a11
    c21 = -(a00 * a12 - a02 * a10)
    c22 = a00 * a11 - a01 * a10

    det = a00 * c00 + a01 * c01 + a02 * c02
    if abs(det) < 1e-10:
        return [1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0]
    inv_det = 1.0 / det
    r00, r01, r02 = c00 * inv_det, c10 * inv_det, c20 * inv_det
    r10, r11, r12 = c01 * inv_det, c11 * inv_det, c21 * inv_det
    r20, r21, r22 = c02 * inv_det, c12 * inv_det, c22 * inv_det
    itx = -(r00 * tx + r01 * ty + r02 * tz)
    ity = -(r10 * tx + r11 * ty + r12 * tz)
    itz = -(r20 * tx + r21 * ty + r22 * tz)
    return [
        r00, r01, r02, itx,
        r10, r11, r12, ity,
        r20, r21, r22, itz,
        0.0, 0.0, 0.0, 1.0,
    ]


def row_major_to_gltf_col_major(m: Sequence[float]) -> List[float]:
    return [m[row * 4 + col] for col in range(4) for row in range(4)]


# ============================================================================
# Procedural Mesh & glTF 2.0 (.glb) Builder
# ============================================================================
UV_Q_ARMOR = (0.04, 0.04, 0.46, 0.46)
UV_Q_CARBON = (0.54, 0.04, 0.96, 0.46)
UV_Q_TRIM = (0.04, 0.54, 0.46, 0.96)
UV_Q_GLOW = (0.56, 0.56, 0.94, 0.94)
UV_FULL = (0.0, 0.0, 1.0, 1.0)


class MeshBuilder:
    def __init__(self, name: str, skinned: bool = False) -> None:
        self.name = name
        self.skinned = skinned
        self.positions: List[Vec3] = []
        self.normals: List[Vec3] = []
        self.uvs: List[Tuple[float, float]] = []
        self.joints: List[Tuple[int, int, int, int]] = []
        self.weights: List[Tuple[float, float, float, float]] = []
        self.indices: List[int] = []

    def _push_vert(
        self,
        pos: Vec3,
        nrm: Vec3,
        uv: Tuple[float, float],
        j4: Tuple[int, int, int, int],
        w4: Tuple[float, float, float, float],
    ) -> int:
        idx = len(self.positions)
        self.positions.append(pos)
        self.normals.append(v3_norm(nrm))
        self.uvs.append(uv)
        if self.skinned:
            ws = w4[0] + w4[1] + w4[2] + w4[3]
            if ws > 1e-6:
                w4 = (w4[0] / ws, w4[1] / ws, w4[2] / ws, w4[3] / ws)
            else:
                w4 = (1.0, 0.0, 0.0, 0.0)
            self.joints.append(j4)
            self.weights.append(w4)
        return idx

    def add_tri(
        self,
        p0: Vec3,
        p1: Vec3,
        p2: Vec3,
        uv0: Tuple[float, float],
        uv1: Tuple[float, float],
        uv2: Tuple[float, float],
        j0: Tuple[int, int, int, int] = (0, 0, 0, 0),
        w0: Tuple[float, float, float, float] = (1.0, 0.0, 0.0, 0.0),
        j1: Optional[Tuple[int, int, int, int]] = None,
        w1: Optional[Tuple[float, float, float, float]] = None,
        j2: Optional[Tuple[int, int, int, int]] = None,
        w2: Optional[Tuple[float, float, float, float]] = None,
        outward_hint: Optional[Vec3] = None,
    ) -> None:
        if j1 is None:
            j1 = j0
        if w1 is None:
            w1 = w0
        if j2 is None:
            j2 = j0
        if w2 is None:
            w2 = w0
        n = v3_cross(v3_sub(p1, p0), v3_sub(p2, p0))
        if outward_hint is not None and v3_dot(n, outward_hint) < 0.0:
            p1, p2 = p2, p1
            uv1, uv2 = uv2, uv1
            j1, j2 = j2, j1
            w1, w2 = w2, w1
            n = v3_cross(v3_sub(p1, p0), v3_sub(p2, p0))
        nn = v3_norm(n)
        i0 = self._push_vert(p0, nn, uv0, j0, w0)
        i1 = self._push_vert(p1, nn, uv1, j1, w1)
        i2 = self._push_vert(p2, nn, uv2, j2, w2)
        self.indices.extend([i0, i1, i2])

    def add_quad(
        self,
        p0: Vec3,
        p1: Vec3,
        p2: Vec3,
        p3: Vec3,
        uv_rect: Tuple[float, float, float, float],
        outward_hint: Vec3,
        j_bottom: int = 0,
        j_top: Optional[int] = None,
        w_top_blend: float = 1.0,
    ) -> None:
        u0, v0, u1, v1 = uv_rect
        jb = (j_bottom, 0, 0, 0)
        wb = (1.0, 0.0, 0.0, 0.0)
        if j_top is not None and j_top != j_bottom:
            jt = (j_bottom, j_top, 0, 0)
            wt = (1.0 - w_top_blend, w_top_blend, 0.0, 0.0)
        else:
            jt = jb
            wt = wb

        n = v3_cross(v3_sub(p1, p0), v3_sub(p2, p0))
        if v3_dot(n, outward_hint) < 0.0:
            # Flip winding to guarantee outward CCW face
            p0, p1, p2, p3 = p1, p0, p3, p2
            n = v3_cross(v3_sub(p1, p0), v3_sub(p2, p0))
        nn = v3_norm(n)
        i0 = self._push_vert(p0, nn, (u0, v1), jb, wb)
        i1 = self._push_vert(p1, nn, (u1, v1), jb, wb)
        i2 = self._push_vert(p2, nn, (u1, v0), jt, wt)
        i3 = self._push_vert(p3, nn, (u0, v0), jt, wt)
        self.indices.extend([i0, i1, i2, i0, i2, i3])

    def add_tapered_box(
        self,
        center: Vec3,
        size: Vec3,
        uv_rect: Tuple[float, float, float, float] = UV_FULL,
        joint: int = 0,
        joint_top: Optional[int] = None,
        top_scale_xz: Tuple[float, float] = (1.0, 1.0),
        rot_deg: Vec3 = (0.0, 0.0, 0.0),
        top_offset_xz: Tuple[float, float] = (0.0, 0.0),
    ) -> None:
        hx, hy, hz = size[0] * 0.5, size[1] * 0.5, size[2] * 0.5
        tx = hx * top_scale_xz[0]
        tz = hz * top_scale_xz[1]
        ox, oz = top_offset_xz
        q = quat_from_euler_deg(*rot_deg)

        def xf(lx: float, ly: float, lz: float) -> Vec3:
            rx, ry, rz = quat_rotate_v3(q, (lx, ly, lz))
            return (center[0] + rx, center[1] + ry, center[2] + rz)

        def xn(nx: float, ny: float, nz: float) -> Vec3:
            return quat_rotate_v3(q, (nx, ny, nz))

        # Bottom 4 (-hy) & Top 4 (+hy)
        b0 = xf(-hx, -hy,  hz)
        b1 = xf( hx, -hy,  hz)
        b2 = xf( hx, -hy, -hz)
        b3 = xf(-hx, -hy, -hz)

        t0 = xf(-tx + ox,  hy,  tz + oz)
        t1 = xf( tx + ox,  hy,  tz + oz)
        t2 = xf( tx + ox,  hy, -tz + oz)
        t3 = xf(-tx + ox,  hy, -tz + oz)

        jt = joint_top if joint_top is not None else joint
        # Sides (p0,p1 bottom; p2,p3 top)
        self.add_quad(b0, b1, t1, t0, uv_rect, xn(0, 0, 1), j_bottom=joint, j_top=jt)
        self.add_quad(b1, b2, t2, t1, uv_rect, xn(1, 0, 0), j_bottom=joint, j_top=jt)
        self.add_quad(b2, b3, t3, t2, uv_rect, xn(0, 0, -1), j_bottom=joint, j_top=jt)
        self.add_quad(b3, b0, t0, t3, uv_rect, xn(-1, 0, 0), j_bottom=joint, j_top=jt)
        # Caps
        self.add_quad(t0, t1, t2, t3, uv_rect, xn(0, 1, 0), j_bottom=jt, j_top=jt)
        self.add_quad(b3, b2, b1, b0, uv_rect, xn(0, -1, 0), j_bottom=joint, j_top=joint)

    def add_prism_frustum(
        self,
        center: Vec3,
        r_bottom: float,
        r_top: float,
        height: float,
        sides: int,
        uv_rect: Tuple[float, float, float, float] = UV_FULL,
        joint: int = 0,
        joint_top: Optional[int] = None,
        rot_deg: Vec3 = (0.0, 0.0, 0.0),
        caps: bool = True,
    ) -> None:
        hy = height * 0.5
        q = quat_from_euler_deg(*rot_deg)
        u0, v0, u1, v1 = uv_rect
        jt = joint_top if joint_top is not None else joint

        def xf(lx: float, ly: float, lz: float) -> Vec3:
            rx, ry, rz = quat_rotate_v3(q, (lx, ly, lz))
            return (center[0] + rx, center[1] + ry, center[2] + rz)

        def xn(nx: float, ny: float, nz: float) -> Vec3:
            return quat_rotate_v3(q, (nx, ny, nz))

        bot_ring: List[Vec3] = []
        top_ring: List[Vec3] = []
        for s in range(sides):
            ang = (2.0 * math.pi * s) / sides
            ca, sa = math.cos(ang), math.sin(ang)
            bot_ring.append(xf(ca * r_bottom, -hy, sa * r_bottom))
            top_ring.append(xf(ca * r_top, hy, sa * r_top))

        for s in range(sides):
            sn = (s + 1) % sides
            am = (2.0 * math.pi * (s + 0.5)) / sides
            su0 = u0 + (u1 - u0) * (s / sides)
            su1 = u0 + (u1 - u0) * ((s + 1) / sides)
            # Note: around +Y, (cos, sin) goes +X -> +Z (CW from above), so swap sn/s for outward normal
            self.add_quad(
                bot_ring[sn], bot_ring[s], top_ring[s], top_ring[sn],
                (su0, v0, su1, v1),
                xn(math.cos(am), 0.2 * (r_bottom - r_top), math.sin(am)),
                j_bottom=joint, j_top=jt,
            )

        if caps:
            um = 0.5 * (u0 + u1)
            vm = 0.5 * (v0 + v1)
            if r_top > 1e-4:
                tc = xf(0.0, hy, 0.0)
                for s in range(sides):
                    sn = (s + 1) % sides
                    self.add_tri(
                        tc, top_ring[sn], top_ring[s],
                        (um, vm), (u1, v0), (u0, v0),
                        j0=(jt, 0, 0, 0),
                        outward_hint=xn(0.0, 1.0, 0.0),
                    )
            if r_bottom > 1e-4:
                bc = xf(0.0, -hy, 0.0)
                for s in range(sides):
                    sn = (s + 1) % sides
                    self.add_tri(
                        bc, bot_ring[s], bot_ring[sn],
                        (um, vm), (u0, v1), (u1, v1),
                        j0=(joint, 0, 0, 0),
                        outward_hint=xn(0.0, -1.0, 0.0),
                    )

    def add_octa_crystal(
        self,
        center: Vec3,
        radius_xz: float,
        half_height: float,
        uv_rect: Tuple[float, float, float, float] = UV_FULL,
        sides: int = 8,
    ) -> None:
        u0, v0, u1, v1 = uv_rect
        um, vm = 0.5 * (u0 + u1), 0.5 * (v0 + v1)
        top_pt = (center[0], center[1] + half_height, center[2])
        bot_pt = (center[0], center[1] - half_height, center[2])
        waist_hi: List[Vec3] = []
        waist_lo: List[Vec3] = []
        band_h = half_height * 0.22
        for s in range(sides):
            ang = (2.0 * math.pi * s) / sides
            ca, sa = math.cos(ang), math.sin(ang)
            waist_hi.append((center[0] + ca * radius_xz, center[1] + band_h, center[2] + sa * radius_xz))
            waist_lo.append((center[0] + ca * radius_xz, center[1] - band_h, center[2] + sa * radius_xz))

        for s in range(sides):
            sn = (s + 1) % sides
            am = (2.0 * math.pi * (s + 0.5)) / sides
            su0 = u0 + (u1 - u0) * (s / sides)
            su1 = u0 + (u1 - u0) * ((s + 1) / sides)
            self.add_quad(
                waist_lo[sn], waist_lo[s], waist_hi[s], waist_hi[sn],
                (su0, v0 + 0.35 * (v1 - v0), su1, v0 + 0.65 * (v1 - v0)),
                (math.cos(am), 0.0, math.sin(am)),
            )
            self.add_tri(
                top_pt, waist_hi[sn], waist_hi[s],
                (um, v0), (su1, vm), (su0, vm),
                outward_hint=(math.cos(am), 0.6, math.sin(am)),
            )
            self.add_tri(
                bot_pt, waist_lo[s], waist_lo[sn],
                (um, v1), (su0, vm), (su1, vm),
                outward_hint=(math.cos(am), -0.6, math.sin(am)),
            )

    def add_torus_ring(
        self,
        center: Vec3,
        major_r: float,
        minor_r: float,
        seg_major: int,
        seg_minor: int,
        uv_rect: Tuple[float, float, float, float] = UV_FULL,
        rot_deg: Vec3 = (0.0, 0.0, 0.0),
    ) -> None:
        q = quat_from_euler_deg(*rot_deg)
        u0, v0, u1, v1 = uv_rect

        def pt_and_out(i: int, j: int) -> Tuple[Vec3, Vec3]:
            th = (2.0 * math.pi * i) / seg_major
            ph = (2.0 * math.pi * j) / seg_minor
            ct, st = math.cos(th), math.sin(th)
            cp, sp = math.cos(ph), math.sin(ph)
            rr = major_r + minor_r * cp
            lp = (rr * ct, minor_r * sp, rr * st)
            ln = (cp * ct, sp, cp * st)
            rp = quat_rotate_v3(q, lp)
            rn = quat_rotate_v3(q, ln)
            return ((center[0] + rp[0], center[1] + rp[1], center[2] + rp[2]), rn)

        for i in range(seg_major):
            inext = (i + 1) % seg_major
            su0 = u0 + (u1 - u0) * (i / seg_major)
            su1 = u0 + (u1 - u0) * ((i + 1) / seg_major)
            for j in range(seg_minor):
                jnext = (j + 1) % seg_minor
                sv0 = v0 + (v1 - v0) * (j / seg_minor)
                sv1 = v0 + (v1 - v0) * ((j + 1) / seg_minor)
                p00, n00 = pt_and_out(i, j)
                p10, _ = pt_and_out(inext, j)
                p11, _ = pt_and_out(inext, jnext)
                p01, _ = pt_and_out(i, jnext)
                self.add_quad(p00, p10, p11, p01, (su0, sv0, su1, sv1), n00)


class BinaryGlbAssembler:
    def __init__(self) -> None:
        self.bin_data = bytearray()
        self.buffer_views: List[Dict] = []
        self.accessors: List[Dict] = []

    def _align4(self) -> None:
        rem = len(self.bin_data) % 4
        if rem:
            self.bin_data.extend(b"\x00" * (4 - rem))

    def add_accessor(
        self,
        raw_bytes: bytes,
        component_type: int,
        count: int,
        acc_type: str,
        target: Optional[int] = None,
        min_vals: Optional[List[float]] = None,
        max_vals: Optional[List[float]] = None,
    ) -> int:
        self._align4()
        byte_offset = len(self.bin_data)
        self.bin_data.extend(raw_bytes)
        self._align4()

        bv: Dict = {
            "buffer": 0,
            "byteOffset": byte_offset,
            "byteLength": len(raw_bytes),
        }
        if target is not None:
            bv["target"] = target
        bv_idx = len(self.buffer_views)
        self.buffer_views.append(bv)

        acc: Dict = {
            "bufferView": bv_idx,
            "byteOffset": 0,
            "componentType": component_type,
            "count": count,
            "type": acc_type,
        }
        if min_vals is not None:
            acc["min"] = min_vals
        if max_vals is not None:
            acc["max"] = max_vals
        acc_idx = len(self.accessors)
        self.accessors.append(acc)
        return acc_idx

    def pack_glb(self, root_json: Dict) -> bytes:
        self._align4()
        root_json["buffers"] = [{"byteLength": len(self.bin_data)}]
        root_json["bufferViews"] = self.buffer_views
        root_json["accessors"] = self.accessors

        json_raw = json.dumps(root_json, separators=(",", ":")).encode("utf-8")
        json_pad = (4 - (len(json_raw) % 4)) % 4
        json_chunk = json_raw + (b" " * json_pad)

        bin_pad = (4 - (len(self.bin_data) % 4)) % 4
        bin_chunk = bytes(self.bin_data) + (b"\x00" * bin_pad)

        total_length = 12 + 8 + len(json_chunk) + 8 + len(bin_chunk)
        out = bytearray()
        out.extend(struct.pack("<III", 0x46546C67, 2, total_length))
        out.extend(struct.pack("<II", len(json_chunk), 0x4E4F534A))
        out.extend(json_chunk)
        out.extend(struct.pack("<II", len(bin_chunk), 0x004E4942))
        out.extend(bin_chunk)
        return bytes(out)


def assemble_mesh_glb(
    meshes: Sequence[MeshBuilder],
    nodes: List[Dict],
    scene_root_nodes: List[int],
    material_spec: Dict,
    image_uris: Sequence[str],
    skin_joint_indices: Optional[List[int]] = None,
    skeleton_root: Optional[int] = None,
    animations_spec: Optional[List[Dict]] = None,
) -> bytes:
    asm = BinaryGlbAssembler()

    gltf_meshes: List[Dict] = []
    for mb in meshes:
        v_count = len(mb.positions)
        assert v_count > 0 and len(mb.indices) >= 3, f"Mesh {mb.name} is empty"
        min_p = [min(p[k] for p in mb.positions) for k in range(3)]
        max_p = [max(p[k] for p in mb.positions) for k in range(3)]

        pos_bytes = b"".join(struct.pack("<fff", *p) for p in mb.positions)
        nrm_bytes = b"".join(struct.pack("<fff", *n) for n in mb.normals)
        uv_bytes = b"".join(struct.pack("<ff", *uv) for uv in mb.uvs)

        pos_acc = asm.add_accessor(pos_bytes, 5126, v_count, "VEC3", target=34962, min_vals=min_p, max_vals=max_p)
        nrm_acc = asm.add_accessor(nrm_bytes, 5126, v_count, "VEC3", target=34962)
        uv_acc = asm.add_accessor(uv_bytes, 5126, v_count, "VEC2", target=34962)

        attrs: Dict[str, int] = {
            "POSITION": pos_acc,
            "NORMAL": nrm_acc,
            "TEXCOORD_0": uv_acc,
        }
        if mb.skinned:
            jnt_bytes = b"".join(struct.pack("<HHHH", *j) for j in mb.joints)
            wgt_bytes = b"".join(struct.pack("<ffff", *w) for w in mb.weights)
            attrs["JOINTS_0"] = asm.add_accessor(jnt_bytes, 5123, v_count, "VEC4", target=34962)
            attrs["WEIGHTS_0"] = asm.add_accessor(wgt_bytes, 5126, v_count, "VEC4", target=34962)

        if v_count <= 65535:
            idx_bytes = b"".join(struct.pack("<H", i) for i in mb.indices)
            idx_acc = asm.add_accessor(idx_bytes, 5123, len(mb.indices), "SCALAR", target=34963)
        else:
            idx_bytes = b"".join(struct.pack("<I", i) for i in mb.indices)
            idx_acc = asm.add_accessor(idx_bytes, 5125, len(mb.indices), "SCALAR", target=34963)

        gltf_meshes.append(
            {
                "name": mb.name,
                "primitives": [
                    {
                        "attributes": attrs,
                        "indices": idx_acc,
                        "material": 0,
                        "mode": 4,
                    }
                ],
            }
        )

    root: Dict = {
        "asset": {"version": "2.0", "generator": "AeroStudio-SentinelOutpost-TechArt3D"},
        "scene": 0,
        "scenes": [{"name": "Scene", "nodes": scene_root_nodes}],
        "nodes": nodes,
        "meshes": gltf_meshes,
        "materials": [material_spec],
    }

    if image_uris:
        root["samplers"] = [{"magFilter": 9729, "minFilter": 9729, "wrapS": 10497, "wrapT": 10497}]
        root["images"] = [{"name": Path(u).stem, "uri": u} for u in image_uris]
        root["textures"] = [{"sampler": 0, "source": idx} for idx in range(len(image_uris))]

    if skin_joint_indices is not None:
        # Compute parent lookup from nodes children arrays
        parents: Dict[int, int] = {}
        for ni, nd in enumerate(nodes):
            for ch in nd.get("children", []):
                parents[ch] = ni

        def world_mat_of(ni: int) -> List[float]:
            nd = nodes[ni]
            tr = tuple(nd.get("translation", [0.0, 0.0, 0.0]))
            rt = tuple(nd.get("rotation", [0.0, 0.0, 0.0, 1.0]))
            sc = tuple(nd.get("scale", [1.0, 1.0, 1.0]))
            mat = mat4_trs_row_major(tr, rt, sc)  # type: ignore[arg-type]
            p = parents.get(ni, -1)
            while p >= 0:
                pnd = nodes[p]
                ptr = tuple(pnd.get("translation", [0.0, 0.0, 0.0]))
                prt = tuple(pnd.get("rotation", [0.0, 0.0, 0.0, 1.0]))
                psc = tuple(pnd.get("scale", [1.0, 1.0, 1.0]))
                mat = mat4_mul_row_major(mat4_trs_row_major(ptr, prt, psc), mat)  # type: ignore[arg-type]
                p = parents.get(p, -1)
            return mat

        ibm_raw = bytearray()
        for j_node in skin_joint_indices:
            wm = world_mat_of(j_node)
            ibm_rm = mat4_invert_rigid_or_affine(wm)
            # Sanity-check W * IBM == Identity
            prod = mat4_mul_row_major(wm, ibm_rm)
            for r in range(4):
                for c in range(4):
                    expected = 1.0 if r == c else 0.0
                    assert abs(prod[r * 4 + c] - expected) < 1e-5, f"IBM mismatch on node {j_node}"
            col_major = row_major_to_gltf_col_major(ibm_rm)
            ibm_raw.extend(struct.pack("<16f", *col_major))

        ibm_acc = asm.add_accessor(bytes(ibm_raw), 5126, len(skin_joint_indices), "MAT4")
        skin_obj: Dict = {
            "name": f"{meshes[0].name}Armature",
            "joints": skin_joint_indices,
            "inverseBindMatrices": ibm_acc,
        }
        if skeleton_root is not None:
            skin_obj["skeleton"] = skeleton_root
        root["skins"] = [skin_obj]

    if animations_spec:
        gltf_anims: List[Dict] = []
        for anim in animations_spec:
            times: List[float] = anim["times"]
            t_bytes = b"".join(struct.pack("<f", t) for t in times)
            time_acc = asm.add_accessor(
                t_bytes, 5126, len(times), "SCALAR", min_vals=[min(times)], max_vals=[max(times)]
            )
            samplers: List[Dict] = []
            channels: List[Dict] = []
            for track in anim["tracks"]:
                node_idx: int = track["node"]
                path_kind: str = track["path"]
                values = track["values"]
                assert len(values) == len(times), f"Keyframe count mismatch in {anim['name']}"
                if path_kind == "rotation":
                    v_bytes = b"".join(struct.pack("<ffff", *q) for q in values)
                    out_acc = asm.add_accessor(v_bytes, 5126, len(values), "VEC4")
                else:
                    v_bytes = b"".join(struct.pack("<fff", *v) for v in values)
                    out_acc = asm.add_accessor(v_bytes, 5126, len(values), "VEC3")
                s_idx = len(samplers)
                samplers.append({"input": time_acc, "interpolation": "LINEAR", "output": out_acc})
                channels.append({"sampler": s_idx, "target": {"node": node_idx, "path": path_kind}})
            gltf_anims.append({"name": anim["name"], "samplers": samplers, "channels": channels})
        root["animations"] = gltf_anims

    return asm.pack_glb(root)


def write_glb_with_import(rel_mesh_path: str, glb_bytes: bytes, scale: float = 1.0) -> None:
    abs_glb = OUTPOST_ROOT / rel_mesh_path
    write_bytes_deterministic(abs_glb, glb_bytes)
    guid = make_guid(rel_mesh_path)
    sidecar = (
        "@aero-import version=1\n"
        f"guid={guid}\n"
        "importer=gltf2_mesh\n"
        f"scale={scale:.1f}\n"
    )
    write_text_deterministic(Path(str(abs_glb) + ".import"), sidecar)


# ============================================================================
# 1. Skinned Hero: meshes/VanguardHero.glb (11 Skeleton Nodes, 5 Animations)
# ============================================================================
def build_vanguard_hero_glb() -> bytes:
    # Joint indices in skins[0].joints (0..10):
    # 0: Root      [0.00, 0.00, 0.00]
    # 1: Pelvis    [0.00, 0.92, 0.00]
    # 2: Spine     [0.00, 1.14, 0.00] (local +0.22 Y)
    # 3: Chest     [0.00, 1.40, 0.00] (local +0.26 Y)
    # 4: Head      [0.00, 1.70, 0.00] (local +0.30 Y)
    # 5: Arm_L     [-0.28, 1.56, 0.00] (local [-0.28, +0.16, 0.0])
    # 6: Hand_L    [-0.38, 1.06, 0.04] (local [-0.10, -0.50, +0.04])
    # 7: Arm_R     [+0.28, 1.56, 0.00] (local [+0.28, +0.16, 0.0])
    # 8: Hand_R    [+0.38, 1.06, 0.06] (local [+0.10, -0.50, +0.06]) -> weapon socket!
    # 9: Leg_L     [-0.14, 0.86, 0.00] (local [-0.14, -0.06, 0.0])
    # 10: Leg_R    [+0.14, 0.86, 0.00] (local [+0.14, -0.06, 0.0])
    # 11: VanguardArmorMesh (mesh=0, skin=0)
    J_ROOT, J_PELVIS, J_SPINE, J_CHEST, J_HEAD = 0, 1, 2, 3, 4
    J_ARM_L, J_HAND_L, J_ARM_R, J_HAND_R = 5, 6, 7, 8
    J_LEG_L, J_LEG_R = 9, 10

    nodes: List[Dict] = [
        {"name": "Root", "translation": [0.0, 0.0, 0.0], "rotation": [0.0, 0.0, 0.0, 1.0], "scale": [1.0, 1.0, 1.0], "children": [1]},
        {"name": "Pelvis", "translation": [0.0, 0.92, 0.0], "rotation": [0.0, 0.0, 0.0, 1.0], "scale": [1.0, 1.0, 1.0], "children": [2, 9, 10]},
        {"name": "Spine", "translation": [0.0, 0.22, 0.0], "rotation": [0.0, 0.0, 0.0, 1.0], "scale": [1.0, 1.0, 1.0], "children": [3]},
        {"name": "Chest", "translation": [0.0, 0.26, 0.0], "rotation": [0.0, 0.0, 0.0, 1.0], "scale": [1.0, 1.0, 1.0], "children": [4, 5, 7]},
        {"name": "Head", "translation": [0.0, 0.30, 0.0], "rotation": [0.0, 0.0, 0.0, 1.0], "scale": [1.0, 1.0, 1.0]},
        {"name": "Arm_L", "translation": [-0.28, 0.16, 0.0], "rotation": [0.0, 0.0, 0.0, 1.0], "scale": [1.0, 1.0, 1.0], "children": [6]},
        {"name": "Hand_L", "translation": [-0.10, -0.50, 0.04], "rotation": [0.0, 0.0, 0.0, 1.0], "scale": [1.0, 1.0, 1.0]},
        {"name": "Arm_R", "translation": [0.28, 0.16, 0.0], "rotation": [0.0, 0.0, 0.0, 1.0], "scale": [1.0, 1.0, 1.0], "children": [8]},
        {"name": "Hand_R", "translation": [0.10, -0.50, 0.06], "rotation": [0.0, 0.0, 0.0, 1.0], "scale": [1.0, 1.0, 1.0]},
        {"name": "Leg_L", "translation": [-0.14, -0.06, 0.0], "rotation": [0.0, 0.0, 0.0, 1.0], "scale": [1.0, 1.0, 1.0]},
        {"name": "Leg_R", "translation": [0.14, -0.06, 0.0], "rotation": [0.0, 0.0, 0.0, 1.0], "scale": [1.0, 1.0, 1.0]},
        {"name": "VanguardArmorMesh", "mesh": 0, "skin": 0},
    ]

    mb = MeshBuilder("VanguardHeroMesh", skinned=True)

    # Pelvis & Tactical Belt
    mb.add_tapered_box((0.0, 0.92, 0.0), (0.36, 0.16, 0.24), UV_Q_ARMOR, joint=J_PELVIS, top_scale_xz=(1.06, 1.04))
    mb.add_tapered_box((0.0, 1.00, 0.0), (0.39, 0.06, 0.26), UV_Q_TRIM, joint=J_PELVIS)
    mb.add_tapered_box((0.0, 1.00, 0.135), (0.10, 0.07, 0.04), UV_Q_GLOW, joint=J_PELVIS)

    # Spine Mid-Torso Carbon Ribbing
    mb.add_tapered_box((0.0, 1.15, 0.0), (0.32, 0.22, 0.22), UV_Q_CARBON, joint=J_SPINE, joint_top=J_CHEST, top_scale_xz=(1.18, 1.12))

    # Armored Chest Cuirass + Arc Reactor Core + Twin Jetpack Pods
    mb.add_tapered_box((0.0, 1.42, 0.01), (0.44, 0.30, 0.28), UV_Q_ARMOR, joint=J_CHEST, top_scale_xz=(1.12, 1.05))
    mb.add_tapered_box((0.0, 1.56, -0.01), (0.30, 0.08, 0.24), UV_Q_TRIM, joint=J_CHEST)
    mb.add_prism_frustum((0.0, 1.44, 0.155), 0.065, 0.050, 0.035, 8, UV_Q_GLOW, joint=J_CHEST, rot_deg=(90.0, 0.0, 0.0))
    # Twin Jetpack Thrusters on back (-Z)
    for sx in (-0.12, 0.12):
        mb.add_tapered_box((sx, 1.43, -0.19), (0.11, 0.26, 0.12), UV_Q_TRIM, joint=J_CHEST, top_scale_xz=(0.85, 0.85))
        mb.add_prism_frustum((sx, 1.28, -0.19), 0.048, 0.036, 0.06, 8, UV_Q_GLOW, joint=J_CHEST)

    # Helmet, Cyan Visor Slit & Crest Fin
    mb.add_prism_frustum((0.0, 1.62, 0.0), 0.085, 0.078, 0.08, 8, UV_Q_CARBON, joint=J_CHEST, joint_top=J_HEAD)
    mb.add_tapered_box((0.0, 1.75, 0.01), (0.23, 0.24, 0.25), UV_Q_ARMOR, joint=J_HEAD, top_scale_xz=(0.90, 0.92))
    mb.add_tapered_box((0.0, 1.76, 0.132), (0.19, 0.065, 0.03), UV_Q_GLOW, joint=J_HEAD)
    mb.add_tapered_box((0.0, 1.89, -0.02), (0.045, 0.08, 0.22), UV_Q_TRIM, joint=J_HEAD, top_scale_xz=(0.6, 0.85))

    # Left & Right Pauldrons, Upper Arms, Forearm Gauntlets & Hands
    for side, j_arm, j_hand in ((-1.0, J_ARM_L, J_HAND_L), (1.0, J_ARM_R, J_HAND_R)):
        ax = side * 0.28
        hx = side * 0.38
        hz = 0.06 if side > 0 else 0.04
        # Pauldron
        mb.add_tapered_box((side * 0.31, 1.58, 0.0), (0.18, 0.15, 0.22), UV_Q_TRIM, joint=j_arm, top_scale_xz=(0.82, 0.86), rot_deg=(0.0, 0.0, -side * 12.0))
        mb.add_tapered_box((side * 0.39, 1.58, 0.0), (0.03, 0.09, 0.14), UV_Q_GLOW, joint=j_arm)
        # Upper Arm
        mb.add_prism_frustum((side * 0.32, 1.42, 0.01), 0.062, 0.072, 0.26, 8, UV_Q_CARBON, joint=j_arm)
        # Forearm Gauntlet
        mb.add_tapered_box((side * 0.36, 1.19, hz * 0.6), (0.12, 0.24, 0.13), UV_Q_ARMOR, joint=j_arm, joint_top=j_hand, top_scale_xz=(1.12, 1.10))
        # Armored Hand / Fist
        mb.add_tapered_box((hx, 1.04, hz), (0.10, 0.10, 0.11), UV_Q_CARBON, joint=j_hand)

    # Left & Right Thighs, Knee Guards, Greaves & Armored Boots (y = 0.00 to 0.88)
    for side, j_leg in ((-1.0, J_LEG_L), (1.0, J_LEG_R)):
        lx = side * 0.14
        # Thigh armor
        mb.add_tapered_box((lx, 0.66, 0.0), (0.16, 0.36, 0.18), UV_Q_ARMOR, joint=j_leg, top_scale_xz=(1.15, 1.12))
        # Knee pad
        mb.add_tapered_box((lx, 0.45, 0.09), (0.12, 0.11, 0.06), UV_Q_TRIM, joint=j_leg)
        # Shin greave
        mb.add_tapered_box((lx, 0.26, -0.01), (0.14, 0.34, 0.16), UV_Q_ARMOR, joint=j_leg, top_scale_xz=(1.10, 1.08))
        # Boot (sole cleanly at y = 0.0)
        mb.add_tapered_box((lx, 0.06, 0.04), (0.15, 0.12, 0.25), UV_Q_CARBON, joint=j_leg, top_scale_xz=(0.90, 0.82))
        mb.add_tapered_box((lx, 0.09, 0.15), (0.11, 0.04, 0.04), UV_Q_GLOW, joint=j_leg)

    q_id = quat_from_euler_deg(0.0, 0.0, 0.0)

    # 5 Keyframed Animations: Idle, Run, Jump, Slash, Shoot
    animations = [
        {
            "name": "Idle",
            "times": [0.0, 0.5, 1.0, 1.5, 2.0],
            "tracks": [
                {"node": J_PELVIS, "path": "translation", "values": [
                    (0.0, 0.92, 0.0), (0.0, 0.945, 0.0), (0.0, 0.92, 0.0), (0.0, 0.905, 0.0), (0.0, 0.92, 0.0)
                ]},
                {"node": J_CHEST, "path": "rotation", "values": [
                    quat_from_euler_deg(2.0, -3.0, 0.0),
                    quat_from_euler_deg(-1.5, 0.0, 0.0),
                    quat_from_euler_deg(2.0, 3.0, 0.0),
                    quat_from_euler_deg(3.0, 0.0, 0.0),
                    quat_from_euler_deg(2.0, -3.0, 0.0),
                ]},
                {"node": J_HEAD, "path": "rotation", "values": [
                    quat_from_euler_deg(0.0, 5.0, 0.0),
                    quat_from_euler_deg(-2.0, 0.0, 0.0),
                    quat_from_euler_deg(0.0, -5.0, 0.0),
                    quat_from_euler_deg(2.0, 0.0, 0.0),
                    quat_from_euler_deg(0.0, 5.0, 0.0),
                ]},
                {"node": J_ARM_R, "path": "rotation", "values": [
                    quat_from_euler_deg(-14.0, 0.0, -6.0),
                    quat_from_euler_deg(-18.0, 2.0, -8.0),
                    quat_from_euler_deg(-14.0, 0.0, -6.0),
                    quat_from_euler_deg(-11.0, -2.0, -5.0),
                    quat_from_euler_deg(-14.0, 0.0, -6.0),
                ]},
                {"node": J_ARM_L, "path": "rotation", "values": [
                    quat_from_euler_deg(-10.0, 0.0, 6.0),
                    quat_from_euler_deg(-7.0, 0.0, 8.0),
                    quat_from_euler_deg(-10.0, 0.0, 6.0),
                    quat_from_euler_deg(-13.0, 0.0, 5.0),
                    quat_from_euler_deg(-10.0, 0.0, 6.0),
                ]},
            ],
        },
        {
            "name": "Run",
            "times": [0.0, 0.2, 0.4, 0.6, 0.8],
            "tracks": [
                {"node": J_PELVIS, "path": "translation", "values": [
                    (0.0, 0.90, 0.0), (0.0, 0.97, 0.0), (0.0, 0.90, 0.0), (0.0, 0.97, 0.0), (0.0, 0.90, 0.0)
                ]},
                {"node": J_SPINE, "path": "rotation", "values": [
                    quat_from_euler_deg(12.0, -8.0, 0.0),
                    quat_from_euler_deg(14.0, 0.0, 0.0),
                    quat_from_euler_deg(12.0, 8.0, 0.0),
                    quat_from_euler_deg(14.0, 0.0, 0.0),
                    quat_from_euler_deg(12.0, -8.0, 0.0),
                ]},
                {"node": J_LEG_L, "path": "rotation", "values": [
                    quat_from_euler_deg(-38.0, 0.0, 0.0),
                    q_id,
                    quat_from_euler_deg(36.0, 0.0, 0.0),
                    q_id,
                    quat_from_euler_deg(-38.0, 0.0, 0.0),
                ]},
                {"node": J_LEG_R, "path": "rotation", "values": [
                    quat_from_euler_deg(36.0, 0.0, 0.0),
                    q_id,
                    quat_from_euler_deg(-38.0, 0.0, 0.0),
                    q_id,
                    quat_from_euler_deg(36.0, 0.0, 0.0),
                ]},
                {"node": J_ARM_L, "path": "rotation", "values": [
                    quat_from_euler_deg(32.0, 0.0, 8.0),
                    quat_from_euler_deg(-6.0, 0.0, 8.0),
                    quat_from_euler_deg(-36.0, 0.0, 8.0),
                    quat_from_euler_deg(-6.0, 0.0, 8.0),
                    quat_from_euler_deg(32.0, 0.0, 8.0),
                ]},
                {"node": J_ARM_R, "path": "rotation", "values": [
                    quat_from_euler_deg(-36.0, 0.0, -8.0),
                    quat_from_euler_deg(-6.0, 0.0, -8.0),
                    quat_from_euler_deg(32.0, 0.0, -8.0),
                    quat_from_euler_deg(-6.0, 0.0, -8.0),
                    quat_from_euler_deg(-36.0, 0.0, -8.0),
                ]},
            ],
        },
        {
            "name": "Jump",
            "times": [0.0, 0.18, 0.48, 0.78, 1.0],
            "tracks": [
                {"node": J_PELVIS, "path": "translation", "values": [
                    (0.0, 0.92, 0.0), (0.0, 0.80, 0.0), (0.0, 1.12, 0.0), (0.0, 0.98, 0.0), (0.0, 0.92, 0.0)
                ]},
                {"node": J_CHEST, "path": "rotation", "values": [
                    q_id,
                    quat_from_euler_deg(16.0, 0.0, 0.0),
                    quat_from_euler_deg(-10.0, 0.0, 0.0),
                    quat_from_euler_deg(6.0, 0.0, 0.0),
                    q_id,
                ]},
                {"node": J_LEG_L, "path": "rotation", "values": [
                    q_id,
                    quat_from_euler_deg(-24.0, 0.0, 0.0),
                    quat_from_euler_deg(-42.0, 0.0, 4.0),
                    quat_from_euler_deg(-15.0, 0.0, 2.0),
                    q_id,
                ]},
                {"node": J_LEG_R, "path": "rotation", "values": [
                    q_id,
                    quat_from_euler_deg(-24.0, 0.0, 0.0),
                    quat_from_euler_deg(22.0, 0.0, -4.0),
                    quat_from_euler_deg(8.0, 0.0, -2.0),
                    q_id,
                ]},
                {"node": J_ARM_L, "path": "rotation", "values": [
                    q_id,
                    quat_from_euler_deg(24.0, 0.0, 12.0),
                    quat_from_euler_deg(-58.0, 0.0, 26.0),
                    quat_from_euler_deg(-24.0, 0.0, 14.0),
                    q_id,
                ]},
                {"node": J_ARM_R, "path": "rotation", "values": [
                    q_id,
                    quat_from_euler_deg(24.0, 0.0, -12.0),
                    quat_from_euler_deg(-58.0, 0.0, -26.0),
                    quat_from_euler_deg(-24.0, 0.0, -14.0),
                    q_id,
                ]},
            ],
        },
        {
            "name": "Slash",
            "times": [0.0, 0.14, 0.30, 0.46, 0.60],
            "tracks": [
                {"node": J_SPINE, "path": "rotation", "values": [
                    q_id,
                    quat_from_euler_deg(6.0, -32.0, 0.0),
                    quat_from_euler_deg(14.0, 38.0, 0.0),
                    quat_from_euler_deg(8.0, 18.0, 0.0),
                    q_id,
                ]},
                {"node": J_ARM_R, "path": "rotation", "values": [
                    quat_from_euler_deg(-16.0, 0.0, -8.0),
                    quat_from_euler_deg(-82.0, -28.0, -34.0),
                    quat_from_euler_deg(-28.0, 56.0, 18.0),
                    quat_from_euler_deg(-20.0, 24.0, 4.0),
                    quat_from_euler_deg(-16.0, 0.0, -8.0),
                ]},
                {"node": J_HAND_R, "path": "rotation", "values": [
                    q_id,
                    quat_from_euler_deg(-25.0, -15.0, 0.0),
                    quat_from_euler_deg(35.0, 22.0, 12.0),
                    quat_from_euler_deg(12.0, 8.0, 0.0),
                    q_id,
                ]},
                {"node": J_ARM_L, "path": "rotation", "values": [
                    quat_from_euler_deg(-10.0, 0.0, 8.0),
                    quat_from_euler_deg(-24.0, 18.0, 18.0),
                    quat_from_euler_deg(22.0, -20.0, 24.0),
                    quat_from_euler_deg(6.0, -8.0, 14.0),
                    quat_from_euler_deg(-10.0, 0.0, 8.0),
                ]},
            ],
        },
        {
            "name": "Shoot",
            "times": [0.0, 0.08, 0.18, 0.32, 0.45],
            "tracks": [
                {"node": J_CHEST, "path": "rotation", "values": [
                    quat_from_euler_deg(4.0, -10.0, 0.0),
                    quat_from_euler_deg(-8.0, -16.0, 0.0),
                    quat_from_euler_deg(-4.0, -12.0, 0.0),
                    quat_from_euler_deg(2.0, -10.0, 0.0),
                    quat_from_euler_deg(4.0, -10.0, 0.0),
                ]},
                {"node": J_ARM_R, "path": "rotation", "values": [
                    quat_from_euler_deg(-78.0, 8.0, 0.0),
                    quat_from_euler_deg(-96.0, 12.0, -6.0),
                    quat_from_euler_deg(-84.0, 10.0, -2.0),
                    quat_from_euler_deg(-79.0, 8.0, 0.0),
                    quat_from_euler_deg(-78.0, 8.0, 0.0),
                ]},
                {"node": J_HAND_R, "path": "rotation", "values": [
                    quat_from_euler_deg(-10.0, 0.0, 0.0),
                    quat_from_euler_deg(-26.0, 0.0, 0.0),
                    quat_from_euler_deg(-14.0, 0.0, 0.0),
                    quat_from_euler_deg(-10.0, 0.0, 0.0),
                    quat_from_euler_deg(-10.0, 0.0, 0.0),
                ]},
            ],
        },
    ]

    mat_spec = {
        "name": "VanguardArmor",
        "pbrMetallicRoughness": {
            "baseColorFactor": [0.92, 0.96, 1.0, 1.0],
            "metallicFactor": 0.85,
            "roughnessFactor": 0.32,
            "baseColorTexture": {"index": 0},
            "metallicRoughnessTexture": {"index": 2},
        },
        "normalTexture": {"index": 1},
        "emissiveTexture": {"index": 3},
        "emissiveFactor": [0.22, 0.92, 1.0],
    }
    img_uris = [
        "../textures/Vanguard_Albedo.png",
        "../textures/Vanguard_Normal.png",
        "../textures/Vanguard_MR.png",
        "../textures/Vanguard_Emissive.png",
    ]
    return assemble_mesh_glb(
        [mb],
        nodes,
        scene_root_nodes=[0, 11],
        material_spec=mat_spec,
        image_uris=img_uris,
        skin_joint_indices=list(range(11)),
        skeleton_root=0,
        animations_spec=animations,
    )


# ============================================================================
# 2. Skinned Enemy: meshes/SentinelBot.glb (5 Skeleton Joints, 3 Animations)
# ============================================================================
def build_sentinel_bot_glb() -> bytes:
    # Joint indices (0..4):
    # 0: Core       [0.00, 1.15, 0.00]
    # 1: TurretHead [0.00, 1.49, 0.00] (local [0.0, +0.34, 0.0])
    # 2: Thruster_L [-0.46, 1.05, 0.00] (local [-0.46, -0.10, 0.0])
    # 3: Thruster_R [+0.46, 1.05, 0.00] (local [+0.46, -0.10, 0.0])
    # 4: Muzzle     [0.00, 1.46, 0.46] (local [0.0, -0.03, +0.46] under TurretHead)
    # 5: SentinelChassisMesh (mesh=0, skin=0)
    J_CORE, J_HEAD, J_THR_L, J_THR_R, J_MUZZLE = 0, 1, 2, 3, 4

    nodes: List[Dict] = [
        {"name": "Core", "translation": [0.0, 1.15, 0.0], "rotation": [0.0, 0.0, 0.0, 1.0], "scale": [1.0, 1.0, 1.0], "children": [1, 2, 3]},
        {"name": "TurretHead", "translation": [0.0, 0.34, 0.0], "rotation": [0.0, 0.0, 0.0, 1.0], "scale": [1.0, 1.0, 1.0], "children": [4]},
        {"name": "Thruster_L", "translation": [-0.46, -0.10, 0.0], "rotation": [0.0, 0.0, 0.0, 1.0], "scale": [1.0, 1.0, 1.0]},
        {"name": "Thruster_R", "translation": [0.46, -0.10, 0.0], "rotation": [0.0, 0.0, 0.0, 1.0], "scale": [1.0, 1.0, 1.0]},
        {"name": "Muzzle", "translation": [0.0, -0.03, 0.46], "rotation": [0.0, 0.0, 0.0, 1.0], "scale": [1.0, 1.0, 1.0]},
        {"name": "SentinelChassisMesh", "mesh": 0, "skin": 0},
    ]

    mb = MeshBuilder("SentinelBotMesh", skinned=True)

    # Central Armored Core Octagon + Lower Stabilizer Pylon + Glowing Bottom Anti-Grav Ring
    mb.add_prism_frustum((0.0, 1.14, 0.0), 0.28, 0.34, 0.32, 8, UV_Q_ARMOR, joint=J_CORE)
    mb.add_prism_frustum((0.0, 0.88, 0.0), 0.12, 0.26, 0.22, 8, UV_Q_CARBON, joint=J_CORE)
    mb.add_prism_frustum((0.0, 0.74, 0.0), 0.16, 0.11, 0.06, 8, UV_Q_GLOW, joint=J_CORE)
    # Shoulder Strut Arms linking Core -> Thrusters
    mb.add_tapered_box((-0.28, 1.12, 0.0), (0.30, 0.09, 0.12), UV_Q_CARBON, joint=J_CORE)
    mb.add_tapered_box((0.28, 1.12, 0.0), (0.30, 0.09, 0.12), UV_Q_CARBON, joint=J_CORE)

    # Rotating TurretHead Dome + Glowing Hunter Eye Visor + Sensor Antennae
    mb.add_tapered_box((0.0, 1.49, 0.0), (0.42, 0.24, 0.44), UV_Q_ARMOR, joint=J_HEAD, top_scale_xz=(0.78, 0.82))
    mb.add_tapered_box((0.0, 1.52, 0.225), (0.28, 0.08, 0.04), UV_Q_GLOW, joint=J_HEAD)
    mb.add_tapered_box((-0.14, 1.70, -0.08), (0.03, 0.20, 0.05), UV_Q_TRIM, joint=J_HEAD, rot_deg=(-12.0, 0.0, 8.0))
    mb.add_tapered_box((0.14, 1.70, -0.08), (0.03, 0.20, 0.05), UV_Q_TRIM, joint=J_HEAD, rot_deg=(-12.0, 0.0, -8.0))

    # Twin Forward Railgun Barrels on Muzzle
    for bx in (-0.08, 0.08):
        mb.add_prism_frustum((bx, 1.45, 0.36), 0.042, 0.034, 0.34, 8, UV_Q_CARBON, joint=J_MUZZLE, rot_deg=(90.0, 0.0, 0.0))
        mb.add_prism_frustum((bx, 1.45, 0.54), 0.046, 0.046, 0.05, 8, UV_Q_GLOW, joint=J_MUZZLE, rot_deg=(90.0, 0.0, 0.0))

    # Articulated Side Gimbal Pods (Thruster_L & Thruster_R)
    for side, j_thr in ((-1.0, J_THR_L), (1.0, J_THR_R)):
        tx = side * 0.48
        mb.add_tapered_box((tx, 1.06, 0.0), (0.16, 0.28, 0.26), UV_Q_TRIM, joint=j_thr, top_scale_xz=(0.86, 0.88))
        mb.add_prism_frustum((tx, 0.86, 0.0), 0.095, 0.070, 0.14, 8, UV_Q_GLOW, joint=j_thr)

    q_id = quat_from_euler_deg(0.0, 0.0, 0.0)
    animations = [
        {
            "name": "Patrol",
            "times": [0.0, 0.6, 1.2, 1.8, 2.4],
            "tracks": [
                {"node": J_CORE, "path": "translation", "values": [
                    (0.0, 1.15, 0.0), (0.0, 1.24, 0.0), (0.0, 1.15, 0.0), (0.0, 1.07, 0.0), (0.0, 1.15, 0.0)
                ]},
                {"node": J_HEAD, "path": "rotation", "values": [
                    q_id,
                    quat_from_euler_deg(0.0, 28.0, 0.0),
                    q_id,
                    quat_from_euler_deg(0.0, -28.0, 0.0),
                    q_id,
                ]},
                {"node": J_THR_L, "path": "rotation", "values": [
                    quat_from_euler_deg(6.0, 0.0, 4.0),
                    quat_from_euler_deg(-6.0, 0.0, 8.0),
                    quat_from_euler_deg(6.0, 0.0, 4.0),
                    quat_from_euler_deg(10.0, 0.0, 2.0),
                    quat_from_euler_deg(6.0, 0.0, 4.0),
                ]},
                {"node": J_THR_R, "path": "rotation", "values": [
                    quat_from_euler_deg(6.0, 0.0, -4.0),
                    quat_from_euler_deg(-6.0, 0.0, -8.0),
                    quat_from_euler_deg(6.0, 0.0, -4.0),
                    quat_from_euler_deg(10.0, 0.0, -2.0),
                    quat_from_euler_deg(6.0, 0.0, -4.0),
                ]},
            ],
        },
        {
            "name": "Chase",
            "times": [0.0, 0.22, 0.45, 0.68, 0.90],
            "tracks": [
                {"node": J_CORE, "path": "translation", "values": [
                    (0.0, 1.20, 0.0), (0.0, 1.26, 0.04), (0.0, 1.18, 0.0), (0.0, 1.25, 0.04), (0.0, 1.20, 0.0)
                ]},
                {"node": J_CORE, "path": "rotation", "values": [
                    quat_from_euler_deg(16.0, 0.0, 0.0),
                    quat_from_euler_deg(20.0, 0.0, -4.0),
                    quat_from_euler_deg(16.0, 0.0, 0.0),
                    quat_from_euler_deg(20.0, 0.0, 4.0),
                    quat_from_euler_deg(16.0, 0.0, 0.0),
                ]},
                {"node": J_THR_L, "path": "rotation", "values": [
                    quat_from_euler_deg(28.0, 0.0, 8.0),
                    quat_from_euler_deg(34.0, 0.0, 10.0),
                    quat_from_euler_deg(28.0, 0.0, 8.0),
                    quat_from_euler_deg(34.0, 0.0, 10.0),
                    quat_from_euler_deg(28.0, 0.0, 8.0),
                ]},
                {"node": J_THR_R, "path": "rotation", "values": [
                    quat_from_euler_deg(28.0, 0.0, -8.0),
                    quat_from_euler_deg(34.0, 0.0, -10.0),
                    quat_from_euler_deg(28.0, 0.0, -8.0),
                    quat_from_euler_deg(34.0, 0.0, -10.0),
                    quat_from_euler_deg(28.0, 0.0, -8.0),
                ]},
                {"node": J_MUZZLE, "path": "translation", "values": [
                    (0.0, -0.03, 0.46), (0.0, -0.03, 0.39), (0.0, -0.03, 0.46), (0.0, -0.03, 0.39), (0.0, -0.03, 0.46)
                ]},
            ],
        },
        {
            "name": "Stunned",
            "times": [0.0, 0.35, 0.70, 1.05, 1.40],
            "tracks": [
                {"node": J_CORE, "path": "translation", "values": [
                    (0.0, 0.92, 0.0), (0.04, 0.86, -0.03), (-0.04, 0.90, 0.03), (0.02, 0.85, 0.0), (0.0, 0.92, 0.0)
                ]},
                {"node": J_CORE, "path": "rotation", "values": [
                    quat_from_euler_deg(8.0, 0.0, 14.0),
                    quat_from_euler_deg(-10.0, 12.0, -18.0),
                    quat_from_euler_deg(12.0, -14.0, 16.0),
                    quat_from_euler_deg(-6.0, 8.0, -12.0),
                    quat_from_euler_deg(8.0, 0.0, 14.0),
                ]},
                {"node": J_HEAD, "path": "rotation", "values": [
                    quat_from_euler_deg(22.0, -18.0, 10.0),
                    quat_from_euler_deg(26.0, 20.0, -12.0),
                    quat_from_euler_deg(20.0, -12.0, 8.0),
                    quat_from_euler_deg(25.0, 14.0, -8.0),
                    quat_from_euler_deg(22.0, -18.0, 10.0),
                ]},
            ],
        },
    ]

    mat_spec = {
        "name": "SentinelChassis",
        "pbrMetallicRoughness": {
            "baseColorFactor": [0.85, 0.88, 0.94, 1.0],
            "metallicFactor": 0.88,
            "roughnessFactor": 0.30,
            "baseColorTexture": {"index": 0},
            "metallicRoughnessTexture": {"index": 2},
        },
        "normalTexture": {"index": 1},
        "emissiveTexture": {"index": 3},
        "emissiveFactor": [1.0, 0.35, 0.12],
    }
    img_uris = [
        "../textures/Sentinel_Albedo.png",
        "../textures/Vanguard_Normal.png",
        "../textures/Vanguard_MR.png",
        "../textures/Sentinel_Emissive.png",
    ]
    return assemble_mesh_glb(
        [mb],
        nodes,
        scene_root_nodes=[0, 5],
        material_spec=mat_spec,
        image_uris=img_uris,
        skin_joint_indices=[0, 1, 2, 3, 4],
        skeleton_root=0,
        animations_spec=animations,
    )


# ============================================================================
# 3. Static Modular 3D Meshes (PulseBlade, OutpostPillar, ForceGateFrame, GravityCrate, StarfallCore)
# ============================================================================
def build_pulse_blade_glb() -> bytes:
    mb = MeshBuilder("PulseBladeMesh", skinned=False)
    # Grip centered at origin (0,0,0) for Hand_R socket attachment; blade extends along +Y/+Z
    mb.add_prism_frustum((0.0, 0.0, 0.0), 0.024, 0.026, 0.22, 8, UV_Q_CARBON)
    mb.add_prism_frustum((0.0, -0.13, 0.0), 0.036, 0.026, 0.05, 8, UV_Q_TRIM)
    # Crossguard emitter housing
    mb.add_tapered_box((0.0, 0.13, 0.0), (0.18, 0.055, 0.065), UV_Q_TRIM, top_scale_xz=(0.82, 0.85))
    mb.add_tapered_box((0.0, 0.16, 0.0), (0.09, 0.04, 0.05), UV_Q_GLOW)
    # Fuller spine + Glowing Plasma Edge + Tapered Tip
    mb.add_tapered_box((0.0, 0.54, -0.012), (0.026, 0.72, 0.045), UV_Q_ARMOR, top_scale_xz=(0.45, 0.55))
    mb.add_tapered_box((0.0, 0.55, 0.022), (0.014, 0.74, 0.068), UV_Q_GLOW, top_scale_xz=(0.35, 0.45))
    mb.add_tapered_box((0.0, 0.99, 0.008), (0.012, 0.16, 0.075), UV_Q_GLOW, top_scale_xz=(0.08, 0.08))

    nodes = [{"name": "PulseBladeRoot", "mesh": 0}]
    mat_spec = {
        "name": "PulseBladeMat",
        "pbrMetallicRoughness": {
            "baseColorFactor": [0.85, 0.96, 1.0, 1.0],
            "metallicFactor": 0.80,
            "roughnessFactor": 0.22,
            "baseColorTexture": {"index": 0},
            "metallicRoughnessTexture": {"index": 2},
        },
        "normalTexture": {"index": 1},
        "emissiveTexture": {"index": 3},
        "emissiveFactor": [0.25, 0.95, 1.0],
    }
    uris = [
        "../textures/Vanguard_Albedo.png",
        "../textures/Vanguard_Normal.png",
        "../textures/Vanguard_MR.png",
        "../textures/Vanguard_Emissive.png",
    ]
    return assemble_mesh_glb([mb], nodes, [0], mat_spec, uris)


def build_outpost_pillar_glb() -> bytes:
    mb = MeshBuilder("OutpostPillarMesh", skinned=False)
    # Grounded at y = 0.0 up to y = 3.60m
    mb.add_prism_frustum((0.0, 0.22, 0.0), 0.62, 0.52, 0.44, 8, UV_Q_TRIM)
    mb.add_prism_frustum((0.0, 0.52, 0.0), 0.50, 0.42, 0.16, 8, UV_Q_CARBON)
    mb.add_prism_frustum((0.0, 1.85, 0.0), 0.40, 0.38, 2.50, 8, UV_Q_ARMOR)
    # 4 vertical neon energy ribs along cardinal sides
    for ang_deg in (0.0, 90.0, 180.0, 270.0):
        rad = math.radians(ang_deg)
        rx, rz = math.sin(rad) * 0.39, math.cos(rad) * 0.39
        mb.add_tapered_box((rx, 1.85, rz), (0.08, 2.20, 0.08), UV_Q_GLOW, rot_deg=(0.0, ang_deg, 0.0))
    # Capital collar & top crown
    mb.add_prism_frustum((0.0, 3.20, 0.0), 0.40, 0.54, 0.24, 8, UV_Q_CARBON)
    mb.add_prism_frustum((0.0, 3.46, 0.0), 0.56, 0.60, 0.28, 8, UV_Q_TRIM)

    nodes = [{"name": "OutpostPillarRoot", "mesh": 0}]
    mat_spec = {
        "name": "OutpostPillarMat",
        "pbrMetallicRoughness": {
            "baseColorFactor": [0.82, 0.87, 0.94, 1.0],
            "metallicFactor": 0.78,
            "roughnessFactor": 0.40,
            "baseColorTexture": {"index": 0},
            "metallicRoughnessTexture": {"index": 2},
        },
        "normalTexture": {"index": 1},
        "emissiveTexture": {"index": 3},
        "emissiveFactor": [0.18, 0.88, 1.0],
    }
    uris = [
        "../textures/Vanguard_Albedo.png",
        "../textures/Vanguard_Normal.png",
        "../textures/Vanguard_MR.png",
        "../textures/Vanguard_Emissive.png",
    ]
    return assemble_mesh_glb([mb], nodes, [0], mat_spec, uris)


def build_force_gate_frame_glb() -> bytes:
    mb = MeshBuilder("ForceGateFrameMesh", skinned=False)
    # Walk-through sci-fi archway: clear portal x in [-1.35, +1.35], y in [0.0, 2.90]
    for side in (-1.0, 1.0):
        px = side * 1.68
        # Plinth
        mb.add_tapered_box((px, 0.20, 0.0), (0.68, 0.40, 0.76), UV_Q_CARBON, top_scale_xz=(0.88, 0.88))
        # Main Pylon
        mb.add_tapered_box((px, 1.75, 0.0), (0.52, 2.70, 0.58), UV_Q_ARMOR, top_scale_xz=(0.86, 0.90))
        # Inner Force-Field Emitter Rail (glowing strip facing portal)
        mb.add_tapered_box((side * 1.40, 1.65, 0.0), (0.09, 2.40, 0.20), UV_Q_GLOW)
        # Angled shoulder gusset
        mb.add_tapered_box((side * 1.28, 2.96, 0.0), (0.62, 0.34, 0.50), UV_Q_TRIM, rot_deg=(0.0, 0.0, side * 26.0))

    # Overhead Lintel Span
    mb.add_tapered_box((0.0, 3.30, 0.0), (4.05, 0.48, 0.64), UV_Q_ARMOR, top_scale_xz=(0.92, 0.88))
    mb.add_tapered_box((0.0, 3.04, 0.0), (2.86, 0.10, 0.24), UV_Q_GLOW)
    mb.add_tapered_box((0.0, 3.60, 0.0), (1.40, 0.16, 0.44), UV_Q_TRIM)

    nodes = [{"name": "ForceGateFrameRoot", "mesh": 0}]
    mat_spec = {
        "name": "ForceGateMat",
        "pbrMetallicRoughness": {
            "baseColorFactor": [0.84, 0.89, 0.96, 1.0],
            "metallicFactor": 0.82,
            "roughnessFactor": 0.36,
            "baseColorTexture": {"index": 0},
            "metallicRoughnessTexture": {"index": 2},
        },
        "normalTexture": {"index": 1},
        "emissiveTexture": {"index": 3},
        "emissiveFactor": [0.22, 0.92, 1.0],
    }
    uris = [
        "../textures/Vanguard_Albedo.png",
        "../textures/Vanguard_Normal.png",
        "../textures/Vanguard_MR.png",
        "../textures/Vanguard_Emissive.png",
    ]
    return assemble_mesh_glb([mb], nodes, [0], mat_spec, uris)


def build_gravity_crate_glb() -> bytes:
    mb = MeshBuilder("GravityCrateMesh", skinned=False)
    # Centered 1.0m cube (-0.50..+0.50) matching Box Collider3D cleanly
    mb.add_tapered_box((0.0, 0.0, 0.0), (0.88, 0.88, 0.88), UV_Q_ARMOR)
    #Glowing Anti-Grav Equatorial Bands
    mb.add_tapered_box((0.0, 0.0, 0.0), (0.94, 0.14, 0.94), UV_Q_GLOW)
    mb.add_tapered_box((0.0, 0.0, 0.0), (0.14, 0.94, 0.94), UV_Q_GLOW)
    # 8 Reinforced Corner Bumpers -> crisp 1.0m outer bounds
    for sx in (-0.39, 0.39):
        for sy in (-0.39, 0.39):
            for sz in (-0.39, 0.39):
                mb.add_tapered_box((sx, sy, sz), (0.22, 0.22, 0.22), UV_Q_TRIM)

    nodes = [{"name": "GravityCrateRoot", "mesh": 0}]
    mat_spec = {
        "name": "GravityCrateMat",
        "pbrMetallicRoughness": {
            "baseColorFactor": [0.90, 0.94, 1.0, 1.0],
            "metallicFactor": 0.76,
            "roughnessFactor": 0.38,
            "baseColorTexture": {"index": 0},
            "metallicRoughnessTexture": {"index": 2},
        },
        "normalTexture": {"index": 1},
        "emissiveTexture": {"index": 3},
        "emissiveFactor": [0.24, 0.94, 1.0],
    }
    uris = [
        "../textures/Vanguard_Albedo.png",
        "../textures/Vanguard_Normal.png",
        "../textures/Vanguard_MR.png",
        "../textures/Vanguard_Emissive.png",
    ]
    return assemble_mesh_glb([mb], nodes, [0], mat_spec, uris)


def build_starfall_core_glb() -> bytes:
    mb = MeshBuilder("StarfallCoreMesh", skinned=False)
    # Central Faceted Starfall Relic Crystal + Intersecting Gyro Containment Rings
    mb.add_octa_crystal((0.0, 0.0, 0.0), radius_xz=0.34, half_height=0.56, uv_rect=UV_FULL, sides=8)
    mb.add_torus_ring((0.0, 0.0, 0.0), major_r=0.56, minor_r=0.042, seg_major=16, seg_minor=6, uv_rect=UV_FULL, rot_deg=(28.0, 15.0, 0.0))
    mb.add_torus_ring((0.0, 0.0, 0.0), major_r=0.64, minor_r=0.036, seg_major=16, seg_minor=6, uv_rect=UV_FULL, rot_deg=(-32.0, -20.0, 55.0))

    nodes = [{"name": "StarfallCoreRoot", "mesh": 0}]
    mat_spec = {
        "name": "StarfallCoreDefault",
        "pbrMetallicRoughness": {
            "baseColorFactor": [0.22, 0.90, 1.0, 0.92],
            "metallicFactor": 0.35,
            "roughnessFactor": 0.14,
            "baseColorTexture": {"index": 0},
        },
        "emissiveTexture": {"index": 0},
        "emissiveFactor": [0.25, 0.95, 1.0],
        "alphaMode": "BLEND",
        "doubleSided": True,
    }
    return assemble_mesh_glb([mb], nodes, [0], mat_spec, ["../textures/HoloGrid.png"])


# ============================================================================
# 4. Pure-Python PNG Encoder + Procedural 4-Channel Sci-Fi PBR Textures
# ============================================================================
def pack_png_chunk(chunk_type: bytes, data: bytes) -> bytes:
    crc = zlib.crc32(chunk_type + data) & 0xFFFFFFFF
    return struct.pack(">I", len(data)) + chunk_type + data + struct.pack(">I", crc)


def encode_rgba_png(width: int, height: int, rgba_bytes: bytes) -> bytes:
    assert len(rgba_bytes) == width * height * 4
    stride = width * 4
    raw_scanlines = bytearray()
    for y in range(height):
        raw_scanlines.append(0)  # Filter type 0 (None)
        row_off = y * stride
        raw_scanlines.extend(rgba_bytes[row_off : row_off + stride])

    ihdr = struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)
    compressed = zlib.compress(bytes(raw_scanlines), level=9)
    return (
        b"\x89PNG\r\n\x1a\n"
        + pack_png_chunk(b"IHDR", ihdr)
        + pack_png_chunk(b"IDAT", compressed)
        + pack_png_chunk(b"IEND", b"")
    )


def write_png_with_import(rel_tex_path: str, width: int, height: int, rgba: bytes, srgb: bool) -> None:
    abs_png = OUTPOST_ROOT / rel_tex_path
    write_bytes_deterministic(abs_png, encode_rgba_png(width, height, rgba))
    guid = make_guid(rel_tex_path)
    sidecar = (
        "@aero-import version=1\n"
        f"guid={guid}\n"
        "importer=texture2d\n"
        "filter=linear\n"
        "wrap=repeat\n"
        f"srgb={'true' if srgb else 'false'}\n"
        "ppu=100.0000\n"
    )
    write_text_deterministic(Path(str(abs_png) + ".import"), sidecar)


def normals_from_heightfield(width: int, height: int, heights: Sequence[float], strength: float) -> bytes:
    out = bytearray(width * height * 4)
    for y in range(height):
        ym = (y - 1) % height
        yp = (y + 1) % height
        for x in range(width):
            xm = (x - 1) % width
            xp = (x + 1) % width
            dhx = (heights[y * width + xp] - heights[y * width + xm]) * strength
            dhy = (heights[yp * width + x] - heights[ym * width + x]) * strength
            nx, ny, nz = v3_norm((-dhx, -dhy, 1.0))
            off = (y * width + x) * 4
            out[off + 0] = int(clamp(round((nx * 0.5 + 0.5) * 255.0), 0, 255))
            out[off + 1] = int(clamp(round((ny * 0.5 + 0.5) * 255.0), 0, 255))
            out[off + 2] = int(clamp(round((nz * 0.5 + 0.5) * 255.0), 0, 255))
            out[off + 3] = 255
    return bytes(out)


def generate_vanguard_and_sentinel_textures() -> None:
    w = h = 256
    van_alb = bytearray(w * h * 4)
    van_mr = bytearray(w * h * 4)
    van_emi = bytearray(w * h * 4)
    van_hgt = [0.5] * (w * h)

    sen_alb = bytearray(w * h * 4)
    sen_emi = bytearray(w * h * 4)

    for y in range(h):
        for x in range(w):
            idx = y * w + x
            off = idx * 4
            qx = 0 if x < 128 else 1
            qy = 0 if y < 128 else 1
            lx = x & 127
            ly = y & 127

            # subtle deterministic micro-grain
            grain = (((x * 73 + y * 151) ^ (x * 19)) & 15) - 7  # -7..+8

            if qx == 0 and qy == 0:
                # Q0: Brushed Cobalt-Titanium Armor Plating with beveled seams & rivets
                border = min(lx, 127 - lx, ly, 127 - ly)
                sub_seam = min(abs(lx - 64), abs(ly - 64))
                groove = border < 5 or sub_seam < 2
                bevel = (5 <= border < 9) or (2 <= sub_seam < 5)
                rivet = False
                for rx in (14, 113):
                    for ry in (14, 113):
                        if (lx - rx) ** 2 + (ly - ry) ** 2 <= 9:
                            rivet = True
                if groove:
                    van_hgt[idx] = 0.12
                    r, g, b = 34, 52, 78
                    ao, rough, metal = 110, 195, 140
                    sr, sg, sb = 26, 28, 36
                elif rivet:
                    van_hgt[idx] = 0.88
                    r, g, b = 190, 214, 244
                    ao, rough, metal = 240, 65, 248
                    sr, sg, sb = 92, 98, 114
                else:
                    van_hgt[idx] = 0.72 if not bevel else 0.45
                    r = int(clamp(82 + (ly // 4) + grain // 2, 0, 255))
                    g = int(clamp(138 + (ly // 5) + grain // 2, 0, 255))
                    b = int(clamp(212 + (ly // 8) + grain // 2, 0, 255))
                    ao, rough, metal = 248, 76, 238
                    # Sentinel dark obsidian armor + crimson tactical stripe
                    stripe = 54 <= (lx + ly) % 128 <= 64
                    sr = (178 if stripe else 48) + grain // 3
                    sg = (52 if stripe else 54) + grain // 3
                    sb = (38 if stripe else 66) + grain // 3

                van_alb[off : off + 4] = bytes((r, g, b, 255))
                van_mr[off : off + 4] = bytes((ao, rough, metal, 255))
                van_emi[off : off + 4] = bytes((0, 0, 0, 255))
                sen_alb[off : off + 4] = bytes((int(clamp(sr, 0, 255)), int(clamp(sg, 0, 255)), int(clamp(sb, 0, 255)), 255))
                sen_emi[off : off + 4] = bytes((0, 0, 0, 255))

            elif qx == 1 and qy == 0:
                # Q1: Carbon-Fiber / Servo Ribbed Undersuit (matte, low metallic)
                rib = math.sin(ly * 0.55) * 0.5 + 0.5
                weave = 1 if (((lx // 4) + (ly // 4)) & 1) == 0 else 0
                van_hgt[idx] = 0.30 + 0.28 * rib + 0.08 * weave
                base = int(34 + 18 * rib + 8 * weave)
                van_alb[off : off + 4] = bytes((base, base + 5, base + 12, 255))
                van_mr[off : off + 4] = bytes((int(175 + 55 * rib), 218, 38, 255))
                van_emi[off : off + 4] = bytes((0, 0, 0, 255))
                sen_alb[off : off + 4] = bytes((base + 14, base + 16, base + 22, 255))
                sen_emi[off : off + 4] = bytes((0, 0, 0, 255))

            elif qx == 0 and qy == 1:
                # Q2: Trim / Pauldron / Crate Corner Accent Plating (pearl-silver + gold chevron)
                border = min(lx, 127 - lx, ly, 127 - ly)
                chev = ((lx + ly) // 12) % 4 == 0 and 24 <= ly <= 104
                if border < 4:
                    van_hgt[idx] = 0.16
                    r, g, b = 46, 56, 72
                    ao, rough, metal = 120, 185, 130
                    sr, sg, sb = 32, 34, 42
                elif chev:
                    van_hgt[idx] = 0.64
                    r, g, b = 238, 182, 58
                    ao, rough, metal = 245, 92, 215
                    sr, sg, sb = 228, 126, 36
                else:
                    van_hgt[idx] = 0.68
                    r = int(clamp(206 + grain // 2, 0, 255))
                    g = int(clamp(216 + grain // 2, 0, 255))
                    b = int(clamp(230 + grain // 2, 0, 255))
                    ao, rough, metal = 250, 84, 228
                    sr, sg, sb = 74 + grain // 3, 80 + grain // 3, 94 + grain // 3
                van_alb[off : off + 4] = bytes((r, g, b, 255))
                van_mr[off : off + 4] = bytes((ao, rough, metal, 255))
                van_emi[off : off + 4] = bytes((0, 0, 0, 255))
                sen_alb[off : off + 4] = bytes((int(clamp(sr, 0, 255)), int(clamp(sg, 0, 255)), int(clamp(sb, 0, 255)), 255))
                sen_emi[off : off + 4] = bytes((0, 0, 0, 255))

            else:
                # Q3: Neon Emissive Core / Visor / Plasma Conduit Quadrant
                dx = (lx - 63.5) / 63.5
                dy = (ly - 63.5) / 63.5
                rad = math.sqrt(dx * dx + dy * dy)
                ring = math.exp(-((rad - 0.52) ** 2) / 0.035)
                center_glow = smoothstep(0.78, 0.0, rad)
                scan = 0.86 + 0.14 * math.sin(ly * 0.7)
                e_lvl = clamp((0.55 * center_glow + 0.65 * ring) * scan, 0.28, 1.0)
                van_hgt[idx] = 0.55 + 0.25 * ring

                # Cyan plasma for Vanguard
                cr = int(clamp(42 + 165 * (e_lvl ** 2), 0, 255))
                cg = int(clamp(195 + 60 * e_lvl, 0, 255))
                cb = 255
                van_alb[off : off + 4] = bytes((cr, cg, cb, 255))
                van_mr[off : off + 4] = bytes((255, 42, 60, 255))
                van_emi[off : off + 4] = bytes((int(cr * e_lvl), int(cg * e_lvl), int(255 * e_lvl), 255))

                # Crimson-Amber plasma for SentinelBot
                ar = 255
                ag = int(clamp(55 + 150 * (e_lvl ** 1.6), 0, 255))
                ab = int(clamp(18 + 80 * (e_lvl ** 2.4), 0, 255))
                sen_alb[off : off + 4] = bytes((ar, ag, ab, 255))
                sen_emi[off : off + 4] = bytes((int(255 * e_lvl), int(ag * e_lvl), int(ab * e_lvl), 255))

    van_nrm = normals_from_heightfield(w, h, van_hgt, strength=3.2)

    write_png_with_import("textures/Vanguard_Albedo.png", w, h, bytes(van_alb), srgb=True)
    write_png_with_import("textures/Vanguard_Normal.png", w, h, van_nrm, srgb=False)
    write_png_with_import("textures/Vanguard_MR.png", w, h, bytes(van_mr), srgb=False)
    write_png_with_import("textures/Vanguard_Emissive.png", w, h, bytes(van_emi), srgb=True)
    write_png_with_import("textures/Sentinel_Albedo.png", w, h, bytes(sen_alb), srgb=True)
    write_png_with_import("textures/Sentinel_Emissive.png", w, h, bytes(sen_emi), srgb=True)


def generate_outpost_deck_and_hologrid_textures() -> None:
    w = h = 256
    deck_alb = bytearray(w * h * 4)
    deck_mr = bytearray(w * h * 4)
    deck_hgt = [0.5] * (w * h)
    holo_rgba = bytearray(w * h * 4)

    for y in range(h):
        for x in range(w):
            idx = y * w + x
            off = idx * 4

            # --- OutpostDeck PBR (4x4 modular floor tiles + hazard border + diamond tread) ---
            tx, ty = x & 63, y & 63
            tile_edge = min(tx, 63 - tx, ty, 63 - ty)
            hazard_band = y < 18 or y >= (h - 18)
            conduit_slot = (118 <= x <= 138) and (tx % 8 < 5)
            tread = ((tx % 8 == 3 and (ty % 8 in (2, 3, 4))) or (ty % 8 == 7 and (tx % 8 in (6, 7, 0))))
            grain = (((x * 97 + y * 53) ^ (y * 13)) & 11) - 5

            if tile_edge < 2:
                deck_hgt[idx] = 0.10
                r, g, b = 28, 34, 44
                ao, rough, metal = 105, 225, 90
            elif hazard_band:
                diag = ((x + y) // 10) & 1
                deck_hgt[idx] = 0.58 if tile_edge >= 4 else 0.35
                if diag == 0:
                    r, g, b = 224 + grain, 164 + grain, 34
                else:
                    r, g, b = 36 + grain, 40 + grain, 48
                ao, rough, metal = 238, 148, 42
            elif conduit_slot:
                deck_hgt[idx] = 0.22
                r, g, b = 42, 68, 92
                ao, rough, metal = 145, 180, 150
            else:
                deck_hgt[idx] = (0.78 if tread else 0.56) if tile_edge >= 5 else 0.38
                base = (108 if tread else 92) + grain
                r = int(clamp(base, 0, 255))
                g = int(clamp(base + 10, 0, 255))
                b = int(clamp(base + 24, 0, 255))
                ao = 246 if tile_edge >= 5 else 190
                rough = 96 if tread else 128
                metal = 214 if tread else 192

            deck_alb[off : off + 4] = bytes((int(clamp(r, 0, 255)), int(clamp(g, 0, 255)), int(clamp(b, 0, 255)), 255))
            deck_mr[off : off + 4] = bytes((ao, rough, metal, 255))

            # --- HoloGrid RGBA8 (translucent cyan energy bridge & shield hex/grid) ---
            gx = min(x & 31, 32 - (x & 31))
            gy = min(y & 31, 32 - (y & 31))
            rail = x < 10 or x >= (w - 10)
            major_line = gx <= 1 or gy <= 1
            sub_line = (x & 15) == 0 or (y & 15) == 0
            scan = 0.80 + 0.20 * math.sin(y * 0.45)

            if rail:
                hr, hg, hb, ha = 165, 248, 255, 245
            elif major_line:
                hr, hg, hb, ha = int(75 * scan), int(236 * scan), 255, 225
            elif sub_line:
                hr, hg, hb, ha = int(38 * scan), int(188 * scan), 245, 168
            else:
                pulse = 0.5 + 0.5 * math.cos((x * 0.098) + (y * 0.098))
                hr = int(16 + 24 * pulse)
                hg = int(125 + 55 * pulse)
                hb = int(195 + 50 * pulse)
                ha = int(96 + 42 * pulse)
            holo_rgba[off : off + 4] = bytes((hr, hg, hb, ha))

    deck_nrm = normals_from_heightfield(w, h, deck_hgt, strength=3.5)
    write_png_with_import("textures/OutpostDeck_Albedo.png", w, h, bytes(deck_alb), srgb=True)
    write_png_with_import("textures/OutpostDeck_Normal.png", w, h, deck_nrm, srgb=False)
    write_png_with_import("textures/OutpostDeck_MR.png", w, h, bytes(deck_mr), srgb=False)
    write_png_with_import("textures/HoloGrid.png", w, h, bytes(holo_rgba), srgb=True)


# ============================================================================
# 5. Materials (.amat) & Custom Shader Graph (graphs/PulseShield.agraph)
# ============================================================================
def format_amat(
    rel_path: str,
    name: str,
    albedo: Tuple[float, float, float, float],
    metallic: float,
    roughness: float,
    emissive: Tuple[float, float, float, float],
    base_tex: str = "",
    normal_tex: str = "",
    mr_tex: str = "",
    emissive_tex: str = "",
    shader_graph: str = "",
    shader_params: Optional[Dict[str, Tuple[float, float, float, float]]] = None,
    double_sided: bool = False,
    alpha_blend: bool = False,
    unlit: bool = False,
) -> str:
    guid = make_guid(rel_path)
    lines = [
        f'@aero-material guid={guid} version=1 name="{name}"',
        f"albedo={albedo[0]:.4f},{albedo[1]:.4f},{albedo[2]:.4f},{albedo[3]:.4f}",
        f"metallic={metallic:.4f}",
        f"roughness={roughness:.4f}",
        f"emissive={emissive[0]:.4f},{emissive[1]:.4f},{emissive[2]:.4f},{emissive[3]:.4f}",
    ]
    if base_tex:
        lines.append(f'base_color_tex="{base_tex}"')
    if normal_tex:
        lines.append(f'normal_tex="{normal_tex}"')
    if mr_tex:
        lines.append(f'metallic_roughness_tex="{mr_tex}"')
    if emissive_tex:
        lines.append(f'emissive_tex="{emissive_tex}"')
    if shader_graph:
        lines.append(f'custom_shader_graph="{shader_graph}"')
    if shader_params:
        for k, v in shader_params.items():
            lines.append(f"shader_param.{k}={v[0]:.4f},{v[1]:.4f},{v[2]:.4f},{v[3]:.4f}")
    lines.append(f"double_sided={'true' if double_sided else 'false'}")
    lines.append(f"alpha_blend={'true' if alpha_blend else 'false'}")
    lines.append(f"unlit={'true' if unlit else 'false'}")
    return "\n".join(lines) + "\n"


def generate_materials_and_shader_graph() -> None:
    sg_rel = "graphs/PulseShield.agraph"
    sg_guid = make_guid(sg_rel)
    pulse_shield_agraph = (
        f'@aero-graph guid={sg_guid} domain="shader" material="PulseShield"\n\n'
        'shader_node id="UvGrid" op=0 val=1.0000,1.0000,0.0000,0.0000\n'
        'shader_node id="TimeWave" op=1 val=1.0000,0.0000,0.0000,0.0000\n'
        'shader_node id="CoreColor" op=2 val=0.1000,0.7800,0.9800,1.0000\n'
        'shader_node id="RimColor" op=2 val=0.4500,0.9800,1.0000,1.0000\n'
        'shader_node id="PulseRate" op=3 val=2.4000,0.0000,0.0000,0.0000\n'
        'shader_node id="FresnelPower" op=7 val=3.2000,0.0000,0.0000,0.0000\n'
        'shader_node id="ShieldRoughness" op=3 val=0.1400,0.0000,0.0000,0.0000\n'
        'shader_node id="PulsePhase" op=4 val=1.0000,1.0000,1.0000,1.0000 inA="TimeWave" inB="PulseRate"\n'
        'shader_node id="RimBoost" op=4 val=1.0000,1.0000,1.0000,1.0000 inA="RimColor" inB="FresnelPower"\n'
        'shader_node id="ShieldBlend" op=6 val=1.0000,1.0000,1.0000,1.0000 inA="CoreColor" inB="RimColor" inT="FresnelPower"\n'
        'shader_node id="ShieldSurface" op=5 val=1.0000,1.0000,1.0000,1.0000 inA="ShieldBlend" inB="RimBoost"\n'
        'shader_node id="MasterOut" op=8 val=1.0000,1.0000,1.0000,1.0000 inA="ShieldSurface" inB="ShieldRoughness"\n\n'
        '# @node-pos id="UvGrid" pos=40.0,60.0\n'
        '# @node-pos id="TimeWave" pos=40.0,160.0\n'
        '# @node-pos id="CoreColor" pos=40.0,260.0\n'
        '# @node-pos id="RimColor" pos=40.0,360.0\n'
        '# @node-pos id="PulseRate" pos=40.0,460.0\n'
        '# @node-pos id="FresnelPower" pos=40.0,560.0\n'
        '# @node-pos id="ShieldRoughness" pos=580.0,420.0\n'
        '# @node-pos id="PulsePhase" pos=300.0,140.0\n'
        '# @node-pos id="RimBoost" pos=300.0,420.0\n'
        '# @node-pos id="ShieldBlend" pos=300.0,280.0\n'
        '# @node-pos id="ShieldSurface" pos=580.0,260.0\n'
        '# @node-pos id="MasterOut" pos=840.0,300.0\n'
    )
    write_text_deterministic(OUTPOST_ROOT / sg_rel, pulse_shield_agraph)

    materials = {
        "materials/VanguardArmor.amat": format_amat(
            "materials/VanguardArmor.amat",
            name="VanguardArmor",
            albedo=(0.90, 0.95, 1.00, 1.00),
            metallic=0.85,
            roughness=0.32,
            emissive=(0.24, 0.94, 1.00, 1.00),
            base_tex="textures/Vanguard_Albedo.png",
            normal_tex="textures/Vanguard_Normal.png",
            mr_tex="textures/Vanguard_MR.png",
            emissive_tex="textures/Vanguard_Emissive.png",
        ),
        "materials/OutpostDeckPBR.amat": format_amat(
            "materials/OutpostDeckPBR.amat",
            name="OutpostDeckPBR",
            albedo=(0.82, 0.86, 0.92, 1.00),
            metallic=0.72,
            roughness=0.48,
            emissive=(0.00, 0.00, 0.00, 1.00),
            base_tex="textures/OutpostDeck_Albedo.png",
            normal_tex="textures/OutpostDeck_Normal.png",
            mr_tex="textures/OutpostDeck_MR.png",
        ),
        "materials/SentinelChassis.amat": format_amat(
            "materials/SentinelChassis.amat",
            name="SentinelChassis",
            albedo=(0.84, 0.86, 0.92, 1.00),
            metallic=0.88,
            roughness=0.30,
            emissive=(1.00, 0.34, 0.12, 1.00),
            base_tex="textures/Sentinel_Albedo.png",
            normal_tex="textures/Vanguard_Normal.png",
            mr_tex="textures/Vanguard_MR.png",
            emissive_tex="textures/Sentinel_Emissive.png",
        ),
        "materials/EnergyBridgeGlow.amat": format_amat(
            "materials/EnergyBridgeGlow.amat",
            name="EnergyBridgeGlow",
            albedo=(0.14, 0.88, 1.00, 0.78),
            metallic=0.15,
            roughness=0.16,
            emissive=(0.20, 0.92, 1.00, 1.00),
            base_tex="textures/HoloGrid.png",
            emissive_tex="textures/HoloGrid.png",
            double_sided=True,
            alpha_blend=True,
        ),
        "materials/StarfallCoreShield.amat": format_amat(
            "materials/StarfallCoreShield.amat",
            name="StarfallCoreShield",
            albedo=(0.18, 0.90, 1.00, 0.88),
            metallic=0.35,
            roughness=0.14,
            emissive=(0.24, 0.96, 1.00, 1.00),
            base_tex="textures/HoloGrid.png",
            emissive_tex="textures/HoloGrid.png",
            shader_graph="graphs/PulseShield.agraph",
            shader_params={
                "CoreColor": (0.10, 0.78, 0.98, 1.00),
                "RimColor": (0.45, 0.98, 1.00, 1.00),
                "PulseRate": (2.40, 0.00, 0.00, 1.00),
                "FresnelPower": (3.20, 0.00, 0.00, 1.00),
            },
            double_sided=True,
            alpha_blend=True,
        ),
    }

    for rel, txt in materials.items():
        write_text_deterministic(OUTPOST_ROOT / rel, txt)


# ============================================================================
# 6. Spatial 16-bit RIFF/WAVE PCM Audio Clips (audio/*.wav + .wav.import)
# ============================================================================
def pack_wav_pcm16_mono(sample_rate: int, samples_norm: Sequence[float]) -> bytes:
    pcm = bytearray()
    for s in samples_norm:
        iv = int(round(clamp(s, -1.0, 1.0) * 32767.0))
        pcm.extend(struct.pack("<h", iv))
    if len(pcm) & 1:
        pcm.append(0)
    data_size = len(pcm)
    byte_rate = sample_rate * 2
    riff_size = 36 + data_size
    header = struct.pack(
        "<4sI4s4sIHHIIHH4sI",
        b"RIFF",
        riff_size,
        b"WAVE",
        b"fmt ",
        16,
        1,  # PCM
        1,  # Mono (ideal for 3D spatial attenuation/panning)
        sample_rate,
        byte_rate,
        2,  # blockAlign
        16,  # bitsPerSample
        b"data",
        data_size,
    )
    return header + bytes(pcm)


def write_wav_with_import(rel_wav_path: str, sample_rate: int, samples_norm: Sequence[float]) -> None:
    abs_wav = OUTPOST_ROOT / rel_wav_path
    write_bytes_deterministic(abs_wav, pack_wav_pcm16_mono(sample_rate, samples_norm))
    guid = make_guid(rel_wav_path)
    sidecar = (
        "@aero-import version=1\n"
        f"guid={guid}\n"
        "importer=audio_clip\n"
    )
    write_text_deterministic(Path(str(abs_wav) + ".import"), sidecar)


def det_noise(i: int) -> float:
    h = (i * 1103515245 + 12345) & 0x7FFFFFFF
    h = ((h >> 13) ^ h) * 1274126177 & 0x7FFFFFFF
    return (h / 1073741823.5) - 1.0


def generate_spatial_audio_clips() -> None:
    sr = 22050

    # 1. PulseShot.wav (~0.38s): Crisp sci-fi plasma rifle burst + secondary plasma echo
    n = int(sr * 0.38)
    s_pulse: List[float] = []
    phase = 0.0
    for i in range(n):
        t = i / sr
        freq = 190.0 + 1320.0 * math.exp(-t * 22.0)
        phase += 2.0 * math.pi * freq / sr
        main_env = math.exp(-t * 11.5) * min(1.0, t / 0.003)
        echo_env = 0.48 * math.exp(-((t - 0.135) ** 2) / 0.0018) + 0.22 * math.exp(-((t - 0.255) ** 2) / 0.0022)
        env = main_env + echo_env
        sig = (
            0.58 * math.sin(phase)
            + 0.27 * math.sin(phase * 2.03)
            + 0.15 * math.sin(2.0 * math.pi * 92.0 * t)
            + 0.22 * det_noise(i) * math.exp(-t * 36.0)
        )
        s_pulse.append(0.95 * env * sig)
    write_wav_with_import("audio/PulseShot.wav", sr, s_pulse)

    # 2. BladeSlash3D.wav (~0.42s): Plasma sword arc whoosh + crystalline harmonic ring
    n = int(sr * 0.42)
    s_slash: List[float] = []
    phase = 0.0
    for i in range(n):
        t = i / sr
        arc = math.sin(math.pi * clamp(t / 0.26, 0.0, 1.0)) ** 1.4
        tail = 0.32 * math.exp(-max(0.0, t - 0.12) * 8.0)
        freq = 280.0 + 640.0 * arc
        phase += 2.0 * math.pi * freq / sr
        air = det_noise(i * 3 + 7) * (0.45 * arc)
        hum = 0.52 * math.sin(phase) + 0.28 * math.sin(phase * 1.5) + 0.20 * math.sin(2.0 * math.pi * 1180.0 * t) * tail
        s_slash.append(0.92 * (arc * (0.55 * hum + air) + tail * hum))
    write_wav_with_import("audio/BladeSlash3D.wav", sr, s_slash)

    # 3. CrateImpact.wav (~0.46s): Heavy metallic gravity crate thud + secondary clank bounce
    n = int(sr * 0.46)
    s_crate: List[float] = []
    for i in range(n):
        t = i / sr
        hit1 = math.exp(-t * 16.0) * min(1.0, t / 0.002)
        hit2 = (0.52 * math.exp(-(t - 0.15) * 20.0) * min(1.0, (t - 0.15) / 0.003)) if t >= 0.15 else 0.0
        thud = 0.56 * math.sin(2.0 * math.pi * 86.0 * t) + 0.28 * math.sin(2.0 * math.pi * 214.0 * t)
        clank = 0.30 * math.sin(2.0 * math.pi * 488.0 * t) + 0.18 * det_noise(i + 99) * math.exp(-t * 45.0)
        s_crate.append(0.95 * (hit1 * (thud + clank) + hit2 * (0.7 * thud + 1.1 * clank)))
    write_wav_with_import("audio/CrateImpact.wav", sr, s_crate)

    # 4. GateUnlock.wav (~0.78s): Magnetic latch release + rising 3-note sci-fi chime (C5-E5-G5)
    n = int(sr * 0.78)
    s_gate: List[float] = []
    notes = [(0.02, 523.25), (0.17, 659.25), (0.32, 783.99)]
    for i in range(n):
        t = i / sr
        val = 0.28 * math.sin(2.0 * math.pi * (160.0 - 60.0 * t) * t) * math.exp(-t * 9.0)
        for t0, fn in notes:
            if t >= t0:
                dt = t - t0
                env = math.exp(-dt * 9.5) * min(1.0, dt / 0.006)
                val += 0.72 * env * (0.68 * math.sin(2.0 * math.pi * fn * dt) + 0.32 * math.sin(2.0 * math.pi * fn * 2.0 * dt))
        s_gate.append(clamp(val, -0.96, 0.96))
    write_wav_with_import("audio/GateUnlock.wav", sr, s_gate)

    # 5. SentinelAlert.wav (~0.62s): Urgent dual-pulse tactical lock-on klaxon
    n = int(sr * 0.62)
    s_alert: List[float] = []
    phase = 0.0
    for i in range(n):
        t = i / sr
        if t < 0.24:
            lt = t / 0.24
            env = math.sin(math.pi * lt) ** 0.65
            freq = 720.0 + 380.0 * lt
        elif 0.30 <= t < 0.56:
            lt = (t - 0.30) / 0.26
            env = math.sin(math.pi * lt) ** 0.65
            freq = 840.0 + 440.0 * lt
        else:
            env = 0.02
            freq = 620.0
        phase += 2.0 * math.pi * freq / sr
        tone = 0.62 * math.sin(phase) + 0.26 * math.sin(phase * 2.0) + 0.12 * math.sin(phase * 3.0)
        s_alert.append(0.94 * env * tone)
    write_wav_with_import("audio/SentinelAlert.wav", sr, s_alert)

    # 6. OutpostVictory.wav (~1.35s): Triumphant 4-note sci-fi synth fanfare (C5 -> E5 -> G5 -> C6)
    n = int(sr * 1.35)
    s_vic: List[float] = []
    fanfare = [(0.00, 523.25, 0.18), (0.18, 659.25, 0.18), (0.36, 783.99, 0.20), (0.56, 1046.50, 0.32)]
    for i in range(n):
        t = i / sr
        val = 0.0
        for t0, fn, dur in fanfare:
            if t >= t0:
                dt = t - t0
                att = min(1.0, dt / 0.010)
                dec = math.exp(-max(0.0, dt - dur * 0.35) * 7.2)
                env = att * dec
                shimmer = 1.0 + 0.004 * math.sin(2.0 * math.pi * 6.0 * dt)
                val += 0.62 * env * (
                    0.58 * math.sin(2.0 * math.pi * fn * dt)
                    + 0.26 * math.sin(2.0 * math.pi * fn * shimmer * 2.0 * dt)
                    + 0.16 * math.sin(2.0 * math.pi * fn * 0.5 * dt)
                )
        s_vic.append(clamp(val, -0.96, 0.96))
    write_wav_with_import("audio/OutpostVictory.wav", sr, s_vic)


# ============================================================================
# 7. Strict Engine-Parity Self-Verification Suite
# ============================================================================
def verify_glb(rel_path: str, expected_joints: Sequence[str], expected_anims: Sequence[str]) -> Tuple[int, int]:
    data = (OUTPOST_ROOT / rel_path).read_bytes()
    assert len(data) >= 28, f"{rel_path}: truncated GLB"
    magic, version, total_len = struct.unpack_from("<III", data, 0)
    assert magic == 0x46546C67 and version == 2 and total_len == len(data), f"{rel_path}: bad GLB header"

    j_len, j_type = struct.unpack_from("<II", data, 12)
    assert j_type == 0x4E4F534A and (j_len % 4 == 0), f"{rel_path}: unaligned JSON chunk"
    b_off = 20 + j_len
    b_len, b_type = struct.unpack_from("<II", data, b_off)
    assert b_type == 0x004E4942 and (b_len % 4 == 0) and (b_off + 8 + b_len == len(data)), f"{rel_path}: unaligned BIN chunk"

    doc = json.loads(data[20 : 20 + j_len].decode("utf-8"))
    for bv in doc["bufferViews"]:
        assert bv["byteOffset"] % 4 == 0, f"{rel_path}: bufferView not 4-byte aligned"
        assert bv["byteOffset"] + bv["byteLength"] <= b_len, f"{rel_path}: bufferView overrun"

    node_names = [n.get("name", "") for n in doc.get("nodes", [])]
    for jn in expected_joints:
        assert jn in node_names, f"{rel_path}: missing required skeleton joint '{jn}' in {node_names}"

    anim_names = [a.get("name", "") for a in doc.get("animations", [])]
    assert list(anim_names) == list(expected_anims), f"{rel_path}: anims {anim_names} != {expected_anims}"

    if expected_joints:
        assert len(doc.get("skins", [])) == 1, f"{rel_path}: missing skins[0]"
        prim = doc["meshes"][0]["primitives"][0]["attributes"]
        for req_attr in ("POSITION", "NORMAL", "TEXCOORD_0", "JOINTS_0", "WEIGHTS_0"):
            assert req_attr in prim, f"{rel_path}: missing {req_attr}"

    # Verify .import sidecar
    imp_txt = Path(str(OUTPOST_ROOT / rel_path) + ".import").read_text(encoding="utf-8")
    assert "@aero-import version=1" in imp_txt and "scale=1.0" in imp_txt, f"{rel_path}.import invalid"

    v_cnt = sum(doc["accessors"][p["attributes"]["POSITION"]]["count"] for m in doc["meshes"] for p in m["primitives"])
    t_cnt = sum(doc["accessors"][p["indices"]]["count"] // 3 for m in doc["meshes"] for p in m["primitives"])
    assert v_cnt > 0 and t_cnt > 0
    return v_cnt, t_cnt


def verify_png(rel_path: str) -> Tuple[int, int]:
    data = (OUTPOST_ROOT / rel_path).read_bytes()
    assert data[:8] == b"\x89PNG\r\n\x1a\n", f"{rel_path}: bad PNG signature"
    off = 8
    saw_ihdr = saw_idat = saw_iend = False
    idat_buf = bytearray()
    w = h = 0
    while off < len(data):
        length = struct.unpack_from(">I", data, off)[0]
        ctype = data[off + 4 : off + 8]
        cdata = data[off + 8 : off + 8 + length]
        crc_read = struct.unpack_from(">I", data, off + 8 + length)[0]
        crc_calc = zlib.crc32(ctype + cdata) & 0xFFFFFFFF
        assert crc_read == crc_calc, f"{rel_path}: PNG CRC mismatch in {ctype!r}"
        if ctype == b"IHDR":
            w, h, bd, ct, _, _, _ = struct.unpack(">IIBBBBB", cdata)
            assert bd == 8 and ct == 6, f"{rel_path}: expected RGBA8"
            saw_ihdr = True
        elif ctype == b"IDAT":
            idat_buf.extend(cdata)
            saw_idat = True
        elif ctype == b"IEND":
            saw_iend = True
        off += 12 + length
    assert saw_ihdr and saw_idat and saw_iend and off == len(data)
    raw = zlib.decompress(bytes(idat_buf))
    assert len(raw) == h * (1 + w * 4), f"{rel_path}: decompressed scanline length mismatch"
    imp_txt = Path(str(OUTPOST_ROOT / rel_path) + ".import").read_text(encoding="utf-8")
    assert "@aero-import version=1" in imp_txt and "importer=texture2d" in imp_txt
    return w, h


def verify_wav(rel_path: str) -> Tuple[int, float, float]:
    data = (OUTPOST_ROOT / rel_path).read_bytes()
    assert data[:4] == b"RIFF" and data[8:12] == b"WAVE", f"{rel_path}: bad RIFF/WAVE"
    fmt_tag, ch, sr, _, _, bits = struct.unpack_from("<HHIIHH", data, 20)
    assert fmt_tag == 1 and ch == 1 and bits == 16 and sr == 22050
    assert data[36:40] == b"data"
    dlen = struct.unpack_from("<I", data, 40)[0]
    assert 44 + dlen <= len(data) and dlen >= 4096
    frames = dlen // 2
    # Compute 64-bin normalized peaks matching StudioWorkbenchSession::InspectAsset
    peaks: List[float] = []
    for b in range(64):
        f0 = (b * frames) // 64
        f1 = max(f0 + 1, ((b + 1) * frames) // 64)
        pk = 0.0
        for f in range(f0, f1):
            sv = struct.unpack_from("<h", data, 44 + f * 2)[0]
            amp = abs(sv / 32768.0)
            if amp > pk:
                pk = amp
        peaks.append(pk)
    spread = max(peaks) - min(peaks)
    assert spread > 0.55, f"{rel_path}: flat audio envelope (spread={spread:.3f})"
    imp_txt = Path(str(OUTPOST_ROOT / rel_path) + ".import").read_text(encoding="utf-8")
    assert "@aero-import version=1" in imp_txt and "importer=audio_clip" in imp_txt
    return frames, frames / sr, spread


def verify_materials_and_graph() -> None:
    sg_txt = (OUTPOST_ROOT / "graphs/PulseShield.agraph").read_text(encoding="utf-8")
    assert sg_txt.startswith("@aero-graph guid=") and 'domain="shader"' in sg_txt
    declared_ids = set()
    node_count = 0
    for line in sg_txt.splitlines():
        line = line.strip()
        if line.startswith("shader_node "):
            node_count += 1
            id_val = line.split('id="')[1].split('"')[0]
            for pin in ("inA=", "inB=", "inT="):
                if pin in line:
                    ref = line.split(pin + '"')[1].split('"')[0]
                    assert ref in declared_ids, f"Topological order error: {id_val} references {ref} before declaration"
            declared_ids.add(id_val)
    assert node_count >= 8

    for m_rel in (
        "materials/VanguardArmor.amat",
        "materials/OutpostDeckPBR.amat",
        "materials/SentinelChassis.amat",
        "materials/EnergyBridgeGlow.amat",
        "materials/StarfallCoreShield.amat",
    ):
        txt = (OUTPOST_ROOT / m_rel).read_text(encoding="utf-8")
        assert txt.startswith("@aero-material guid=") and "albedo=" in txt and "metallic=" in txt and "roughness=" in txt
        for line in txt.splitlines():
            for tex_key in ("base_color_tex=", "normal_tex=", "metallic_roughness_tex=", "emissive_tex=", "custom_shader_graph="):
                if line.startswith(tex_key):
                    target_rel = line.split('"', 1)[1].rsplit('"', 1)[0]
                    assert (OUTPOST_ROOT / target_rel).is_file(), f"{m_rel}: missing referenced asset {target_rel}"


def main() -> int:
    write_glb_with_import("meshes/VanguardHero.glb", build_vanguard_hero_glb(), scale=1.0)
    write_glb_with_import("meshes/SentinelBot.glb", build_sentinel_bot_glb(), scale=1.0)
    write_glb_with_import("meshes/PulseBlade.glb", build_pulse_blade_glb(), scale=1.0)
    write_glb_with_import("meshes/OutpostPillar.glb", build_outpost_pillar_glb(), scale=1.0)
    write_glb_with_import("meshes/ForceGateFrame.glb", build_force_gate_frame_glb(), scale=1.0)
    write_glb_with_import("meshes/GravityCrate.glb", build_gravity_crate_glb(), scale=1.0)
    write_glb_with_import("meshes/StarfallCore.glb", build_starfall_core_glb(), scale=1.0)

    generate_vanguard_and_sentinel_textures()
    generate_outpost_deck_and_hologrid_textures()
    generate_materials_and_shader_graph()
    generate_spatial_audio_clips()

    # Run full verification pass
    mesh_checks = [
        ("meshes/VanguardHero.glb", ["Root", "Pelvis", "Spine", "Chest", "Head", "Arm_L", "Hand_L", "Arm_R", "Hand_R", "Leg_L", "Leg_R"], ["Idle", "Run", "Jump", "Slash", "Shoot"]),
        ("meshes/SentinelBot.glb", ["Core", "TurretHead", "Thruster_L", "Thruster_R", "Muzzle"], ["Patrol", "Chase", "Stunned"]),
        ("meshes/PulseBlade.glb", [], []),
        ("meshes/OutpostPillar.glb", [], []),
        ("meshes/ForceGateFrame.glb", [], []),
        ("meshes/GravityCrate.glb", [], []),
        ("meshes/StarfallCore.glb", [], []),
    ]
    for rel, joints, anims in mesh_checks:
        vc, tc = verify_glb(rel, joints, anims)
        print(f"[OK] {rel}: {vc} verts, {tc} tris, joints={len(joints)}, clips={anims}")

    for tex in (
        "textures/Vanguard_Albedo.png",
        "textures/Vanguard_Normal.png",
        "textures/Vanguard_MR.png",
        "textures/Vanguard_Emissive.png",
        "textures/OutpostDeck_Albedo.png",
        "textures/OutpostDeck_Normal.png",
        "textures/OutpostDeck_MR.png",
        "textures/Sentinel_Albedo.png",
        "textures/Sentinel_Emissive.png",
        "textures/HoloGrid.png",
    ):
        tw, th = verify_png(tex)
        print(f"[OK] {tex}: {tw}x{th} RGBA8 + .import")

    verify_materials_and_graph()
    print("[OK] materials/*.amat (5) & graphs/PulseShield.agraph verified")

    for wav in (
        "audio/PulseShot.wav",
        "audio/BladeSlash3D.wav",
        "audio/CrateImpact.wav",
        "audio/GateUnlock.wav",
        "audio/SentinelAlert.wav",
        "audio/OutpostVictory.wav",
    ):
        frames, dur, spread = verify_wav(wav)
        print(f"[OK] {wav}: {frames} frames ({dur:.2f}s), 64-bin peak spread={spread:.3f}")

    print("ALL 3D SENTINEL OUTPOST TECH-ART ASSETS GENERATED & VERIFIED.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
