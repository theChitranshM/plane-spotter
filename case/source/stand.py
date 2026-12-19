"""Plane spotter stand, Gift 5/24. Parametric, manifold3d.

Run:  python stand.py   -> STLs, two .3mf plates (one per colour), assembled STLs and self-checks in ./out/

Three parts:
  body   blue  a hollow triangle seen from the side, printed lying on its side. the screen leans back TILT degrees
  bezel  red   the front frame. the board presses into its back, then the two slide into the body from the open end
  dish   red   a little radar dish that presses into the top

Coordinates: x along the screen (left to right looking at it), y back, z up. z = 0 is the desk. mm.
Every number that describes the bought board is tagged:
  [DS]  Waveshare's published drawing / wiki for the ESP32-C6-LCD-1.47
  [EST] ESTIMATE, not measured on his unit. The bezel is the small part that carries these, so a bad guess is a 5 minute reprint
"""
import json, math, os, sys, zipfile
import numpy as np
import trimesh
from manifold3d import Manifold as M, CrossSection as CS

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "out")
os.makedirs(os.path.join(OUT, "assembled"), exist_ok=True)

# ---------- the board ----------
PCB_L, PCB_W = 36.37, 20.32     # [DS] board outline, USB-C end included in L
STACK = 4.6                     # [EST] back of the PCB to the front of the glass
BACK_PARTS = 2.4                # [EST] tallest part on the back (the C6 module / buttons)
VIEW_L, VIEW_W = 33.2, 17.9     # [EST] lit area of the 1.47" 172 x 320 panel, plus a little margin
VIEW_DX = -0.6                  # [EST] lit area centre, along L, from the board centre (towards the end without USB)

# ---------- the stand ----------
TILT = 27.0       # screen leans back this far from vertical (the packet asks 25 to 30)
C = 0.3           # clearance on every sliding fit
WALL = 1.8        # outline walls of the body
FRAME = 3.2       # bezel frame around the board, top and bottom
FACE = 1.4        # bezel thickness in front of the glass
LIP = 1.3         # how far the body's lips reach over the bezel's edge
LIP_T = 1.4
END = 1.6         # closed end wall
DISH_PEG = 3.0

W = END + C + PCB_L + C         # the USB end is the open end, flush with the board
BZ_T = STACK + FACE             # bezel thickness
BZ_H = PCB_W + 2 * C + 2 * FRAME

s = np.array([math.sin(math.radians(TILT)), math.cos(math.radians(TILT))])     # up the screen, in (y, z)
nv = np.array([-s[1], s[0]])                                                     # out of the screen, front and up
U0, U1 = -WALL - C, BZ_H + C + WALL                                              # seat runs from U0 to U1
A = np.array([0.0, 0.0]) - U0 * s + np.array([0.0, WALL + 1.2])                  # bottom of the bezel channel


def P(u, n): return A + u * s + n * nv


def poly(pts):
    pts = [tuple(map(float, p)) for p in pts]
    a = sum(x0 * y1 - x1 * y0 for (x0, y0), (x1, y1) in zip(pts, pts[1:] + pts[:1]))
    return CS([pts if a > 0 else pts[::-1]])


def stroke(p0, p1, w):
    p0, p1 = np.asarray(p0, float), np.asarray(p1, float)
    d = (p1 - p0) / np.linalg.norm(p1 - p0); n = np.array([-d[1], d[0]]) * w / 2
    return poly([p0 - n, p1 - n, p1 + n, p0 + n])


def quad_un(u0, u1, n0, n1): return poly([P(u0, n0), P(u1, n0), P(u1, n1), P(u0, n1)])


def extrude_x(cs, x0, x1):
    """cs is drawn in (y, z). Returns a solid from x0 to x1."""
    m = cs.extrude(x1 - x0)                         # along local z
    m = M.transform(m, [[0, 0, 1, x0], [1, 0, 0, 0], [0, 1, 0, 0]])
    return m


def box(x0, x1, y0, y1, z0, z1): return M.cube((x1 - x0, y1 - y0, z1 - z0)).translate((x0, y0, z0))


# ---------- profile of the body ----------
TS = 1.8                                       # seat plate
n_lip0 = BZ_T + C                              # lips start just in front of the bezel
seat = quad_un(U0, U1, -TS, 0)
low = quad_un(U0, -C, 0, n_lip0 + LIP_T) + quad_un(U0, LIP - C, n_lip0, n_lip0 + LIP_T)
high = quad_un(BZ_H + C, U1, 0, n_lip0 + LIP_T) + quad_un(BZ_H + C - LIP, U1, n_lip0, n_lip0 + LIP_T)

top_back = P(U1, -TS)                          # top of the seat, back face
bot_back = P(U0, -TS)
foot_back = np.array([top_back[0] + 6.0, WALL / 2])
foot_front = np.array([P(U0, n_lip0 + LIP_T)[0] - 1.0, WALL / 2])
base = stroke(foot_front, foot_back, WALL)
strut = stroke(top_back + np.array([0, -0.4]), foot_back + np.array([0, 0.4]), WALL)
toe = stroke(bot_back + np.array([0.5, 0.6]), np.array([bot_back[0] + 0.5, WALL / 2]), WALL) if bot_back[1] > WALL else CS()
cap_pad = poly([top_back + np.array([-1.5, 0]), top_back + np.array([6.2, 0]), top_back + np.array([6.2, 4.2]), P(U1, n_lip0 + LIP_T)])  # flat top for the dish
profile = seat + low + high + base + strut + toe + cap_pad   # a triangle: rigid with no infill to speak of

body = extrude_x(profile, 0, W) + extrude_x(profile.hull(), 0, END)

# light and button window through the seat, behind the board (the RGB led and BOOT are on the back) [EST positions]
win = quad_un(FRAME + 2.0, BZ_H - FRAME - 2.0, -TS - 1, 1)
body = body - extrude_x(win, END + 2.0, W + 1.0)   # open at the usb end so the board's back parts slide through
# a vent slot in the end wall so the led glow shows from the side too
body = body - extrude_x(quad_un(FRAME + 3.0, BZ_H - FRAME - 3.0, -TS + 0.6, BZ_T - 1.0), -1, END + 0.01)

# square hole for the dish peg, straight down into the top pad
hx, hy = W / 2, top_back[0] + 3.0
pad_top = top_back[1] + 4.2
body = body - box(hx - (DISH_PEG + 0.25) / 2, hx + (DISH_PEG + 0.25) / 2, hy - (DISH_PEG + 0.25) / 2, hy + (DISH_PEG + 0.25) / 2, pad_top - 4.0, pad_top + 1)

# ---------- bezel (built flat, face down, then placed) ----------
# local: x along W, v along the slope (0 at its bottom edge), t through it (0 = back, BZ_T = front)
bz = box(0, W - END - C, 0, BZ_H, 0, BZ_T)
pocket = box(-1, PCB_L + C, FRAME, FRAME + PCB_W + 2 * C, -1, STACK + C)        # board drops in from the back, open at the usb end
vc = (PCB_L + C) / 2 - 1 + VIEW_DX + C
window = box(vc - VIEW_L / 2, vc + VIEW_L / 2, BZ_H / 2 - VIEW_W / 2, BZ_H / 2 + VIEW_W / 2, -1, BZ_T + 1)
grip = box(PCB_L + C - 0.01, W, FRAME + 3, FRAME + PCB_W + 2 * C - 3, -1, STACK + C)   # room for the usb plug body
bezel_local = bz - pocket - window - grip
# small radar ticks on the frame, top edge: three notches 0.6 mm deep. they read as a 'scope' on camera
for k in range(5):
    x = W * (0.2 + 0.15 * k)
    bezel_local = bezel_local - box(x - 0.4, x + 0.4, BZ_H - 1.6, BZ_H + 1, BZ_T - 0.6, BZ_T + 1)

# ---------- dish ----------
def dish_local():
    peg = box(-DISH_PEG / 2, DISH_PEG / 2, -DISH_PEG / 2, DISH_PEG / 2, 0, 4.0)
    stem = M.cylinder(3.2, 2.0, 2.0, 48).translate((0, 0, 4.0))
    outer = M.cylinder(5.0, 2.6, 8.5, 96).translate((0, 0, 7.0))          # 45 degree flare: no supports
    inner = M.cylinder(5.0, 1.4, 7.3, 96).translate((0, 0, 8.21))
    feed = M.cylinder(4.2, 0.7, 0.5, 24).translate((0, 0, 8.2))
    return peg + stem + (outer - inner) + feed


dish = dish_local()

# ---------- assemble ----------
def place_bezel(m):
    R = np.array([[1, 0, 0], [0, s[0], nv[0]], [0, s[1], nv[1]]])       # local x,v,t -> world x,y,z
    o = np.array([END + C, *A])
    return M.transform(m, np.column_stack([R, o]).tolist())


bezel = place_bezel(bezel_local)
board = place_bezel(box(0, PCB_L, FRAME + C, FRAME + C + PCB_W, 0, STACK) + box(3, PCB_L - 6, FRAME + C + 2, FRAME + C + PCB_W - 2, -BACK_PARTS, 0.01))
dish_asm = dish.translate((hx, hy, pad_top - 3.9))   # stem stands 0.1 mm proud of the sloped pad
parts = {"body": body, "bezel": bezel, "dish": dish_asm}

ok = True


def check(cond, what):
    global ok
    print(("ok    " if cond else "FAIL  ") + what)
    ok = ok and bool(cond)


def tm(m):
    g = m.to_mesh()
    t = trimesh.Trimesh(np.asarray(g.vert_properties)[:, :3], np.asarray(g.tri_verts)); t.merge_vertices(); return t


for a, b in (("body", "bezel"), ("body", "dish"), ("bezel", "dish")):
    check((parts[a] ^ parts[b]).volume() < 1e-3, f"{a} and {b} don't overlap")
check((board ^ body).volume() < 1e-3, "the board (with its back parts) clears the body")
check((board ^ bezel).volume() < 1e-3, "the board sits in the bezel pocket without touching")
# slide path: sweep the bezel+board out the open end. Nothing of the body may be in the way
lane = body - box(-5, END + 0.01, -50, 50, -5, 80)             # the end wall is the stop, it's meant to be in the way
for dx in np.linspace(0.05, W + 1, 40):
    if ((bezel + board).translate((dx, 0, 0)) ^ lane).volume() > 1e-3:
        check(False, f"bezel slides out the open end (blocked at {dx:.1f} mm)"); break
else:
    check(True, "bezel and board slide in from the open end with nothing in the way")
lipped = bezel.translate((0, *(nv * (C + 0.6))))               # push the bezel straight out of the screen: the lips must stop it
check((lipped ^ body).volume() > 1, "the lips hold the bezel in (it can't fall out the front)")
wb = (body.bounding_box()[0], body.bounding_box()[3])
check(wb[0] > -0.01 and wb[1] < W + 0.01, "body is no wider than the board plus its end wall")
bb = body.bounding_box()
cg = tm(body + bezel + board).center_mass
check(bb[1] + 2 < cg[1] < bb[4] - 2, "centre of mass sits over the foot (it won't tip)")

# ---------- print layouts ----------
def on_bed(m):
    b = m.bounding_box()
    return m.translate((-b[0], -b[1], -b[2]))


body_print = on_bed(M.transform(body, [[0, 1, 0, 0], [0, 0, 1, 0], [1, 0, 0, 0]]))     # lying on its closed end: x up, no overhangs
bezel_print = on_bed(bezel_local.rotate((180, 0, 0)))                                 # face down
dish_print = on_bed(dish)
prints = {"plane-spotter_body_blue": body_print, "plane-spotter_bezel_red": bezel_print, "plane-spotter_dish_red": dish_print}
for n, p in prints.items():
    t = tm(p); t.export(os.path.join(OUT, n + ".stl"))
    check(t.is_watertight and len(p.decompose()) == 1, f"[{len(p.decompose())} pieces, watertight={t.is_watertight}] " + f"{n} is one watertight piece  {np.round(t.extents, 1)}  {p.volume() / 1000:.1f} cm3 solid")
for n, p in parts.items():
    tm(p).export(os.path.join(OUT, "assembled", n + ".stl"))
tm(board).export(os.path.join(OUT, "assembled", "board_standin.stl"))

GAP, ROD = 64.0, 24.0   # K2 by-object profile: 64 mm between objects, only the last may be taller than 24 mm


def plate(path, items, col):
    names = sorted(items, key=lambda k: tm(items[k]).extents[2])
    assert all(tm(items[k]).extents[2] < ROD for k in names[:-1]), "more than one tall part on a plate"
    objs, build, cfg, x = [], [], [], 40.0
    for i, n in enumerate(names, 1):
        t = tm(items[n])
        vs = "".join(f'<vertex x="{a:.3f}" y="{b:.3f}" z="{c:.3f}"/>' for a, b, c in t.vertices)
        ts = "".join(f'<triangle v1="{a}" v2="{b}" v3="{c}"/>' for a, b, c in t.faces)
        objs.append(f'<object id="{i}" type="model" name="{n}"><mesh><vertices>{vs}</vertices><triangles>{ts}</triangles></mesh></object>')
        build.append(f'<item objectid="{i}" transform="1 0 0 0 1 0 0 0 1 {x:.2f} 100 0"/>')
        cfg.append(f'<object id="{i}"><metadata key="name" value="{n}"/><metadata key="extruder" value="1"/></object>')
        x += t.extents[0] + GAP + 1
    check(x - GAP < 260, f"{os.path.basename(path)}: {', '.join(names)}, {GAP:.0f} mm apart, fits the bed")
    model = ('<?xml version="1.0" encoding="UTF-8"?><model unit="millimeter" xmlns="http://schemas.microsoft.com/3dmanufacturing/core/2015/02">'
             f'<resources>{"".join(objs)}</resources><build>{"".join(build)}</build></model>')
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr("[Content_Types].xml", '<?xml version="1.0"?><Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types"><Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/><Default Extension="model" ContentType="application/vnd.ms-package.3dmanufacturing-3dmodel+xml"/></Types>')
        z.writestr("_rels/.rels", '<?xml version="1.0"?><Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships"><Relationship Target="/3D/3dmodel.model" Id="rel0" Type="http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel"/></Relationships>')
        z.writestr("3D/3dmodel.model", model)
        z.writestr("Metadata/model_settings.config", '<?xml version="1.0" encoding="UTF-8"?><config>' + "".join(cfg) + '</config>')
        z.writestr("Metadata/project_settings.config", json.dumps({"print_sequence": "by object", "enable_prime_tower": "0", "filament_colour": [col], "enable_support": "0", "wall_loops": "2", "sparse_infill_density": "5%", "sparse_infill_pattern": "gyroid", "layer_height": "0.28", "brim_type": "no_brim", "skirt_loops": "0"}))


plate(os.path.join(OUT, "plane-spotter_plate_1_blue.3mf"), {"plane-spotter_body_blue": body_print}, "#1F4FBF")
plate(os.path.join(OUT, "plane-spotter_plate_2_red.3mf"), {"plane-spotter_bezel_red": bezel_print, "plane-spotter_dish_red": dish_print}, "#C12E1F")
ext = tm(body + bezel + dish_asm).extents
print("assembled: %.0f wide x %.0f deep x %.0f tall mm" % tuple(ext))
print("PLA, solid: %.1f g (prints lighter at 2 walls, 5%% infill)" % (sum(p.volume() for p in parts.values()) / 1000 * 1.24))
print("ALL OK" if ok else "SOME CHECKS FAILED")
sys.exit(0 if ok else 1)
