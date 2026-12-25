"""Capture our own visible window and verify all client pixels and frame geometry."""
import json
import re
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
stage = ["attach", "rename", "black + resize", "reactivate", "inactive", "activate + icon"]
probe = ROOT / "obj/frame-x64.exe"
original = Path(sys.argv[1]) / "SkinH_VC.dll" if len(sys.argv) > 1 else None
candidate = ROOT / "bin/x64/Release/SkinH_VC.dll"


def capture(lib, key, mode):
    host = ROOT / "obj/frame-Win32.exe" if "Win32" in lib.parts else probe
    args = [host, lib, key]
    if mode:
        args.append(mode)
    if original and lib != original:
        args.append("--bold")
    out = subprocess.check_output(args, cwd=ROOT, timeout=30, text=True)
    print(key, out, sep="\n")
    lines = out.strip().splitlines()
    geometry = [line for line in lines if re.match(r"\d ", line)]
    assert len(geometry) == len(stage)
    assert len({line.split("style=")[1] for line in geometry}) == 1
    first, second = (50, 46) if mode == "menu" else (25, 26)
    assert f"client (4,{first})" in geometry[0] and "region=3" in geometry[0]
    assert f"client (4,{second})" in geometry[2] and "region=2" in geometry[2]
    assert geometry[0].split(") ")[1].split(" ")[0] == lines[0].split("client ")[1].split(" region")[0].replace(" ", "")
    assert f"after client 496 x {176 - second} " in lines[-1]
    return geometry, lines


def read(key, index):
    data = (ROOT / f"obj/{key}-{index}.bmp").read_bytes()
    width, height = struct.unpack_from("<ii", data, 18)
    assert len(data) == 54 + 4 * width * height
    buf = memoryview(data)[54:].cast("I")
    return width, height, [p & 0xffffff for p in buf]


def check(suffix):
    if original:
        oldgeo, oldlog = capture(original, "old" + suffix, suffix)
    geometry, log = capture(candidate, "new" + suffix, suffix)
    geo32, _ = capture(ROOT / "bin/Win32/Release/SkinH_VC.dll", "x86" + suffix, suffix)
    assert geometry == geo32
    if original:
        assert geometry == oldgeo
        assert [s for s in log if s.startswith("switch ")] == [s for s in oldlog if s.startswith("switch ")]
    results = []
    for index, name in enumerate(stage):
        w, h, new = read("new" + suffix, index)
        xw, xh, x86 = read("x86" + suffix, index)
        assert (xw, xh) == (w, h) and x86 == new, (suffix, name, "Win32/x64 pixel mismatch")
        top = 25 if index < 2 else 26
        if suffix == "menu":
            top += 25 if index < 2 else 20
        bad = sum(p != 0xdaeacd for y in range(4, h-top) for p in new[y*w+4:(y+1)*w-4])
        row = dict(stage=name, geometry=geometry[index], unexpected_client_pixels=bad)
        assert bad == 0, (name, bad, "client overpaint")
        if original:
            ow, oh, old = read("old" + suffix, index)
            assert (w, h) == (ow, oh)
            diffs = [(i % w, h - i // w - 1) for i, (a, b) in enumerate(zip(old, new)) if a != b]
            # The original places its own small glyph just left of the system buttons.
            bounds = (w - 86, 3, w - 70, 19) if index < 2 else (w - 97, 5, w - 81, 21)
            x0, y0, x1, y1 = bounds
            other = [(x,y) for x,y in diffs if not (x0 <= x < x1 and y0 <= y < y1)]
            row.update(total_rgb_differences=len(diffs), vendor_glyph_rect=bounds,
                       outside_glyph_differences=len(other), below_caption_differences=sum(y >= top for _, y in diffs))
            assert not other, (name, len(other), other[:15])
        results.append(row)
    return dict(states=results, detach=log[-1], reference_detach=oldlog[-1] if original else None)


report = {"platforms": ["x64", "Win32"], "resizable": check(""), "fixed": check("fixed"), "menu": check("menu")}
report["title_font"] = "SkinSharp bold (explicit)" if original else "Windows default"
report_path = ROOT / ("docs/frame-comparison.json" if original else "obj/frame-smoke.json")
report_path.write_text(json.dumps(report, indent=2), encoding="utf8")
print("PASS: visible frame, 18 states")
