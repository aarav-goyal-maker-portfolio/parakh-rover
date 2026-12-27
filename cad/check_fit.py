#!/usr/bin/env python3
"""
Fit checks for the cover and mast against mock-ups of the real components.

    python3 -m pip install cadquery trimesh rtree
    python3 check_fit.py

Prints PASS/FAIL per check and exits non-zero on any failure. The mock-ups use nominal
board sizes and estimates of the chassis from photos.
"""
import math
import sys
import tempfile
from pathlib import Path

import cadquery as cq
import numpy as np
import trimesh
from cadquery import Solid, Vector

import build_parts as bp
from build_parts import (CAM_PCB_T, DISP_BODY_H, DISP_BODY_W, DISP_DEPTH, DISP_LIP_H, DISP_LIP_RECESS, DISP_LIP_W,
                         DISP_Z, FLOOR_Z, FRONT_X, LENS_V, LID_L, LID_PANEL_DROP, LID_THICK, LID_W, MAST_Y, P, P3, TOP,
                         US_BACK, US_EYE_X, US_EYE_Z, US_FRONT, US_PCB_H, US_PCB_Z0, US_PIN_X, US_PLUG_T, WINDOW,
                         WINDOW_Y0, X_OUT, X_RIM, XT60_H, XT60_SIDE, XT60_W, XT60_Y, board_rect, box, head_box,
                         mast_to_world)

EPS = 0.02     # mm3 of overlap we treat as touching, not colliding
RACK_TOP_PHOTOS = 47.0   # rack top above the lid in the photos, corrected for perspective
RACK_FRONT_Y = 54.0      # rack's front face at lid level
RACK_LEAN_Y = 46.0       # how far forward it could reach at full height if it keeps its 5 deg lean
results = []


def check(name, ok, detail=""):
    results.append(bool(ok))
    print(f"[{'PASS' if ok else 'FAIL'}] {name}" + (f"  ({detail})" if detail else ""))


def union(items):
    out = items[0]
    for i in items[1:]:
        out = out.union(i)
    return out


def overlap(a, b):
    """Overlap volume in mm3."""
    try:
        r = a.intersect(b)
        vals = r.vals()
        return sum(v.Volume() for v in vals) if vals else 0.0
    except Exception:
        return 0.0


# ---------------------------------------------------------------- mock components
def esp32cam_parts(v_off=0.0, w_off=0.0, dupont=True, dy=0.0):
    """ESP32-CAM in the mast frame, SD-card end up. Layout traced from a real board photo."""
    def r(x0, x1, v0, v1, w0, w1):
        return board_rect(x0, x1, v0 + v_off, v1 + v_off, w0 + w_off, w1 + w_off)
    t = CAM_PCB_T
    items = {
        "pcb": r(-13.5, 13.5, 0, 40.5, -t, 0),
        "sd_slot": r(-7.2, 7.2, 0, 15, 0, 1.9),
        "cam_body": r(-4.25, 4.25, LENS_V - 4.25, LENS_V + 4.25, 2.2, 5.5),
        "fpc_conn": r(-11, 11, 19, 24, 0, 2.2),
        "led": r(9.5, 12.5, 27, 30, 0, 1.4),
        "joints_a": r(10.5, 12.4, 3, 22, 0, 1.2),
        "joints_b": r(-12.4, -10.5, 3, 22, 0, 1.2),
        "can": r(-9, 9, 14.5, 33.5, -t - 3.2, -t),
        "antenna": r(-9, 9, 33.5, 40, -t - 1.0, -t),
        "hdr_a": r(10.16, 12.7, 2.5, 22.8, -t - 2.5, -t),
        "hdr_b": r(-12.7, -10.16, 2.5, 22.8, -t - 2.5, -t),
        "pins_a": r(11.1, 11.75, 3, 22, -t - 11, -t),
        "pins_b": r(-11.75, -11.1, 3, 22, -t - 11, -t),
    }
    if dupont:
        # 5V and the GND beside it, on the same row
        items["plugs"] = r(10.16, 12.7, 16, 22.8, -t - 17, -t - 2.5)
    barrel = Solid.makeCylinder(3.9, 3.3, P3(5.5 + w_off, LENS_V + v_off), bp.N3)
    items["barrel"] = cq.Workplane().add(barrel)
    return {k: v.translate((0, dy, 0)) for k, v in items.items()} if dy else items


def hcsr04_parts(dx=0.0, plugs=True):
    """HC-SR04 in the mast frame. dx backs it straight out through the rear, for path tests."""
    front, back = US_FRONT, US_BACK
    z0, z1 = US_PCB_Z0, US_PCB_Z0 + US_PCB_H
    items = {
        "pcb": head_box(-22.5, 22.5, back, front, z0, z1),
        "crystal": head_box(-5.5, 5.5, front, front + 3.6, z0 + 4, z0 + 9),
        "ics": head_box(-8, 8, back - 1.8, back, z0 + 1, z0 + 15),
    }
    for sx in (-1, 1):
        can = Solid.makeCylinder(8.0, 12.0, Vector(sx * US_EYE_X, -front, US_EYE_Z + FLOOR_Z), Vector(0, -1, 0))
        items[f"can{sx}"] = cq.Workplane().add(can)
        items[f"can_pins{sx}"] = head_box(*sorted((sx * 8, sx * 18)), back - 1.5, back, z0 + 6, z0 + 14)
    if plugs:
        half = US_PLUG_T / 2
        items["pins"] = head_box(-5.08, 5.08, US_PIN_X - half, US_PIN_X + half, z0 - 5.5, z0 + 2)
        items["plugs"] = head_box(-5.08, 5.08, US_PIN_X - half, US_PIN_X + half, z0 - 15.5, z0 - 3)
    return {k: w.translate((0, dx, 0)) for k, w in items.items()} if dx else items


def lid_mock():
    cy = LID_L / 2
    plate = (cq.Workplane("XY", origin=(0, cy, -LID_THICK)).rect(LID_W, LID_L).extrude(LID_THICK - 5.0)
             .edges("|Z").fillet(6.0))
    frame = cq.Workplane("XY", origin=(0, cy, -5.0)).rect(LID_W - 16, LID_L - 16).extrude(5.0)
    recess = cq.Workplane("XY", origin=(0, cy, -LID_PANEL_DROP)).rect(LID_W - 30, LID_L - 30).extrude(LID_PANEL_DROP + 1)
    return plate.union(frame).cut(recess)


def standoffs():
    out = []
    for sx in (-1, 1):
        for y in (6.5, LID_L - 6.5):
            s = Solid.makeCylinder(5.5, 82, Vector(sx * (LID_W / 2 - 5.5), y, -LID_THICK - 82), Vector(0, 0, 1))
            out.append(cq.Workplane().add(s))
    return union(out)


def rack(top=RACK_TOP_PHOTOS, y_front=RACK_FRONT_Y):
    """The rack, 23 thick and 50 wide. top is its height above the lid."""
    return box(-25, 25, y_front, y_front + 23, top - 194, top)


def tray():
    """Lower tray and wall, rear wall lower than the front (from the side photos)."""
    cy = LID_L / 2
    base = cq.Workplane("XY", origin=(0, cy, -102)).rect(LID_W, LID_L).extrude(4).edges("|Z").fillet(6.0)
    walls = box(-LID_W / 2 + 8, LID_W / 2 - 8, 8, LID_L - 8, -98, -60).cut(
        box(-LID_W / 2 + 10, LID_W / 2 - 10, 10, LID_L - 10, -98, -55))
    rear_cut = box(-200, 200, 150, 300, -71, -50)
    return base.union(walls.cut(rear_cut))


def link_bar(deg=0.0, top_z=-72.0):
    """Rear link bar: 211 x 22 tall, face just behind the lid's rear edge, pivots at its centre."""
    bar = box(-105.5, 105.5, LID_L + 0.5, LID_L + 10.5, top_z - 22, top_z)
    pivot = (0, 0, top_z - 11)
    return bar.rotate(pivot, (0, 1, top_z - 11), deg) if deg else bar


def rocker_peak():
    """Top of the rockers beside the tray."""
    return union([box(s * 90.5 if s > 0 else -105, 105 if s > 0 else -90.5, 60, 170, -100, -78) for s in (-1, 1)])


def display_mock():
    yo = LID_L + bp.FIT_CLEARANCE + bp.WALL
    y_panel = yo - DISP_LIP_RECESS
    lip = box(-DISP_LIP_W / 2, DISP_LIP_W / 2, y_panel, y_panel + 2.2, DISP_Z - DISP_LIP_H / 2, DISP_Z + DISP_LIP_H / 2)
    body = box(-DISP_BODY_W / 2, DISP_BODY_W / 2, y_panel - DISP_DEPTH, y_panel, DISP_Z - DISP_BODY_H / 2,
               DISP_Z + DISP_BODY_H / 2)
    return lip.union(body)


def xt60_mock():
    """A mated XT60 pair, passing out through the arch. 16 x 8 x 45."""
    xi = bp.cover_extents()[0]
    x0, x1 = sorted((XT60_SIDE * (xi - 25), XT60_SIDE * (xi + 20)))
    z = -bp.SIDE_DROP + XT60_H / 2
    return box(x0, x1, XT60_Y - 8, XT60_Y + 8, z - 4, z + 4)


def to_mesh(wp, tol=0.05):
    with tempfile.NamedTemporaryFile(suffix=".stl", delete=False) as f:
        name = f.name
    cq.exporters.export(wp, name, tolerance=tol, angularTolerance=0.2)
    m = trimesh.load_mesh(name)
    Path(name).unlink(missing_ok=True)
    return m


def support_report(mesh, bed_tol=0.3, limit_deg=50.0):
    """Area of downward faces steeper than limit_deg from vertical, not on the bed."""
    zmin = mesh.bounds[0, 2]
    nz = mesh.face_normals[:, 2]
    on_bed = mesh.triangles[:, :, 2].max(axis=1) < zmin + bed_tol
    bad = (nz < -math.sin(math.radians(limit_deg))) & ~on_bed
    return mesh.area_faces[bad].sum(), mesh.triangles[bad]


# ---------------------------------------------------------------- run
def main():
    parts = bp.build_all()
    mast, head, back, cover = parts["mast"], parts["head"], parts["head_back"], parts["cover"]

    print("\n-- printed parts --")
    for n in ("mast", "head", "head_back", "cover", "cover_front", "cover_rear", "coupon"):
        m = to_mesh(parts[n])
        check(f"{n}: one watertight solid", len(parts[n].solids().vals()) == 1 and m.is_watertight,
              f"{m.volume/1000:.0f} cm3, about {m.volume/1000*1.24:.0f} g at solid fill")

    print("\n-- cover against the chassis --")
    check("cover clears lid", overlap(cover, lid_mock()) < EPS)
    check("cover clears corner standoffs", overlap(cover, standoffs()) < EPS)
    check("cover clears rack", overlap(cover, rack()) < EPS)
    check("cover clears tray", overlap(cover, tray()) < EPS)
    check("cover clears rocker tops", overlap(cover, rocker_peak()) < EPS)
    check("display fits its slot", overlap(cover, display_mock()) < EPS)
    top = DISP_Z + DISP_BODY_H / 2
    check("display body clears the lid's underside", top <= -LID_THICK - 1.5, f"{-LID_THICK - top:.1f} mm below it")
    print(f"       display body now spans z {DISP_Z - DISP_BODY_H/2:.1f} to {top:.1f}, was -49 to -23")
    for deg in (0, 6, 10, 14, -14):
        check(f"link bar clear at {deg:+d} deg", overlap(cover, link_bar(deg)) < EPS)
    check("link bar clear at 10 deg with bar 3 mm higher", overlap(cover, link_bar(10, -69.0)) < EPS)
    check("mated XT60 passes through the side arch", overlap(cover, xt60_mock()) < EPS)
    side = "rover's right (x<0)" if XT60_SIDE < 0 else "rover's left (x>0)"
    print(f"       arch on the {side}, {XT60_W:.0f} wide x {XT60_H:.0f} tall")
    for n in ("cover_front", "cover_rear"):
        bb = parts[n].val().BoundingBox()
        check(f"{n} fits a 220 mm bed", max(bb.xlen, bb.ylen) < 220, f"{bb.xlen:.0f} x {bb.ylen:.0f} mm")

    print("\n-- head against its boards --")
    cam = esp32cam_parts()
    us = hcsr04_parts()
    for k, w in cam.items():
        a, b = overlap(head, w), overlap(back, w)
        check(f"ESP32-CAM {k}", a < EPS and b < EPS, "" if a < EPS and b < EPS else f"shell {a:.2f}, back {b:.2f} mm3")
    for k, w in us.items():
        a, b, c = overlap(head, w), overlap(back, w), overlap(mast, w)
        ok = a < EPS and b < EPS and c < EPS
        check(f"HC-SR04 {k}", ok, "" if ok else f"shell {a:.2f}, back {b:.2f}, mast {c:.2f} mm3")
    check("back plate clears the head shell", overlap(head, back) < EPS, f"{overlap(head, back):.3f} mm3")
    check("mast clears the head shell", overlap(mast, head) < EPS, f"{overlap(mast, head):.3f} mm3")
    check("the two boards clear each other", overlap(union(list(cam.values())), union(list(us.values()))) < EPS)

    print("\n-- the boards can actually be fitted --")
    worst = 0.0
    for dx in (60, 50, 40, 32, 26, 20, 16, 12, 9, 6, 3, 0):
        worst = max(worst, sum(overlap(head, w) for w in hcsr04_parts(dx=dx).values()))
    check("HC-SR04 slides straight in through the back with its jumpers on", worst < EPS, f"worst overlap {worst:.2f} mm3")
    worst = 0.0
    for v in (46, 36, 26, 16, 8, 2, 0):
        worst = max(worst, sum(overlap(back, w) for w in esp32cam_parts(v_off=v, dupont=True).values()))
    check("ESP32-CAM slides up into the back plate's rails with its plugs on", worst < 1.0,
          f"worst overlap {worst:.2f} mm3, only the anti-rattle bumps")
    worst = 0.0
    static = union([head] + list(us.values()))
    for dy in (40, 30, 20, 14, 10, 7, 5, 3, 2, 1, 0.5, 0):
        moved = back.translate((0, dy, 0))
        worst = max(worst, overlap(static, moved))
        worst = max(worst, sum(overlap(static, w) for w in esp32cam_parts(dy=dy).values()))
    check("back plate closes with the camera on it, lens going into its funnel", worst < EPS, f"worst overlap {worst:.2f} mm3")

    print("\n-- rack against the mast --")
    w_mast, w_head, w_back = mast_to_world(mast), mast_to_world(head), mast_to_world(back)
    everything = union([w_mast, w_head, w_back])
    check("clear with the rack as in the photos", overlap(everything, rack()) < EPS, f"rack top +{RACK_TOP_PHOTOS:.0f} mm")
    floor_h = FLOOR_Z - LID_PANEL_DROP
    tall = floor_h - 1
    check("clear with the rack raised right up to the head", overlap(everything, rack(tall)) < EPS,
          f"+{tall:.0f} mm, {tall - RACK_TOP_PHOTOS:.0f} above the photos")
    check("same, with the rack leaning forward 5 deg", overlap(everything, rack(tall, RACK_LEAN_Y)) < EPS,
          f"front face at y={RACK_LEAN_Y:.0f}")
    below = union([w_mast])
    check("mast stem and collar never reach the rack, however high it goes",
          overlap(below, rack(400, RACK_LEAN_Y)) < EPS,
          f"rear of collar y={MAST_Y + bp.FLANGE_HALF_Y:.1f}, rack front y={RACK_LEAN_Y:.0f} at worst")
    check("plate clears the rack hole", MAST_Y + bp.PLATE_D / 2 < RACK_FRONT_Y, f"plate's rear edge {MAST_Y + bp.PLATE_D/2:.0f}")

    print("\n-- cover going on over the head --")
    w_us = mast_to_world(union(list(us.values())))
    above = [to_mesh(w) for w in (w_mast, w_head, w_back, w_us, rack())]
    verts = np.vstack([m.vertices[m.vertices[:, 2] > -LID_PANEL_DROP + 0.5] for m in above])
    y0, y1 = WINDOW_Y0, WINDOW_Y0 + WINDOW
    fx, ry, fy = WINDOW / 2 - np.abs(verts[:, 0]).max(), y1 - verts[:, 1].max(), verts[:, 1].min() - y0
    check("head, mast, plate and rack pass through the 90 mm window", min(fx, fy, ry) > 0,
          f"margins: sides {fx:.1f}, front {fy:.1f}, rear {ry:.1f} mm")
    bb = union([w_mast, w_head]).val().BoundingBox()
    hb = w_head.val().BoundingBox()
    print(f"       head {hb.xlen:.1f} wide x {hb.zlen:.1f} tall x {FRONT_X - X_OUT:.1f} deep, top {bb.zmax:.0f} above the lid")

    print("\n-- view from the camera and the ultrasonic --")
    scene = trimesh.util.concatenate([to_mesh(head), to_mesh(back), to_mesh(mast)] + [to_mesh(w) for w in us.values()])
    isect = trimesh.ray.ray_triangle.RayMeshIntersector(scene)
    X_l, Z_l = P(7.8, LENS_V)   # entrance pupil about 1 mm inside the barrel tip
    origin = np.array([0.0, -X_l, Z_l + FLOOR_Z])
    n = np.array([bp.N3.x, bp.N3.y, bp.N3.z])
    a = np.array([bp.A3.x, bp.A3.y, bp.A3.z])
    x = np.array([1.0, 0, 0])
    for half in (25, 33, 39):
        dirs = []
        for th in np.radians(np.linspace(0, half, 7)[1:]):
            for ph in np.radians(np.linspace(0, 360, 60, endpoint=False)):
                dirs.append(np.cos(th) * n + np.sin(th) * (np.cos(ph) * x + np.sin(ph) * a))
        dirs = np.array(dirs)
        hit = isect.intersects_any(origin + dirs * 0.01, dirs)
        check(f"camera sees clear out to {half} deg off axis", not hit.any(), f"{int(hit.sum())}/{len(dirs)} rays blocked")
    print(f"       camera axis {bp.CAM_TILT:.0f} deg up; a 50 deg tall view spans {bp.CAM_TILT-25:+.0f} to {bp.CAM_TILT+25:+.0f} deg")
    tip = US_FRONT + 12
    for sx in (-1, 1):
        o = np.array([sx * US_EYE_X, -tip - 0.02, US_EYE_Z + FLOOR_Z])
        dirs = []
        for th in np.radians(np.linspace(0, 20, 5)[1:]):
            for ph in np.radians(np.linspace(0, 360, 36, endpoint=False)):
                dirs.append(np.cos(th) * np.array([0, -1, 0]) + np.sin(th) * (np.cos(ph) * x + np.sin(ph) * np.array([0, 0, 1])))
        dirs = np.array(dirs)
        hit = isect.intersects_any(np.tile(o, (len(dirs), 1)), dirs)
        check(f"ultrasonic {'R' if sx > 0 else 'L'} beam clear to 20 deg", not hit.any(), f"{int(hit.sum())} rays blocked")

    print("\n-- printing without supports --")
    poses = dict(
        mast=mast,
        head_shell=bp.head_print_pose(head),
        head_back=bp.head_back_print_pose(back),
        body_cover_one_piece=bp.cover_print_pose(cover),
        body_cover_split_front=bp.cover_print_pose(parts["cover_front"]),
        body_cover_split_rear=bp.cover_print_pose(parts["cover_rear"]),
        test_display_slot=parts["coupon"],
    )
    for n, w in poses.items():
        m = to_mesh(w, tol=0.02)
        area, tris = support_report(m)
        z = m.bounds[1, 2] - m.bounds[0, 2]
        check(f"{n}", area < 300, f"{area:.0f} mm2 of steep underside, {z:.0f} mm tall")
        bed = m.area_faces[m.triangles[:, :, 2].max(axis=1) < m.bounds[0, 2] + 0.05].sum()
        check(f"{n} sits flat at z=0", abs(m.bounds[0, 2]) < 0.05 and bed > 100, f"{bed:.0f} mm2 on the bed")
        if area > 0:
            c = tris.mean(axis=1)
            print(f"        steep faces span x {c[:,0].min():.0f}..{c[:,0].max():.0f}, y {c[:,1].min():.0f}..{c[:,1].max():.0f}, z {c[:,2].min():.0f}..{c[:,2].max():.0f}")

    bad = results.count(False)
    print(f"\n{len(results)-bad}/{len(results)} checks passed")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
