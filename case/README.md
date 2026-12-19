# the stand

39 x 35 x 43 mm with the dish, three parts, two plates, about 13 g of PLA if it were solid, so well under that at the print settings. no supports, no screws, no glue. **never printed yet**: it is checked in the model only.

<img src="../media/stand-front.png" width="260" alt="render, front"> <img src="../media/stand-side.png" width="260" alt="render, side">

| file | colour | prints |
|---|---|---|
| `plane-spotter_body_blue.stl` | blue | lying on its closed end. the side profile is the same all the way up, so nothing overhangs |
| `plane-spotter_bezel_red.stl` | red | face down |
| `plane-spotter_dish_red.stl` | red | peg down. the dish flares at 45 degrees, so it needs no support |

## print it

two files, one per colour, so there are no colour changes and no purging. both are laid out for **by object** printing (64 mm between parts, the tall one last).

1. load blue. open `plane-spotter_plate_1_blue.3mf`: the body.
2. load red. open `plane-spotter_plate_2_red.3mf`: the bezel and the dish.
3. check the slicer says: by object, 0.28 mm layers, 2 walls, 5% gyroid infill, supports off, no brim. it's set in the files.

the strength is in the shape, not the infill: seen from the side the body is a closed triangle (the seat the screen leans on, the foot, and a back strut), which can't fold. that's why 2 walls and 5% are enough.

## put it together

1. flash the board first and check it shows planes, loose on the desk.
2. press the board into the back of the red bezel, screen first, usb-c end to the open side of the bezel.
3. slide the bezel, board and all, into the body from the open end until it stops at the closed end. the two blue lips hold it in. the usb-c port ends up flush with the open side.
4. press the dish into the square hole on top.
5. plug in usb-c.

the back of the body is open behind the board, so the RGB led glows out the back and the side slot, and BOOT can still be pressed with a fingertip from behind.

## if something doesn't fit

- board won't go into the bezel, or rattles: change `STACK` (thickness of the board and its glass) in `source/stand.py`. only the bezel changes, a 5 minute reprint.
- screen edges hidden by the bezel: `VIEW_L`, `VIEW_W`, `VIEW_DX`.
- bezel tight in the body: `C` (clearance, 0.3 mm).
- want it to lean more or less: `TILT` (27 degrees).

every board dimension at the top of `source/stand.py` is tagged `[DS]` (Waveshare's drawing) or `[EST]` (estimated, not measured on a real board). the estimates that matter most are the board's thickness and where the lit area sits on it. change a number, run it, it re-checks for collisions, the slide-in path and the lips, and rewrites `source/out/`.

```bash
pip install numpy trimesh manifold3d pillow
```

```bash
python plane-spotter/case/source/stand.py
```

`source/render.py` remakes the pictures in `media/`.
