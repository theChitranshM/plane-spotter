"""Quick stills of the assembled stand, no Blender needed. python render.py  (run stand.py first) -> ../../media/*.png
Flat-shaded painter's renderer. Render only: colours are a suggestion and the screen is a stand-in."""
import os, numpy as np, trimesh
from PIL import Image, ImageDraw
HERE = os.path.dirname(os.path.abspath(__file__)); A = os.path.join(HERE, "out", "assembled"); MEDIA = os.path.join(HERE, "..", "..", "media")
os.makedirs(MEDIA, exist_ok=True)
COL = {"body": (31, 79, 191), "bezel": (193, 46, 31), "dish": (193, 46, 31), "board_standin": (10, 14, 12)}
meshes = {k: trimesh.load(os.path.join(A, k + ".stl")) for k in COL}
def shot(name, az, el, size=900):
    a, e = np.radians(az), np.radians(el)
    fwd = -np.array([np.sin(a) * np.cos(e), -np.cos(a) * np.cos(e), np.sin(e)])      # camera looks along fwd
    right = np.cross(fwd, [0, 0, 1]); right /= np.linalg.norm(right); up = np.cross(right, fwd)
    light = -fwd + np.array([-0.4, -0.3, 0.8]); light /= np.linalg.norm(light)
    allv = np.vstack([m.vertices for m in meshes.values()]); c = (allv.max(0) + allv.min(0)) / 2
    span = max(np.ptp(allv @ right), np.ptp(allv @ up)) * 1.25
    img = Image.new("RGB", (size, size), (14, 15, 19)); d = ImageDraw.Draw(img); tris = []
    for k, m in meshes.items():
        v = m.vertices - c; base = np.array(COL[k], float)
        for f, n in zip(m.faces, m.face_normals):
            if n @ fwd > 0: continue
            p = v[f]; sh = 0.35 + 0.65 * max(0, n @ light)
            col = base * sh
            if k == "board_standin" and n @ np.array([0, -np.sin(np.radians(63)), np.cos(np.radians(63))]) > 0.9: col = np.array([20, 200, 90]) * (0.6 + 0.4 * sh)   # lit screen
            tris.append(((p @ fwd).mean(), [(size / 2 + (q @ right) / span * size, size / 2 - (q @ up) / span * size) for q in p], tuple(int(x) for x in col)))
    for _, pts, col in sorted(tris, key=lambda t: -t[0]): d.polygon(pts, fill=col)
    img.save(os.path.join(MEDIA, name + ".png")); print("wrote", name)
shot("stand-front", 0, 12); shot("stand-hero", -35, 22); shot("stand-side", 90, 8)
