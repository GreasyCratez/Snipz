"""bent_spec.py - Snipz's BENT page: what goes on its board (drawn by tools/bent_board.py, the family's shared board; this
file only says what is on this plugin's board).

The board is the three-tape looper's workings: three memory chips that hold the takes, the scissors and the motor.
  SLIP        the scissors slip: cuts land elsewhere      PEEL   the splice lifts after every seam
  BLEED       the tracks leak into each other             DRAG   the motor drags and sags
  WEAK ERASE  the last take shows through the new one     JAM    a grain sticks on one spot
  FLIP        a lap now and then runs backwards           BEND   the toggle that switches all of it in
Silver solder mask, black print, an earwig (it carries its own pincers) in the copper, REV GC-195.

Q-Links in COLUMNS; bent_board.py stays byte-identical to the family's master (layout registered at run time).
MIT, (c) 2026 GreasyCratez.
"""
from PIL import Image, ImageDraw

import bent_board as bb

bb.MASKS["silvertape"] = dict(sub=(150, 153, 158), pour=(188, 191, 196), hi=(204, 207, 212), hi2=(150, 140, 134), hatch=(150, 150, 156),
                              panel=(30, 30, 36), line=(20, 20, 24), dim=(52, 52, 60), edge=(104, 106, 112), bevel=(232, 234, 238))

_mascot = bb.mascot_mask


def _mascot_mask(kind, x, y, s=1.0):
    if kind != "earwig":
        return _mascot(kind, x, y, s)
    m = Image.new("L", (bb.W * bb.K, bb.H * bb.K), 0)
    d = ImageDraw.Draw(m)
    at = lambda px, py: (bb.P(x + px * s), bb.P(y + py * s))  # noqa: E731
    oval = lambda cx, cy, rx, ry, fill=255: d.ellipse([at(cx - rx, cy - ry), at(cx + rx, cy + ry)], fill=fill)  # noqa: E731
    w = lambda v: int(bb.P(v))  # noqa: E731
    for side in (-1, 1):
        d.line([at(70 + side * 8, 14), at(70 + side * 28, -2), at(70 + side * 46, 2)], fill=255, width=w(4))      # feelers
        for a, b, c in (((14, 42), (36, 34), (46, 18)), ((18, 66), (40, 68), (52, 80)), ((16, 86), (32, 100), (38, 120))):
            d.line([at(70 + side * a[0], a[1]), at(70 + side * b[0], b[1]), at(70 + side * c[0], c[1])], fill=255, width=w(5))
        d.line([at(70 + side * 10, 124), at(70 + side * 26, 140), at(70 + side * 22, 158), at(70 + side * 6, 168)], fill=255, width=w(9))   # pincers
    oval(70, 20, 17, 15)
    oval(70, 46, 20, 16)
    oval(70, 92, 24, 40)
    for yy in (78, 94, 108, 120):
        d.line([at(46, yy), at(94, yy)], fill=0, width=w(3))
    for side in (-1, 1):
        oval(70 + side * 7, 17, 3.5, 3.5, 0)
    return m, [], []


bb.mascot_mask = _mascot_mask

# ---- the two-column layout -----------------------------------------------------------------------------------------
COL_X = (40, 962)                 # left / right column of panels
ROW_Y = (44, 186, 328, 470)       # the four panels of a column, top to bottom


def _slot_box(row, col):
    """row 0 = the left column (spec "top"), row 1 = the right column (spec "bottom"); col = place, top to bottom."""
    return COL_X[row], ROW_Y[col], bb.SLOT_W, bb.SLOT_H


def _qlink_rects():
    return ["%d %d %d %d" % (x - 6, ROW_Y[0] - 6, bb.SLOT_W + 12, ROW_Y[3] + bb.SLOT_H - ROW_Y[0] + 12) for x in COL_X]


_layout = bb.control_layout


def _control_layout(ctl, row, col):
    out = _layout(ctl, row, col)
    for wd in out:
        if wd["kind"] == "bseg":                                  # the shared board's 40 px segments: finger size
            wd.update(y=wd["y"] - 4, h=48)
    return out


bb.control_layout = _control_layout
bb.slot_box = _slot_box
bb.qlink_rects = _qlink_rects
bb.SLOT_X = list(COL_X)


def qlink_columns(spec):
    """The two Q-Link banks as columns, top to bottom (parameter names)."""
    return [[c["param"] for c in spec["top"]], [c["param"] for c in spec["bottom"]]]


LPAD = bb.SLOT_W + 14
RPAD = -14


def lpad(k):
    return (COL_X[0] + LPAD, ROW_Y[k] + bb.SLOT_H + 14)


def rpad(k):
    return (COL_X[1] + RPAD, ROW_Y[k] - 14)


# ---- the parts -----------------------------------------------------------------------------------------------------
def parts(d, lyr):
    _ = lyr
    d.rounded_rectangle([bb.P(486), bb.P(556), bb.P(954), bb.P(587)], radius=bb.P(10), fill=(30, 30, 36, 255))   # a dark plate under the white rev line
    for i, x in enumerate((486, 596, 706)):                                          # the three takes
        bb.dip(d, x, 116, 8, 76, 40, ("TAPE", "%d" % (i + 1)), socket=False, print_size=13)
    ink = (26, 26, 30, 255)
    for xy, t in (((600, 162), "THREE TAKES OF 20 SECONDS"), ((838, 74), "snip here"), ((562, 494), "motor"), ((800, 512), "leaks!"), ((868, 290), "peeling")):
        bb.silk_text(d, xy, t, 17, fill=ink, bold=True, anchor="mm")
    for k in range(16):                                                             # a dashed cut line
        px = 444 + 26 * k
        d.line([bb.P(px), bb.P(204), bb.P(px + 15), bb.P(204)], fill=ink, width=int(bb.P(2.4)))
    bb.motor(d, 486, 462, 30, "6V DC")
    bb.dip(d, 800, 470, 8, 80, 34, ("MIXER",), socket=False, print_size=13)
    bb.trimpot(d, 806, 260, 28, 65)
    bb.ceramic(d, 472, 300, 13, "1n")
    bb.glass_diode(d, 470, 380, (206, 110, 44), (30, 30, 30))
    bb.film_box(d, 788, 350, 50, 26, "JAM")


def _knob(param, k, left, to, mid):
    pad = lpad(k) if left else rpad(k)
    return dict(kind="knob", param=param, name=param, pad_dx=LPAD if left else RPAD, to=to,
                path=[pad, (mid, pad[1]), (mid + (18 if left else -18), to[1]), to])


SPEC = dict(
    mask="silvertape",
    title="SNIPZ",
    rev="REV GC-195",
    mascot=("earwig", 570, 236, 1.05),
    seed=195,
    top=[
        _knob("Slip", 0, True, (448, 116), 372),
        _knob("Peel", 1, True, (459, 300), 372),
        _knob("Bleed", 2, True, (452, 380), 368),
        _knob("Drag", 3, True, (456, 462), 364),
    ],
    bottom=[
        _knob("Weak Erase", 0, False, (806, 246), 910),
        _knob("Jam", 1, False, (813, 350), 930),
        _knob("Flip", 2, False, (840, 470), 918),
        dict(kind="toggle", param="Bend", name="BEND"),
    ],
    traces=[
        [(524, 116), (558, 116)], [(634, 116), (668, 116)],
        [(516, 462), (540, 462), (548, 470), (760, 470)],
        [(486, 300), (540, 300), (560, 320)],
        [(792, 260), (760, 260), (730, 290)],
        [(762, 350), (720, 350)],
    ],
    vias=[(560, 320), (730, 290)],
    parts=parts,
    tape=[],
    wires=[((486, 492), (620, 540), (720, 420), (788, 366), (150, 60, 50))],
    leads=[],
    glue=[],
    kapton=[],
    sticker=(724, 46, 5),
    notes=[],
    arrows=[],
    skulls=[(650, 514, 11)],
    stars=[(560, 52), (930, 560)],
    tag=(744, 512),
    legend=(574, 566),
)

PRODUCT = "Snipz"
TABS = ["PEDAL", "TRACKS", "SHAPE", "MORE", "BENT"]
ACTIVE = 4
DEMO = {"Slip": (0.35, "35 %"), "Peel": (0.5, "50 %"), "Bleed": (0.15, "15 %"), "Drag": (0.0, "0 %"),
        "Weak Erase": (0.6, "60 %"), "Jam": (0.45, "45 %"), "Flip": (0.2, "20 %"), "Bend": (1, "")}
