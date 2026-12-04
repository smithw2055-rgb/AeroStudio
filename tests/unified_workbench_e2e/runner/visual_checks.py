from __future__ import annotations

import math
import struct
from pathlib import Path
from typing import Any


def read_bmp_rgba(path: Path) -> tuple[int, int, bytes]:
    raw = path.read_bytes()
    if len(raw) < 54 or raw[0:2] != b"BM":
        raise ValueError(f"Not a valid BMP file: {path}")

    pixel_offset = struct.unpack_from("<I", raw, 10)[0]
    dib_size = struct.unpack_from("<I", raw, 14)[0]
    if dib_size < 40 or len(raw) < 14 + dib_size:
        raise ValueError(f"Unsupported BMP DIB header size ({dib_size}): {path}")

    width, height_signed = struct.unpack_from("<ii", raw, 18)
    planes, bpp, compression = struct.unpack_from("<HHI", raw, 26)
    if width <= 0 or height_signed == 0 or planes != 1:
        raise ValueError(f"Invalid BMP geometry ({width}x{height_signed}): {path}")
    if compression != 0 or bpp not in (24, 32):
        raise ValueError(f"Unsupported BMP format (bpp={bpp}, comp={compression}): {path}")

    top_down = height_signed < 0
    height = abs(height_signed)
    bytes_per_px = bpp // 8
    row_stride = ((width * bytes_per_px + 3) // 4) * 4
    needed = pixel_offset + row_stride * height
    if len(raw) < needed:
        raise ValueError(f"Truncated BMP pixel data ({len(raw)} < {needed}): {path}")

    rgba = bytearray(width * height * 4)
    for y in range(height):
        src_y = y if top_down else (height - 1 - y)
        row_start = pixel_offset + src_y * row_stride
        dst_row = y * width * 4
        if bpp == 32:
            for x in range(width):
                si = row_start + x * 4
                di = dst_row + x * 4
                rgba[di + 0] = raw[si + 2]
                rgba[di + 1] = raw[si + 1]
                rgba[di + 2] = raw[si + 0]
                rgba[di + 3] = raw[si + 3]
        else:
            for x in range(width):
                si = row_start + x * 3
                di = dst_row + x * 4
                rgba[di + 0] = raw[si + 2]
                rgba[di + 1] = raw[si + 1]
                rgba[di + 2] = raw[si + 0]
                rgba[di + 3] = 255
    return width, height, bytes(rgba)


def _resolve_region(width: int, height: int, region: dict[str, Any] | None) -> tuple[int, int, int, int]:
    if width <= 0 or height <= 0:
        return 0, 0, 0, 0
    if not region:
        return 0, 0, width, height
    if "nx" in region or "ny" in region or "nw" in region or "nh" in region:
        x0 = max(0, min(width - 1, int(round(float(region.get("nx", 0.0)) * width))))
        y0 = max(0, min(height - 1, int(round(float(region.get("ny", 0.0)) * height))))
        rw = max(1, int(round(float(region.get("nw", 1.0)) * width)))
        rh = max(1, int(round(float(region.get("nh", 1.0)) * height)))
        x1 = max(x0 + 1, min(width, x0 + rw))
        y1 = max(y0 + 1, min(height, y0 + rh))
        return x0, y0, x1, y1
    x0 = max(0, min(width - 1, int(region.get("x", 0))))
    y0 = max(0, min(height - 1, int(region.get("y", 0))))
    rw = max(1, int(region.get("width", region.get("w", width - x0))))
    rh = max(1, int(region.get("height", region.get("h", height - y0))))
    x1 = max(x0 + 1, min(width, x0 + rw))
    y1 = max(y0 + 1, min(height, y0 + rh))
    return x0, y0, x1, y1


def _region_stats(
    rgba: bytes, width: int, x0: int, y0: int, x1: int, y1: int
) -> dict[str, Any]:
    total_pixels = max(0, (x1 - x0) * (y1 - y0))
    count = 0
    non_black = 0
    luma_sum = 0.0
    luma_sq_sum = 0.0
    sampled_colors: set[int] = set()

    for y in range(y0, y1):
        row_base = y * width * 4
        for x in range(x0, x1):
            idx = row_base + x * 4
            r = rgba[idx + 0]
            g = rgba[idx + 1]
            b = rgba[idx + 2]
            count += 1
            if r > 2 or g > 2 or b > 2:
                non_black += 1
            luma = (0.2126 * r + 0.7152 * g + 0.0722 * b) / 255.0
            luma_sum += luma
            luma_sq_sum += luma * luma
            if (total_pixels <= 64 or (count - 1) % 17 == 0) and len(sampled_colors) < 512:
                sampled_colors.add((r << 16) | (g << 8) | b)

    mean_luma = luma_sum / count if count > 0 else 0.0
    var = max(0.0, (luma_sq_sum / count - mean_luma * mean_luma)) if count > 0 else 0.0
    return {
        "count": count,
        "non_black_ratio": (non_black / count) if count > 0 else 0.0,
        "mean_luma": mean_luma,
        "luma_stddev": math.sqrt(var),
        "unique_colors": len(sampled_colors),
    }


def evaluate_bmp_visual_check(path: Path, checks: list[dict[str, Any]]) -> list[str]:
    failures: list[str] = []
    if not path.is_file():
        return [f"bmp_visual_check failed: BMP not found '{path}'"]

    file_size = path.stat().st_size
    try:
        width, height, rgba = read_bmp_rgba(path)
    except Exception as exc:
        return [f"bmp_visual_check failed to decode '{path}': {exc}"]

    for cidx, chk in enumerate(checks):
        kind = chk.get("kind") or chk.get("type")
        region = chk.get("region")
        x0, y0, x1, y1 = _resolve_region(width, height, region)

        if kind == "bmp_min_size":
            min_bytes = int(chk.get("min_bytes", 0))
            min_w = int(chk.get("min_width", 1))
            min_h = int(chk.get("min_height", 1))
            if file_size < min_bytes:
                failures.append(f"bmp_min_size[{cidx}]: file size {file_size} < {min_bytes}")
            if width < min_w or height < min_h:
                failures.append(f"bmp_min_size[{cidx}]: dimensions {width}x{height} < {min_w}x{min_h}")

        elif kind == "bmp_non_blank":
            st = _region_stats(rgba, width, x0, y0, x1, y1)
            min_ratio = float(chk.get("min_non_black_ratio", 0.05))
            min_colors = int(chk.get("min_unique_colors", 2))
            min_std = float(chk.get("min_stddev", 0.0))
            if st["non_black_ratio"] < min_ratio:
                failures.append(
                    f"bmp_non_blank[{cidx}]: non_black_ratio {st['non_black_ratio']:.4f} < {min_ratio}"
                )
            if st["unique_colors"] < min_colors:
                failures.append(
                    f"bmp_non_blank[{cidx}]: unique_colors {st['unique_colors']} < {min_colors}"
                )
            if st["luma_stddev"] < min_std:
                failures.append(
                    f"bmp_non_blank[{cidx}]: luma_stddev {st['luma_stddev']:.4f} < {min_std}"
                )

        elif kind == "bmp_region_luma":
            st = _region_stats(rgba, width, x0, y0, x1, y1)
            if "min_luma" in chk and st["mean_luma"] < float(chk["min_luma"]):
                failures.append(
                    f"bmp_region_luma[{cidx}]: mean_luma {st['mean_luma']:.4f} < {chk['min_luma']}"
                )
            if "max_luma" in chk and st["mean_luma"] > float(chk["max_luma"]):
                failures.append(
                    f"bmp_region_luma[{cidx}]: mean_luma {st['mean_luma']:.4f} > {chk['max_luma']}"
                )
            if "min_stddev" in chk and st["luma_stddev"] < float(chk["min_stddev"]):
                failures.append(
                    f"bmp_region_luma[{cidx}]: luma_stddev {st['luma_stddev']:.4f} < {chk['min_stddev']}"
                )

        elif kind == "bmp_region_color_presence":
            rgb = chk.get("target_rgb") or chk.get("rgb") or [255, 255, 255]
            tr, tg, tb = int(rgb[0]), int(rgb[1]), int(rgb[2])
            tol = int(chk.get("tolerance", 40))
            min_ratio = float(chk.get("min_ratio", 0.001))
            matched = 0
            total = 0
            for y in range(y0, y1):
                row_base = y * width * 4
                for x in range(x0, x1):
                    idx = row_base + x * 4
                    total += 1
                    if (
                        abs(rgba[idx + 0] - tr) <= tol
                        and abs(rgba[idx + 1] - tg) <= tol
                        and abs(rgba[idx + 2] - tb) <= tol
                    ):
                        matched += 1
            ratio = (matched / total) if total > 0 else 0.0
            if ratio < min_ratio:
                failures.append(
                    f"bmp_region_color_presence[{cidx}]: ratio {ratio:.5f} < {min_ratio} for RGB({tr},{tg},{tb})"
                )
        else:
            failures.append(f"bmp_visual_check[{cidx}]: unknown check kind '{kind}'")

    return failures


def evaluate_bmp_diff(path_a: Path, path_b: Path, spec: dict[str, Any]) -> list[str]:
    if not path_a.is_file():
        return [f"bmp_diff failed: missing '{path_a}'"]
    if not path_b.is_file():
        return [f"bmp_diff failed: missing '{path_b}'"]

    try:
        wa, ha, rgba_a = read_bmp_rgba(path_a)
        wb, hb, rgba_b = read_bmp_rgba(path_b)
    except Exception as exc:
        return [f"bmp_diff decode failed: {exc}"]

    if (wa, ha) != (wb, hb):
        return [f"bmp_diff dimension mismatch: {wa}x{ha} vs {wb}x{hb}"]

    x0, y0, x1, y1 = _resolve_region(wa, ha, spec.get("region"))
    px_thresh = int(spec.get("channel_threshold", 4))
    total = 0
    changed = 0
    diff_sum = 0.0

    for y in range(y0, y1):
        row_base = y * wa * 4
        for x in range(x0, x1):
            idx = row_base + x * 4
            dr = abs(rgba_a[idx + 0] - rgba_b[idx + 0])
            dg = abs(rgba_a[idx + 1] - rgba_b[idx + 1])
            db = abs(rgba_a[idx + 2] - rgba_b[idx + 2])
            max_d = max(dr, dg, db)
            total += 1
            if max_d > px_thresh:
                changed += 1
            diff_sum += (dr + dg + db) / (3.0 * 255.0)

    mean_diff = (diff_sum / total) if total > 0 else 0.0
    changed_ratio = (changed / total) if total > 0 else 0.0

    failures: list[str] = []
    if "min_diff" in spec and mean_diff < float(spec["min_diff"]):
        failures.append(f"bmp_diff: mean_diff {mean_diff:.5f} < min_diff {spec['min_diff']}")
    if "max_diff" in spec and mean_diff > float(spec["max_diff"]):
        failures.append(f"bmp_diff: mean_diff {mean_diff:.5f} > max_diff {spec['max_diff']}")
    if "min_changed_ratio" in spec and changed_ratio < float(spec["min_changed_ratio"]):
        failures.append(
            f"bmp_diff: changed_ratio {changed_ratio:.5f} < min_changed_ratio {spec['min_changed_ratio']}"
        )
    if "max_changed_ratio" in spec and changed_ratio > float(spec["max_changed_ratio"]):
        failures.append(
            f"bmp_diff: changed_ratio {changed_ratio:.5f} > max_changed_ratio {spec['max_changed_ratio']}"
        )
    return failures
