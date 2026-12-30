"""Snipz's pages as stomp3d scenes, in flat page positions: a silver-sparkle pedal printed in black, and its graphite
deck. make_skin.py --scene exports them, tools/stomp3d/bake.py bakes tools/chassis*/.
Positions on the pedal follow the pedal it is a study of; the paper cut-outs and lettering are our own.
MIT, (c) 2026 GreasyCratez.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "stomp3d"))
import stomp3d  # noqa: E402
import art      # noqa: E402
import gc_mark  # noqa: E402
import skin     # noqa: E402

SEMI = os.path.join(HERE, "fonts", "BarlowSemiCondensed-SemiBold.ttf")
BOLD = os.path.join(HERE, "fonts", "TitilliumWeb-Bold.ttf")

SILVER, INK, RED = (184, 187, 192), (16, 16, 20), (170, 38, 36)
DECK_COL, BONE, RULE, SAND = (38, 38, 44), (240, 240, 244), (98, 98, 108), (206, 208, 216)
TAPE, TAPE_MARK = (122, 82, 56), (158, 116, 84)
GLASS = (9, 9, 12)
PILL, PILL_INK = (232, 232, 236), (20, 20, 26)
MARKS = ((236, 190, 70), (96, 192, 206))          # window start, window end

PEDAL = (30, 16, 322, 596)
XS = (85, 191, 297)
ROW1, ROW2, MID_Y, NAME_Y, FOOT_Y = 90, 225, 345, 412, 522
KNOB = 62
TOP = (("Start", XS[0], ROW1), ("End", XS[1], ROW1), ("Mod", XS[2], ROW1), ("Loop Level", XS[0], ROW2), ("Age", XS[1], ROW2), ("Mix", XS[2], ROW2))
NAMES = {"Loop Level": "LEVEL"}

DECK = (376, 14, 888, 600)
COLS = (488, 706, 924, 1142)
RULES = (597, 815, 1033)
PAGE = (24, 22, 1232, 590)
MORE_COLS, MORE_RULES = (188, 490, 792, 1094), (339, 641, 943)
THREE, THREE_RULES = (262, 640, 1018), (451, 829)
ROWS = (215, 321, 427, 533)
HEAD_Y = 150
DECK_KNOB = 52
KX, VX = -54, 36
WIN_W, WIN_H = 100, 29
DIAL = (400, 26, 840, 100)
TRACK = (506, 1216)
LANES = (45, 76, 107)


def styles():
    black = dict(shape="dome", skirt=(26, 26, 29), cap_color=(32, 32, 36), rough=.34, coat=.12, flutes=44, metal=.75)
    return {"case": dict(black, cap=.80, height=.29), "deck": dict(black, cap=.80, height=.24)}


def _pedal(sc):
    pr = sc.print
    d = pr.d
    clean = dict(track=1.0, bold=.25)
    # three lengths of tape, snipped and laid across the lower half
    art.tape(d, 40, 384, 210, 372, 15, TAPE + (255,), (60, 62, 68, 150), TAPE_MARK + (255,), 3)
    art.tape(d, 226, 376, 346, 390, 15, TAPE + (255,), (60, 62, 68, 150), TAPE_MARK + (255,), 8)
    art.tape(d, 40, 460, 112, 454, 11, TAPE + (255,), (60, 62, 68, 150), TAPE_MARK + (255,), 4)
    art.tape(d, 270, 453, 342, 461, 11, TAPE + (255,), (60, 62, 68, 150), TAPE_MARK + (255,), 9)
    art.cutline(d, [(40, 168), (342, 168)], INK + (170,))
    art.scissors(d, 138, 168, .65, 0, INK + (255,), SILVER + (255,))          # between the words, clear of both rows
    box = art.word(d, "SNIPZ", 191, NAME_Y - 14, 5.2, INK + (255,), (70, 72, 80, 150), SILVER + (255,))
    pr.note("SNIPZ", box, None, INK, wide=True)
    for name, x, y in TOP:
        pr.text((x, y + 50), NAMES.get(name, name.upper()), SEMI, 21, INK, **clean)
    pr.text((XS[0], MID_Y - 34), "MODE", SEMI, 19, INK, **clean)
    pr.text((XS[1], MID_Y - 34), "REC", SEMI, 19, INK, **clean)
    pr.text((XS[2], MID_Y - 34), "LAP", SEMI, 19, INK, **clean)
    pr.text((XS[1], FOOT_Y + 52), "CAPTURE", SEMI, 20, INK, **clean)
    pr.text((XS[0], FOOT_Y - 36), "ENGAGE", SEMI, 18, INK, **clean)
    pr.text((XS[2], FOOT_Y - 36), "ERASE", SEMI, 18, INK, **clean)
    pr.mark(gc_mark, 303, 590, 62, INK)


def _dial(sc):
    pr = sc.print
    d = pr.d
    x, y, w, h = DIAL
    d.rounded_rectangle([x, y, x + w, y + h], radius=9, fill=GLASS + (255,))
    for i, ly in enumerate(LANES):
        art.tape(d, TRACK[0] - 8, ly, TRACK[1] + 6, ly, 17, TAPE + (255,), (0, 0, 0, 0), TAPE_MARK + (255,), 11 + i)
        pr.text((448, ly), "TAPE %d" % (i + 1), SEMI, 18, BONE, track=1)


def _deck(sc, widgets, heads, rules, cols):
    pr = sc.print
    for x, t in zip(cols, heads):
        pr.text((x, HEAD_Y), t, BOLD, 20, SAND, track=2.4)
    for x in rules:
        pr.d.line([(x, HEAD_Y - 8), (x, 592)], fill=RULE, width=1.2)
    for c in widgets:
        if c.get("label"):
            pr.text(c["label_at"], c["label"], BOLD, 19, BONE, track=.8)


def _scene(slabs):
    return stomp3d.Scene(slabs=slabs, styles=styles(), camera=dict(zoom=.985, sy=-.010))


def build(widgets):
    sc = _scene([dict(id="pedal", rect=list(PEDAL), height=.92, radius=20, color=SILVER, finish="flake", bevel=.07, collars=()),
                 dict(id="deck", rect=list(DECK), height=.40, radius=16, color=DECK_COL, finish="powder", bevel=.07)])
    _pedal(sc)
    _deck(sc, widgets, ("CUT", "COLOUR", "ALL", "TRACK"), RULES, COLS)
    _dial(sc)
    x, y, w, h = DIAL
    sc.screen(x + w / 2, y + h / 2, w, h, (90, 92, 100), bezel=5, height=.05, metal=.8, rough=.35, radius=9)
    skin.scene(sc, widgets, SEMI, window=GLASS, rim=(128, 130, 140), key=(62, 62, 70))
    return sc


def build_page(page, widgets, heads, rules=MORE_RULES, cols=MORE_COLS):
    sc = _scene([dict(id=page, rect=list(PAGE), height=.40, radius=18, color=DECK_COL, finish="powder", bevel=.07)])
    pr = sc.print
    art.word(pr.d, "SNIPZ", 130, 44, 4.6, BONE + (255,), (0, 0, 0, 160), DECK_COL + (255,))
    art.tape(pr.d, 250, 66, 640, 56, 15, TAPE + (255,), (0, 0, 0, 150), TAPE_MARK + (255,), 3)
    art.tape(pr.d, 664, 70, 1100, 60, 15, TAPE + (255,), (0, 0, 0, 150), TAPE_MARK + (255,), 7)
    art.scissors(pr.d, 652, 63, .9, 0, BONE + (255,), DECK_COL + (255,))
    pr.mark(gc_mark, 1186, 62, 80, BONE)
    _deck(sc, widgets, heads, rules, cols)
    skin.scene(sc, widgets, SEMI, window=GLASS, rim=(128, 130, 140), key=(62, 62, 70))
    return sc
