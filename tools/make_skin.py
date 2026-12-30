#!/usr/bin/env python3
"""Snipz skin: writes the Plugin Skins folder (TUI.json, Q-Links.json, every PNG) from code, plus screen previews.

  PEDAL    the pedal (six knobs, Mode, capture lamp, Lap toggle, Capture footswitch, Engage, Erase) and its deck: three tapes
           with their windows and four Q-Link columns for the chosen track.
  TRACKS, SHAPE, MORE   all three tracks side by side.
  BENT     the circuit-bent board (tools/bent_board.py + tools/bent_spec.py).

Usage:  make_skin.py <build/params.json> <out skins dir> [--preview <dir>] [--scene <dir> [--page more]]
MIT, (c) 2026 GreasyCratez.
"""
import argparse
import json
import math
import os
import shutil
import sys

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.environ.get("MPC_SDK") or os.path.join(HERE, "..", "..", ".."), "tools"))
from gen_ui import (Obj, obj, dump_json, entry, component_definition, button_data, knob_filmstrip_data, knob_overlay_data, menu_overlay_data, overlay_component)  # noqa: E402
import bent_board  # noqa: E402
import bent_spec  # noqa: E402
import face3d as F  # noqa: E402
import params as T  # noqa: E402
import stomp3d     # noqa: E402
import skin        # noqa: E402

CH = None
FONT_SEMI = F.SEMI
VALUE_COL = (244, 236, 232)
SS = 4
PARAMS = T.NAMES
P = {n: i for i, n in enumerate(PARAMS)}
CHOICES, BOOLS = T.CHOICES, T.BOOLS
DEMO, DEMO_TEXT = dict(T.DEFAULTS), dict(T.TEXTS)
DEMO.update({"Start": .12, "End": .7, "T1 Start": .12, "T1 End": .7, "T2 Start": .3, "T2 End": .58, "T3 Start": .5})
TEXTS_DEMO = {"Start": "12.0 %", "End": "70.0 %", "T1 Start": "12.0 %", "T1 End": "70.0 %"}
DEMO_TEXT.update(TEXTS_DEMO)
DEMO2 = {"Lap": .5, "Capture": 1, "Engage": 0, "Mode": 1, "Speed": .8, "Band": .6, "Sync": 1}
DEMO2_TEXT = {"Speed": "+7 st", "Band": "540 Hz"}


def H(name):
    return "Parameter %d" % P[name]


def font(size):
    return ImageFont.truetype(FONT_SEMI, size)


def pill(size, pill_w, pill_h=34, text=None, track=.4):
    """A printed choice; the chosen one sits in a cream pill (the touch area round it stays finger size)."""
    def draw(w, on):
        ink = F.PILL_INK if on else F.BONE
        im = Image.new("RGBA", (w["w"] * SS, w["h"] * SS), (F.PILL if on else ink) + (0,))
        d = ImageDraw.Draw(im)
        cx, cy = im.width / 2, im.height / 2
        if on:
            d.rounded_rectangle([cx - pill_w * SS / 2, cy - pill_h * SS / 2, cx + pill_w * SS / 2, cy + pill_h * SS / 2], radius=7 * SS, fill=F.PILL + (255,))
        f = ImageFont.truetype(FONT_SEMI, int(size * SS))
        x = cx - stomp3d.text_width(FONT_SEMI, int(size * SS), text, track * SS) / 2
        for c in text:
            d.text((x, cy + size * SS * .35), c, font=f, fill=ink + (255,), anchor="ls")
            x += f.getlength(c) + track * SS
        return im.resize((w["w"], w["h"]), Image.LANCZOS)
    return draw


def marker_film(track, what):
    """One end of a track's window on its tape: a cut line with a flag (start above, end below)."""
    y = F.LANES[track]
    a, b = CH.at(F.TRACK[0] - 14, y - 15), CH.at(F.TRACK[1] + 14, y + 15)
    box = [int(round(a[0])), int(round(a[1])), int(round(b[0] - a[0])), int(round(b[1] - a[1]))]
    w, h = box[2:]
    frames = 101
    strip = Image.new("RGBA", (w, h * frames), (0, 0, 0, 0))
    x0, x1 = (CH.at(F.TRACK[0], y)[0] - box[0]) * SS, (CH.at(F.TRACK[1], y)[0] - box[0]) * SS
    col = F.MARKS[0 if what == "start" else 1]
    for f in range(frames):
        x = x0 + (x1 - x0) * f / (frames - 1)
        im = Image.new("RGBA", (w * SS, h * SS), col + (0,))
        d = ImageDraw.Draw(im)
        d.line([(x, 2 * SS), (x, (h - 2) * SS)], fill=col + (255,), width=4 * SS)
        yy = 2 * SS if what == "start" else (h - 2) * SS
        way = 1 if what == "start" else -1
        d.polygon([(x, yy), (x + way * 11 * SS, yy), (x, yy + way * 11 * SS)], fill=col + (255,))
        strip.paste(im.resize((w, h), Image.LANCZOS), (0, f * h))
    name = "T%d %s" % (track + 1, "Start" if what == "start" else "End")
    return dict(kind="film", name="mark " + name, param=name, box=box, strip="mark_%d_%s.png" % (track, what), frames=frames, film=strip)


def knob(wg, p, x, y, label=None):
    wg.append(dict(kind="knob", param=p, cx=x + F.KX, cy=y, wx=x + F.VX, wy=y + 14, size=F.DECK_KNOB, style="deck", ww=F.WIN_W, wh=F.WIN_H,
                   label=label or p.upper(), label_at=(x + F.VX - 4, y - 20)))


def words(wg, p, x, y, names, widths, label, gap=6, size=19):
    n = len(names)
    left = x - sum(widths) / 2
    for i, t in enumerate(names):
        w = widths[i]
        wg.append(dict(kind="legend", param=p, idx=i, n=n, x=left + sum(widths[:i]), y=y - 12, w=w, h=50, text=t, size=size, track=.4,
                       draw_img=pill(size, w - gap, text=t), img="%s_%d" % (p.lower().replace(" ", "_"), i)))
    wg[-1].update(label=label, label_at=(x, y - 28))


def key(wg, p, cx, cy, off, on, w=128, label=None, label_at=None, lit=(236, 150, 90), momentary=False):
    d = dict(kind="button", param=p, cx=cx, cy=cy, w=w, h=48, sizes=[19 if w < 100 else 20], text=off, text_on=on, lit=lit, ink=F.BONE, ink_on=F.PILL_INK,
             off="key_%s_%d_off.png" % (p.lower().replace(" ", "_"), w), on="key_%s_%d_on.png" % (p.lower().replace(" ", "_"), w), pad=10, pad_y=10, pure=1.0, glow=.55,
             momentary=momentary)
    if label:
        d.update(label=label, label_at=label_at)
    wg.append(d)


def face_widgets():
    wg = []
    for p, x, y in F.TOP:
        wg.append(dict(kind="knob", id="face " + p, param=p, cx=x, cy=y, wy=None, size=F.KNOB, style="case"))
    key(wg, "Mode", F.XS[0] + 2, F.MID_Y, "REPLICA", "MULTI", w=96)
    wg[-1]["id"] = "face mode key"
    wg.append(dict(kind="led", param="Capture", id="lamp Capture", cx=F.XS[1], cy=F.MID_Y, r=9, strip="led_capture.png", frames=2, glow_box=44,
                   colors=[(255, 40, 30)], off=(96, 46, 46)))
    wg.append(dict(kind="lever", param="Lap", cx=F.XS[2], cy=F.MID_Y, pos=(-1, 0, 1), s=.85))
    wg.append(dict(kind="stomp", id="stomp Capture", param="Capture", cx=F.XS[1], cy=F.FOOT_Y, size=70))
    key(wg, "Engage", F.XS[0], F.FOOT_Y, "OFF", "ON", w=76)
    wg[-1]["id"] = "face on key"
    key(wg, "Erase Track", F.XS[2], F.FOOT_Y, "ERASE", "ERASE", w=80, momentary=True)
    wg[-1]["id"] = "face erase key"

    for c, col in enumerate(T.COLUMNS[:2]):
        for r, p in enumerate(col):
            knob(wg, p, F.COLS[c], F.ROWS[r])
    x = F.COLS[2]
    key(wg, "Capture", x, F.ROWS[0] + 13, "CAPTURE", "REC", label="CAPTURE", label_at=(x, F.ROWS[0] - 28), lit=(240, 90, 70))
    for r, p in enumerate(("Age", "Density", "Mix"), 1):
        knob(wg, p, x, F.ROWS[r])
    x = F.COLS[3]
    words(wg, "Lap", x, F.ROWS[0], ("1", "2", "3"), (62, 62, 62), "LAP")
    knob(wg, "Loop Level", x, F.ROWS[1], label="LEVEL")
    key(wg, "Mode", x, F.ROWS[2] + 13, "REPLICA", "MULTIPLY", label="MODE", label_at=(x, F.ROWS[2] - 28))
    key(wg, "Erase Track", x, F.ROWS[3] + 13, "ERASE", "ERASE", label="THIS TRACK", label_at=(x, F.ROWS[3] - 28), momentary=True)
    return wg


def page_widgets(page):
    wg = []
    if page in ("tracks", "shape"):
        cols = T.TRACKS if page == "tracks" else T.SHAPE
        for c, col in enumerate(cols):
            for r, p in enumerate(col):
                knob(wg, p, F.MORE_COLS[c], F.ROWS[r], label="TAPE " + p[1] if p.endswith(" Level") else p.upper() if p[0] != "T" else p[3:].upper())
    else:
        x = F.THREE[0]
        for r in range(3):
            words(wg, "T%d Mode" % (r + 1), x, F.ROWS[r], ("REPLICA", "MULTIPLY"), (106, 114), "TAPE %d" % (r + 1))
        words(wg, "Lap", x, F.ROWS[3], ("1", "2", "3"), (66, 66, 66), "LAP")
        x = F.THREE[1]
        for r, (p, off, on) in enumerate((("Capture", "CAPTURE", "REC"), ("Sync", "FREE", "BARS"), ("Auto", "OFF", "ON"), ("Engage", "OFF", "ON"))):
            key(wg, p, x, F.ROWS[r] + 13, off, on, label=p.upper(), label_at=(x, F.ROWS[r] - 28))
        x = F.THREE[2]
        key(wg, "Erase Track", x, F.ROWS[0] + 13, "ERASE", "ERASE", label="THIS TRACK", label_at=(x, F.ROWS[0] - 28), momentary=True)
        key(wg, "Erase All", x, F.ROWS[1] + 13, "ERASE", "ERASE", label="ALL TRACKS", label_at=(x, F.ROWS[1] - 28), momentary=True)
        knob(wg, "Output", x, F.ROWS[2])
        knob(wg, "Age", x, F.ROWS[3])
    for w in wg:
        w.setdefault("id", "%s %s %s" % (page, w["param"], w.get("idx", "")))
    return wg


HEADS = dict(tracks=("TAPE 1", "TAPE 2", "TAPE 3", "LEVELS"), shape=("TAPE 1", "TAPE 2", "TAPE 3", "ALL"), more=("KIND", "CAPTURE", "ERASE / OUT"))
PAGES = ("tracks", "shape", "more")


def build_page(page, widgets):
    if page == "more":
        return F.build_page(page, widgets, HEADS[page], F.THREE_RULES, F.THREE)
    return F.build_page(page, widgets, HEADS[page])


def extra_widgets():
    out = [marker_film(t, w) for t in range(3) for w in ("start", "end")]
    for i in range(3):                                          # a tap on the Lap toggle steps it on
        out.append(dict(kind="next", param="Lap", idx=i, n=3, box=CH.rect(F.XS[2] - 40, F.MID_Y - 26, 80, 52)))
    return out


R = "%d %d %d %d"
BGC = "ff5e4330"                                       # the desk's brown, so a late picture never flashes grey


def film_image(image, frames):
    return obj(("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", image), ("numFrames", frames), ("handleName", "Data"))


def page_children(face, extra):
    children = []
    for w in extra:
        if w["kind"] == "film":
            children.append(entry(w["name"], "Image", film_image(w["strip"], w["frames"]), R % tuple(w["box"]), "No", "Hide", "Always", remap=[("Data", H(w["param"]))]))
    order = {"led": 0, "lever": 1, "knob": 1, "legend": 2, "button": 3, "stomp": 4}
    for w in sorted(face, key=lambda w_: order[w_["kind"]]):
        remap = [("Data", H(w["param"]))]
        if w["kind"] == "legend":
            children.append(entry("%s %d" % (w.get("id", w["param"]), w["idx"]), "Button", button_data(w["img"] + "_on.png", w["img"] + "_off.png", w["idx"], w["n"]),
                                  R % (w["x"], w["y"], w["w"], w["h"]), "No", "Hide", "Always", remap=remap))
        elif w["kind"] == "lever":
            children.append(entry(w["param"] + " toggle", "Image", film_image(w["strip"], w["frames"]), R % tuple(w["box"]), "No", "Hide", "Always", remap=remap))
        else:
            children.append(skin.entry_for(w, H, remap))
    for w in extra:
        if w["kind"] == "next":
            children.append(entry("%s next %d" % (w["param"], w["idx"]), "Button", button_data("clear.png", "clear.png", (w["idx"] + 1) % w["n"], w["n"]), R % tuple(w["box"]),
                                  "No", "Hide", "Always", remap=[("Data", H(w["param"]))], invalidating=["IndexedEnabling/%d/%d/%s" % (w["idx"], w["n"], H(w["param"]))]))
        if w["kind"] == "pick":
            children.append(entry("%s pick %d" % (w["param"], w["idx"]), "Button", button_data("clear.png", "clear.png", w["idx"], w["n"]), R % tuple(w["box"]),
                                  "No", "Hide", "Always", remap=[("Data", H(w["param"]))]))
    return children


def rects_of(face, columns, chassis):
    parts = [w for w in face if not str(w.get("id", "")).startswith("face") and w["kind"] in ("knob", "button", "legend") and w.get("style") != "case"]
    return [skin.qrect(parts, c, pad=2, ch=chassis) for c in columns]


def build_tui(face, extra, pages, chs, cell_defs):
    defs = list(cell_defs.items())
    defs.append(("knob overlay", overlay_component("KnobOverlay", knob_overlay_data(False), BGC)))
    defs.append(("menu overlay", overlay_component("MenuOverlay", menu_overlay_data(), BGC)))
    children = page_children(face, extra)
    kids_of = {p: page_children(pages[p], []) for p in PAGES}
    rects = {"pedal": rects_of(face, T.COLUMNS, CH)}
    for p in PAGES:
        rects[p] = rects_of(pages[p], getattr(T, p.upper()), chs[p])
    x, y, w, h = map(int, rects["more"][1].split())              # its top holds a printed name: the same room all round
    rects["more"][1] = "%d %d %d %d" % (x - 14, y, w + 28, h + 14)

    def tab(name, i, kids, bg, q):
        return obj(("version", 1), ("tabName", name), ("fnKeyIndex", i), ("fnKeySubIndex", 0),
                   ("componentDefinition", component_definition([], kids, BGC, bg_image=bg)), ("qlinkBoundsData", q))
    tabs = [tab("PEDAL", 0, children, "bg_pedal.png", rects["pedal"])]
    tabs += [tab(p.upper(), i + 1, kids_of[p], "bg_%s.png" % p, rects[p]) for i, p in enumerate(PAGES)]
    bdefs, bchildren, brects = bent_board.tui_page(bent_spec.SPEC, H)
    defs.extend(bdefs.items())
    tabs.append(tab("BENT", 4, bchildren, "bg_bent.png", brects))
    replacements = [obj(("key", H(n)), ("value", list(c))) for n, c in CHOICES.items()]
    replacements += [obj(("key", H(n)), ("value", ["Off", "On"])) for n in BOOLS]
    every = children + [c for p in PAGES for c in kids_of[p]] + bchildren
    for what, got in (("definition", [k for k, _ in defs]), ("control", [dict(dict(c)["componentData"])["name"] for c in every])):
        twice = sorted({n for n in got if got.count(n) > 1})
        if twice:
            sys.exit("make_skin: %s name used twice: %s" % (what, ", ".join(twice)))
    page = obj(("version", 1),
               ("componentDefinitions", obj(("version", 2), ("importFiles", []),
                                            ("localComponentDefinitions", [obj(("key", k), ("value", v)) for k, v in defs]))),
               ("replacementStrings", replacements), ("info", obj(("version", 1), ("type", "CompleteDescription"))), ("tabs", tabs))
    return obj(("pageData", page)), rects


def build_qlinks():
    def qmap(cols):
        m = {}
        for c, params in enumerate(cols):
            for r, p in enumerate(params):
                m[13 + c - 4 * r] = P[p]
        return Obj(("Q-Link %d" % q, m.get(q, -1)) for q in range(1, 17))

    entries = [obj(("Tab", i + 1), ("SubTab", 1), ("Bank Direction", "Column"), ("Q-Links", qmap(c)))
               for i, c in enumerate((T.COLUMNS, T.TRACKS, T.SHAPE, T.MORE, bent_spec.qlink_columns(bent_spec.SPEC)))]
    return obj(("version", 4), ("info", obj(("version", 1), ("type", "CompleteDescription"))),
               ("Screen Mode Q-Links", obj(("version", 4), ("map", entries))), ("Program Mode Q-Links", qmap(T.COLUMNS)))


def render_preview(bg, face, extra, assets, rects=(), demo=None, texts=None):
    norm = lambda p: float((demo or {}).get(p, DEMO.get(p, 0)))  # noqa: E731
    text = {**DEMO_TEXT, **(texts or {})}
    im = bg.convert("RGBA")
    for w in extra:
        if w["kind"] == "film":
            im.alpha_composite(stomp3d.frame(assets[w["strip"]], int(round(norm(w["param"]) * (w["frames"] - 1))), w["frames"]), tuple(w["box"][:2]))
    for w in face:
        if w["kind"] == "legend":
            on = int(round(norm(w["param"]) * (w["n"] - 1))) == w["idx"]
            im.alpha_composite(assets[w["img"] + ("_on.png" if on else "_off.png")], (w["x"], w["y"]))
        else:
            skin.preview(im, w, assets, norm, text.get(w["param"], ""), font(21), VALUE_COL)
    for q in rects:
        x, y, w_, h = map(int, q.split())
        ImageDraw.Draw(im).rounded_rectangle([x, y, x + w_, y + h], radius=10, outline=(255, 162, 26, 255), width=3)
    return im


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("params")
    ap.add_argument("out")
    ap.add_argument("--preview")
    ap.add_argument("--scene")
    ap.add_argument("--page")
    a = ap.parse_args()
    if a.scene:
        widgets = page_widgets(a.page) if a.page else face_widgets()
        widgets = [{k: v for k, v in w.items() if k != "draw_img"} for w in widgets]
        (build_page(a.page, widgets) if a.page else F.build(widgets)).export(a.scene)
        return
    global CH
    CH = stomp3d.Chassis(os.path.join(HERE, "chassis"))
    chs = {p: stomp3d.Chassis(os.path.join(HERE, "chassis_" + p)) for p in PAGES}
    face = skin.place(CH, face_widgets())
    pages = {p: skin.place(chs[p], page_widgets(p)) for p in PAGES}
    extra = extra_widgets()
    if os.path.isdir(a.out):
        shutil.rmtree(a.out)
    os.makedirs(a.out)
    assets = {}

    def save(name, im):
        assets[name] = im
        im.save(os.path.join(a.out, name), optimize=True)

    line = dict(color=(248, 248, 250), edge=(2, 2, 4, 150), bar=True)
    pointers = {"case": dict(line, width=4.4, r0=.12), "deck": dict(line, width=4.4, r0=.12)}
    skin.save_parts(CH, face, save, pointers, FONT_SEMI)
    # every other page's parts get their own file names
    for p in PAGES:
        for w in pages[p]:
            if w["kind"] == "knob":
                w["strip"] = p[0] + "_" + w["strip"]
            if w["kind"] == "button":
                w["on"], w["off"] = p[0] + "_" + w["on"], p[0] + "_" + w["off"]
            if w["kind"] == "legend":
                w["img"] = p[0] + "_" + w["img"]
        skin.save_parts(chs[p], pages[p], save, pointers, FONT_SEMI)
    for w in extra:
        if "film" in w:
            save(w["strip"], w["film"])
    bg = CH.background()
    bg.convert("RGB").save(os.path.join(a.out, "bg_pedal.png"), optimize=True)
    bgs = {p: chs[p].background() for p in PAGES}
    for p in PAGES:
        bgs[p].convert("RGB").save(os.path.join(a.out, "bg_%s.png" % p), optimize=True)
    bg_bent = bent_board.render_page(bent_spec.SPEC)
    bg_bent.save(os.path.join(a.out, "bg_bent.png"), optimize=True)
    for n, im in bent_board.make_assets(bent_spec.SPEC).items():
        save(n, im)

    cells = dict(skin.defs([w for w in face if w["kind"] != "lever"], VALUE_COL, height=25.0))
    for p in PAGES:
        cells.update(skin.defs(pages[p], VALUE_COL, height=25.0))
    tui, rects = build_tui(face, extra, pages, chs, cells)
    for name, data in (("TUI.json", tui), ("Q-Links.json", build_qlinks())):
        with open(os.path.join(a.out, name), "w", encoding="utf-8", newline="\n") as f:
            f.write(dump_json(data) + "\n")

    if a.preview:
        if os.path.isdir(a.preview):
            shutil.rmtree(a.preview)
        os.makedirs(a.preview)
        bent = bent_board.page_with_widgets(bg_bent, bent_spec.SPEC, assets, bent_spec.DEMO)
        shots = [("PEDAL (clean)", render_preview(bg, face, extra, assets)), ("PEDAL (Q-Links)", render_preview(bg, face, extra, assets, rects["pedal"])),
                 ("PEDAL (recording, bypassed)", render_preview(bg, face, extra, assets, (), DEMO2, DEMO2_TEXT)), ("BENT", bent)]
        for p in PAGES:
            shots.append((p.upper(), render_preview(bgs[p], pages[p], [], assets)))
            shots.append((p.upper() + " (Q-Links)", render_preview(bgs[p], pages[p], [], assets, rects[p])))
        for name, im in shots:
            im.convert("RGB").save(os.path.join(a.preview, "Snipz - %s.png" % name))
    total = sum(os.path.getsize(os.path.join(a.out, n)) for n in os.listdir(a.out))
    print("make_skin: %d files, %.1f KB" % (len(os.listdir(a.out)), total / 1024))


if __name__ == "__main__":
    main()
