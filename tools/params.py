"""params.py - the parameter list for the skin, read from the plugin's own dump (build/params.json, written by the SDK build)."""
import json
import os

PATH = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "build", "params.json")
with open(PATH, encoding="utf-8") as f:
    PARAMS = json.load(f)["params"]
NAMES = [p["name"] for p in PARAMS]
CHOICES = {p["name"]: p["choices"] for p in PARAMS if p["kind"] == "choice"}
BOOLS = [p["name"] for p in PARAMS if p["kind"] == "bool"]
DEFAULTS = {p["name"]: p["default"] for p in PARAMS}
TEXTS = {p["name"]: p["display"] for p in PARAMS}

# Q-Link columns, top to bottom, page by page (BENT's are in bent_spec)
COLUMNS = [["Start", "End", "Mod", "Speed"], ["Band", "Res", "Grain", "Pan"], ["Capture", "Age", "Density", "Mix"], ["Lap", "Loop Level", "Mode", "Erase Track"]]
TRACKS = [["T%d %s" % (t, f) for f in ("Start", "End", "Mod", "Speed")] for t in (1, 2, 3)] + [["T1 Level", "T2 Level", "T3 Level"]]
SHAPE = [["T%d %s" % (t, f) for f in ("Band", "Res", "Grain", "Pan")] for t in (1, 2, 3)] + [["Fade", "Low Cut", "Duck", "Density"]]
MORE = [["T1 Mode", "T2 Mode", "T3 Mode", "Lap"], ["Capture", "Sync", "Auto", "Engage"], ["Erase Track", "Erase All", "Output", "Age"]]
