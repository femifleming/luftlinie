#!/usr/bin/env python3
"""Writes Luftlinie.amxd and Lotse.amxd: Max for Live MIDI effects that host the VST3s.

Ableton Live files every VST3 and Audio Unit under instruments or audio effects, never under MIDI effects.
A Max for Live device can be a real MIDI effect, so in Live these two are the way to use Luftlinie and Lotse:
MIDI in -> plug-in -> MIDI out, on the same track as the synth, no audio.

    python3 m4l/build.py [output folder]          (default: m4l/)
"""
import json, os, struct, sys

W, H = 268.0, 169.0
GREY, PAPER, NIGHT = "252321", "1a1917", "0d0d0c"
INK, ORANGE, ON_ORANGE, DIM = "e9e5dc", "f2a71d", "131311", "8e8982"


def rgba(h):
    return [int(h[i:i + 2], 16) / 255 for i in (0, 2, 4)] + [1.0]


def vst_box(plugin):
    """vst~ with its state stored in the Live set (a blob parameter), so a set comes back the way it was saved."""
    return dict(id="vst", maxclass="newobj", text=f"vst~ C74_VST3:/{plugin}", varname="vst~", numinlets=2, numoutlets=8,
                outlettype=["signal", "signal", "", "list", "int", "", "", ""], patching_rect=[40, 200, 260, 22],
                autosave=1, bgmode=0, border=0, clickthrough=0, offset=[0.0, 0.0], viewvisibility=0,
                save=["#N", "vst~", "loaduniqueid", 0, f"C74_VST3:/{plugin}", ";"],
                saved_attribute_attributes=dict(valueof=dict(
                    parameter_invisible=1, parameter_longname="vst~", parameter_shortname="vst~", parameter_modmode=0,
                    parameter_osc_name="<default>", parameter_type=3)),
                saved_object_attributes=dict(parameter_enable=1, parameter_mappable=0))


def obj(id, text, rect, nin=1, nout=1, types=None, **kw):
    return dict(id=id, maxclass="newobj", text=text, numinlets=nin, numoutlets=nout, patching_rect=rect,
                outlettype=types or [""] * nout, **kw)


def label(id, text, rect, size, colour, face=0):
    return dict(id=id, maxclass="comment", text=text, numinlets=1, numoutlets=0, patching_rect=[500, rect[1], rect[2], rect[3]],
                presentation=1, presentation_rect=rect, fontname="Arial", fontsize=size, fontface=face, textcolor=rgba(colour))


def panel(id, colour, rect):
    """A flat rectangle behind everything else; of two panels the first in the list is on top."""
    return dict(id=id, maxclass="panel", numinlets=1, numoutlets=0, mode=0, background=1, border=0, rounded=0,
                bgcolor=rgba(colour), patching_rect=[500 + rect[0], *rect[1:]], presentation=1, presentation_rect=rect)


def core(plugin, source="midiin", sink="midiout"):
    """The signal path. The test patch uses it with other ends."""
    boxes = [
        obj("in", source, [40, 40, 60, 22], 1, 1, ["int"]),
        # the last outlet of midiparse hands out whole messages in the form vst~ takes
        obj("parse", "midiparse", [40, 80, 120, 22], 1, 8, ["", "", "", "int", "int", "", "int", ""]),
        vst_box(plugin),
        obj("out", sink, [180, 260, 60, 22], 1, 0, []),
    ]
    lines = [("in", 0, "parse", 0), ("parse", 7, "vst", 0), ("vst", 4, "out", 0)]
    return boxes, lines


def device(plugin, line1, line2):
    boxes, lines = core(plugin)
    boxes += [
        panel("bar", ORANGE, [0, 0, 6, H]),
        panel("button", ORANGE, [18, 88, 150, 34]),
        panel("bg", GREY, [0, 0, W, H]),
        label("name", plugin.upper(), [16, 10, 240, 27], 18.0, INK, 1),
        label("l1", line1, [16, 38, 240, 18], 10.0, INK),
        label("l2", line2, [16, 54, 240, 18], 10.0, DIM),
        dict(label("openl", "OPEN WINDOW", [18, 97, 150, 19], 11.0, ON_ORANGE, 1), textjustification=1, ignoreclick=1),
        dict(id="open", maxclass="ubutton", numinlets=1, numoutlets=4, outlettype=["bang", "bang", "", "int"], parameter_enable=0,
             hltcolor=rgba(INK)[:3] + [0.4], patching_rect=[320, 120, 150, 30], presentation=1, presentation_rect=[18, 88, 150, 34]),
        dict(id="msg", maxclass="message", text="open", numinlets=2, numoutlets=1, outlettype=[""], patching_rect=[320, 160, 40, 22]),
        # a lamp that lights with every message leaving the device
        dict(id="lamp", maxclass="button", numinlets=1, numoutlets=1, outlettype=["bang"], parameter_enable=0,
             bgcolor=rgba(NIGHT), blinkcolor=rgba(ORANGE), outlinecolor=rgba(NIGHT), patching_rect=[320, 260, 20, 20],
             presentation=1, presentation_rect=[182, 95, 20, 20]),
        obj("slow", "speedlim 60", [320, 230, 80, 22], 2, 1),
        label("lampl", "MIDI out", [204, 96, 60, 18], 10.0, DIM),
        label("l3", f"Needs the {plugin} VST3 installed", [16, 140, 240, 18], 9.5, DIM),
    ]
    lines += [("open", 0, "msg", 0), ("msg", 0, "vst", 0), ("vst", 4, "slow", 0), ("slow", 0, "lamp", 0)]
    return patcher(boxes, lines, f"{plugin}: {line1}")


def patcher(boxes, lines, description=""):
    return {"patcher": {
        "fileversion": 1, "appversion": {"major": 9, "minor": 0, "revision": 0, "architecture": "x64", "modernui": 1},
        "classnamespace": "box", "rect": [80.0, 80.0, 900.0, 500.0], "openrect": [0.0, 0.0, W, H], "openinpresentation": 1,
        "default_fontsize": 10.0, "default_fontface": 0, "default_fontname": "Arial", "gridsize": [8.0, 8.0],
        "devicewidth": W, "description": description, "digest": "", "tags": "", "style": "",
        "boxes": [{"box": b} for b in boxes],
        "lines": [{"patchline": {"source": [a, o], "destination": [b, i]}} for a, o, b, i in lines],
        "dependency_cache": [], "latency": 0, "is_mpe": 0, "minimum_live_version": "", "minimum_max_version": "",
        "platform_compatibility": 0,
        "project": {"version": 1, "creationdate": 3590052493, "modificationdate": 3590052493,
                    "viewrect": [0.0, 0.0, 300.0, 500.0], "autoorganize": 1, "hideprojectwindow": 1, "showdependencies": 1,
                    "autolocalize": 0, "contents": {"patchers": {}}, "layout": {}, "searchpath": {}, "detailsvisible": 0,
                    "amxdtype": 1835887981, "readonly": 0, "devpathtype": 0, "devpath": ".", "sortmode": 0, "viewmode": 0,
                    "includepackages": 0},
        "autosave": 0}}


def amxd(patch):
    """The .amxd container; 'mmmm' marks a MIDI effect."""
    body = json.dumps(patch, indent=1).encode() + b"\n\0"
    return (b"ampf" + struct.pack("<I", 4) + b"mmmm" + b"meta" + struct.pack("<II", 4, 0)
            + b"ptch" + struct.pack("<I", len(body)) + body)


if __name__ == "__main__":
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.dirname(os.path.abspath(__file__))
    os.makedirs(out, exist_ok=True)
    for name, a, b in (("Luftlinie", "MIDI generator", "Live air traffic plays the synth after it"),
                       ("Lotse", "MIDI processor", "Live air traffic changes the notes you play")):
        with open(os.path.join(out, name + ".amxd"), "wb") as f:
            f.write(amxd(device(name, a, b)))
        print(os.path.join(out, name + ".amxd"))
