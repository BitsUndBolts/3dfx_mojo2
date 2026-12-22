"""Build docs/voodoo1-boardview.html and dist/NETLIST.TXT from netlist.py.
   python3 build.py            (run from docs/boardview/)"""
import json, os, sys
here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, here)
import netlist, geometry

data = dict(netlist.data)
data["geometry"] = geometry.build(netlist.layout, netlist.board)
js = json.dumps(data, separators=(",", ":"), ensure_ascii=False).replace("</", "<\\/")
tpl = open(os.path.join(here, "template.html"), encoding="utf-8").read()
out = os.path.join(here, "..", "voodoo1-boardview.html")
open(out, "w", encoding="utf-8", newline="\n").write(tpl.replace("/*NETLIST*/", js))
print("wrote", os.path.normpath(out), os.path.getsize(out), "bytes")

# ---- plain-text netlist for the DOS side (dist/NETLIST.TXT, CRLF, ASCII)
C = netlist.chips
def lab(c):
    return "%s %s" % (C[c]["ref"], C[c]["label"])
lines = ["MOJO2 VOODOO1 NETLIST - generated from docs/boardview/netlist.py",
         "=" * 66,
         "Pin names: forum pinout images (vogons t=97332), checked pin by pin",
         "against the Obsidian GE schematic and the 50SB replica schematic.",
         "Board connections follow those reference designs; your card may add",
         "series resistors or resistor packs. Designators: Diamond Monster 3D.",
         "Parts: U4 FBI 500-0003 (PQFP240), U12 TMU 500-0004 (PQFP208),",
         "U10 RAMDAC ICS5342 (PLCC68), frame buffer DRAM FB A-D = lanes 0-3,",
         "texture DRAM TEX 0-3 (EM614163 SOJ40), U11 video switch QS3384 (back),",
         "U3 74F04, Y1 14.318 MHz, P1 VGA out (monitor), P2 VGA in (2D card),",
         "PCI edge fingers (B = component side, A = solder side).",
         "FB DRAM U-numbers (U9 U6 U8 U7 = lanes A-D) and TEX DRAM U-numbers",
         "(U15 U16 U14 U13 = groups 0-3) are %s." % ("confirmed" if netlist.DRAM_REF_CONFIRMED else "NOT confirmed yet (guess)"),
         "Pin 1: FBI/TMU bottom-left corner (text upright); DRAM bottom end, right row.",
         "MOJO2 lane n bit b = FB_DATA_(16n+b). Pixel bit n of lanes 1+3 = PCI AD(n+16).",
         "Format: NET  [group]  PART pin (pin name), ...   * = easiest probe point", ""]
order = sorted(netlist.out_nets, key=lambda n: (netlist.out_nets[n]["group"] == "nc", n))
for nm in order:
    e = netlist.out_nets[nm]
    if e["group"] == "nc" and len(e["pins"]) < 2:
        continue
    if len(e["pins"]) > 48:
        lines.append("%s  [%s]  %d pins (all supply pins of every chip, PCI fingers)" % (nm, e["group"], len(e["pins"])))
        continue
    parts = []
    for c, p in e["pins"]:
        star = "*" if e["best"] and e["best"] == [c, p] else ""
        parts.append("%s%s %s (%s)" % (star, lab(c), p, C[c]["pins"][p]["name"]))
    lines.append("%s  [%s]  %s" % (nm, e["group"], ", ".join(parts)))
    if e["note"]:
        lines.append("    " + e["note"])
txt = "\r\n".join(lines) + "\r\n"
for a, b in (("→", "->"), ("↔", "<->"), ("–", "-"), ("—", "-"), ("Ω", " ohm"), ("µ", "u"), ("…", "..."),
             ("×", "x"), ("·", "-"), ("’", "'")):
    txt = txt.replace(a, b)
txt = txt.replace("  ohm", " ohm")
tout = os.path.join(here, "..", "..", "dist", "NETLIST.TXT")
if os.path.isdir(os.path.dirname(tout)):
    open(tout, "w", encoding="ascii", errors="replace", newline="").write(txt)
    print("wrote", os.path.normpath(tout), len(txt), "bytes")
