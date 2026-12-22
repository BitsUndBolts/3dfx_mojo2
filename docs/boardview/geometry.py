"""Pad geometry for the board view (one source for the page and for checks).

Each package is drawn in a standard orientation around (0, 0), then rotated
clockwise by `rot` degrees and moved to (x, y):
  qfp  : pin 1 at the top-left corner, counter-clockwise (left side down first)
  plcc : pin 1 at the middle of the top side, counter-clockwise
  dual : vertical body, pin 1 top-left, 1..n down the left, n+1..2n up the right
Units are photo pixels of the Monster 3D front photo (about 10 px per mm).
"""

def _rot(dx, dy, rot):
    rot %= 360
    if rot == 0:
        return dx, dy
    if rot == 90:
        return -dy, dx
    if rot == 180:
        return -dx, -dy
    return dy, -dx          # 270


_SIDE_CW = {"l": "t", "t": "r", "r": "b", "b": "l"}


def _side(s, rot):
    for _ in range((rot % 360) // 90):
        s = _SIDE_CW[s]
    return s


def _place(L, pads, body, marks):
    """pads: (n, dx, dy, w, h, side) in standard orientation."""
    rot = L.get("rot", 0)
    out = []
    for n, dx, dy, w, h, s in pads:
        rx, ry = _rot(dx, dy, rot)
        if rot % 180:
            w, h = h, w
        out.append({"n": str(n), "x": round(L["x"] + rx, 2), "y": round(L["y"] + ry, 2),
                    "w": round(w, 2), "h": round(h, 2), "s": _side(s, rot)})
    bw, bh = body
    if rot % 180:
        bw, bh = bh, bw
    ms = []
    for kind, dx, dy, r in marks:
        rx, ry = _rot(dx, dy, rot)
        ms.append({"k": kind, "x": round(L["x"] + rx, 2), "y": round(L["y"] + ry, 2), "r": r})
    return {"pads": out, "body": [round(L["x"] - bw / 2, 2), round(L["y"] - bh / 2, 2), bw, bh],
            "marks": ms, "rot": rot}


def qfp(L):
    S, n = L["size"], L["per"]
    p, ln, wd = 5.0, 12.0, 2.8
    span = (n - 1) * p
    pads = []
    for k in range(n):
        o = -span / 2 + k * p
        pads.append((1 + k, -S / 2 - ln / 2, o, ln, wd, "l"))
        pads.append((n + 1 + k, o, S / 2 + ln / 2, wd, ln, "b"))
        pads.append((2 * n + 1 + k, S / 2 + ln / 2, -o, ln, wd, "r"))
        pads.append((3 * n + 1 + k, -o, -S / 2 - ln / 2, wd, ln, "t"))
    marks = [("dot", -S / 2 + 34, -S / 2 + 34, 5)]
    return _place(L, pads, (S, S), marks)


def plcc(L):
    S, n = L["size"], L["per"]          # 68 pins, 17 per side
    p, ln, wd = 12.7, 12.0, 6.0
    span = (n - 1) * p
    pads = []
    top = [9 - k if k <= 8 else 68 - (k - 9) for k in range(n)]
    for k in range(n):
        o = -span / 2 + k * p
        pads.append((top[k], o, -S / 2, wd, ln, "t"))
        pads.append((10 + k, -S / 2, o, ln, wd, "l"))
        pads.append((27 + k, o, S / 2, wd, ln, "b"))
        pads.append((44 + k, S / 2, -o, ln, wd, "r"))
    marks = [("dot", 0, -S / 2 + 18, 5), ("bevel", -S / 2, -S / 2, 16)]
    return _place(L, pads, (S, S), marks)


def dual(L):
    w, h, n, p = L["w"], L["h"], L["per"], L["pitch"]
    ln = 14.0 if p > 10 else 8.0
    wd = 6.0 if p > 10 else (3.4 if p < 7 else 5.0)
    span = (n - 1) * p
    pads = []
    for k in range(n):
        o = -span / 2 + k * p
        pads.append((1 + k, -w / 2 - ln / 2 + 3, o, ln, wd, "l"))
        pads.append((2 * n - k, w / 2 + ln / 2 - 3, o, ln, wd, "r"))
    marks = [("dot", -w / 2 + 9, -h / 2 + 10, 3.5), ("notch", 0, -h / 2, min(10, w / 5))]
    return _place(L, pads, (w, h), marks)


def xtal(L):
    w, h = L["w"], L["h"]
    pads = [(1, -w / 2 + 14, 0, 12, 12, "l"), (2, w / 2 - 14, 0, 12, 12, "r")]
    return _place(L, pads, (w, h), [])


def db15(L):
    # vertical DE-15 at the bracket: three rows of pads, pin 1 at the top
    x, y = L["x"], L["y"]
    pads = []
    for k in range(5):
        pads.append({"n": str(1 + k), "x": x + 78, "y": y - 46 + k * 23, "w": 13, "h": 13, "s": "r", "round": 1})
        pads.append({"n": str(6 + k), "x": x + 58, "y": y - 57 + k * 23, "w": 13, "h": 13, "s": "r", "round": 1})
        pads.append({"n": str(11 + k), "x": x + 38, "y": y - 46 + k * 23, "w": 13, "h": 13, "s": "r", "round": 1})
    return {"pads": pads, "body": [x - 108, y - L["h"] / 2, 215, L["h"]], "marks": [], "rot": 0}


def edge(L, back_y):
    x0, y, p, ln = L["x0"], L["y"], L["pitch"], L["len"]
    pads = []
    for n in range(1, 63):
        if n in (50, 51):
            continue
        cx = x0 + (n - 1) * p
        pads.append({"n": "B%d" % n, "x": round(cx, 2), "y": y + ln / 2, "w": 8.6, "h": ln, "s": "b"})
        pads.append({"n": "A%d" % n, "x": round(cx, 2), "y": back_y + ln / 2, "w": 8.6, "h": ln, "s": "b",
                     "back": 1})
    return {"pads": pads, "body": None, "marks": [], "rot": 0}


def build(layout, board):
    g = {}
    bx, by, bw, bh = board["back_box"]
    for cid, L in layout.items():
        k = L["kind"]
        if k == "qfp":
            g[cid] = qfp(L)
        elif k == "plcc":
            g[cid] = plcc(L)
        elif k == "dual":
            g[cid] = dual(L)
        elif k == "xtal":
            g[cid] = xtal(L)
        elif k == "db15":
            g[cid] = db15(L)
        elif k == "edge":
            g[cid] = edge(L, by + bh - L["len"] - 46)
        g[cid]["kind"] = k
    return g
