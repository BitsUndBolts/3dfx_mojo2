"""3Dfx reference board 600-0012-04: designators, layout and notes.

Coordinates: 10 units per mm, upper left corner of the PCB = (100, 100). They
were read from a front photo that was rectified to the PCB corners and checked
against the pin pitch of the FBI, the TMU and the PCI edge (within about 1 %).
"""
REF = {"FBI": "U8", "TMU": "U6", "DAC": "U7", "SW": "U5", "INV": "U14", "XTAL": "Y1", "VOUT": "J3", "VIN": "J5"}
DRAM_PART = "EliteMT 256K×16 EDO"
SOURCE_M = "The 3Dfx reference board 600-0012-04 itself: photos, and the memory data lines measured in Dec 2026"

SW_PART, SW_SIDE = "PI5C3384", "front"
SW_DESC = ("10-bit bus switch. VGA_PASS picks the picture: pass-through from the 2D card (A0–A4 → B0–B4) "
           "or the 3dfx picture (A5–A9 → B5–B9).")
SW_WHERE = "On this card it is U5, on the front next to the diodes D1–D5."
INV_DESC = ("Inverter. Gate 1 makes BEB# from VGA_PASS (forum pinout). Other gates: unused or reset "
            "buffering (not traced on this card).")
VGA_NOTE = " Checked on the card in use: J3 goes to the monitor, J5 comes from the 2D card."
VOUT_NOTE = "on this card the diodes D1–D5 and a row of ferrite beads (back side) sit next to the connector."
CAS_NOTE = ("Measured on this card: pins 28 and 29 of U9 are joined, U9 and U10 are separate. 100 Ω array RA97 in the "
            "50SB; this card has an array with the same number between U6 and U8 (not traced).")
RAS_NOTE = "Measured on this card: U9 and U10 share it, U11 is separate. 47 Ω in the 50SB."
WEOE_NOTE = " Measured on this card: U9 and U12 share it."
TCAS_NOTE = " Measured on this card: pins 28 and 29 of U1 and U2 are joined, those of U3 and U4 are joined, the two pairs are separate. They run through RA96, 47 Ω each (LCAS of U3 + U4 traced on a second reference board, the other three by count)."
XTAL_CAPS = ""

XCHECK = [
    {"level": "same", "where": "Memory data lines (traced on this card)",
     "text": "All 128 lines measured with a multimeter in Dec 2026: bit n of each group goes to I/O n of its "
             "chip, as in both reference designs. 117 lines were measured from the FBI / TMU pin itself; for "
             "FB_DATA_3–13 the other end was the RAMDAC, their FBI pins come from the pinout."},
    {"level": "same", "where": "Which memory chip is which",
     "text": "FB-A to FB-D = U9, U10, U11, U12. TMU groups 0–3 = U1, U2, U3, U4. The 50SB replica uses the same "
             "numbers."},
    {"level": "same", "where": "Texture banks (MOJO2) of U1–U4",
     "text": "MOJO2 reports texture faults by bank; bank n = TMU group n. Bank 0 = U1 (confirmed by a repair) and "
             "bank 3 = U4 (measured on the running card: 4.3 V at U4 pin 3 with bank 3 held high, 0 V with the "
             "others). Bank 2 = U3 was measured the same way in Dec 2026 (4.2 V, 0 V with bank 1), which "
             "leaves bank 1 for U2. The TMU decides this, so it holds for every card."},
    {"level": "same", "where": "Which chips share RAS, CAS, WE, OE and the address lines",
     "text": "Measured with the card out in Dec 2026, frame buffer side: RAS and A0 are shared by U9 and U10 (0 Ω) "
             "and separate from U11 (12 MΩ, 3 MΩ). Pins 28 and 29 of U9 are joined (0 Ω), CAS of U9 and U10 is "
             "separate (340 kΩ). WE and OE go from U9 to U12 (0 Ω). All as in the reference designs."},
    {"level": "same", "where": "PCI fingers",
     "text": "This card leaves out 21 of the 120 gold fingers. All of them are signals the Voodoo1 does not use "
             "(interrupts, REQ#/GNT#, LOCK#, PERR#, SERR#, cache snoop, 64-bit, reserved, two JTAG pins)."},
]
CAVEATS = [
    "<b>Layout</b> follows the 3Dfx reference board 600-0012-04 (date code 9818). Positions are measured from a "
    "photo; the pads of the VGA connectors are drawn schematically. Many Voodoo1 cards were built close to this "
    "design, others (the Diamond Monster 3D, for one) differ in layout and designators.",
    "<b>Traced</b> on this card: the 128 memory data lines, the texture CAS pairs, and which frame buffer chips share "
    "RAS, CAS, WE, OE and address line A0. Everything else follows the reference designs and is not measured here.",
    "<b>Back side.</b> There is no chip on the back of this card, only small resistors, capacitors and ferrite "
    "beads. The \"back side\" box therefore shows just the PCI fingers of side A, at the same position as side B.",
    "<b>47 Ω in the data lines.</b> A good memory line reads about 47 Ω from the FBI or TMU to the memory chip, not "
    "0: series arrays sit in between, and a beeper may stay silent. <b>Most Voodoo1 cards don't have these resistors,</b> "
    "also many that follow 3dfx's reference design. On those, a good data line reads about 0 Ω. "
    "Other small parts on the drawing are landmarks.",
]
START_NOTE = ("This card has small resistors (47 Ω) in its memory data lines. Most Voodoo1 cards don't have them, "
              "also many with the same design. A good data line then reads about 0 Ω.")

layout = {
    "FBI":  {"kind": "qfp", "x": 905, "y": 820, "size": 320, "per": 60, "rot": 270},
    "TMU":  {"kind": "qfp", "x": 906, "y": 391, "size": 280, "per": 52, "rot": 270},
    "DAC":  {"kind": "plcc", "x": 414, "y": 682, "size": 255, "per": 17, "rot": 90},
    "INV":  {"kind": "dual", "x": 627, "y": 795, "w": 39, "h": 87, "per": 7, "pitch": 12.7, "rot": 180},
    "XTAL": {"kind": "xtal", "x": 361, "y": 860, "w": 146, "h": 46, "lab": [270, 865]},
    "SW":   {"kind": "dual", "x": 384, "y": 433, "w": 52, "h": 88, "per": 12, "pitch": 6.35, "rot": 270, "lab": [384, 481]},
    "VOUT": {"kind": "db15", "x": 134, "y": 461, "h": 312, "lab": [172, 297]},
    "VIN":  {"kind": "db15", "x": 134, "y": 818, "h": 314, "lab": [172, 645]},
    "PCI":  {"kind": "edge", "x0": 509.6, "y": 1101, "pitch": 12.7, "len": 54},
}
for k, x in enumerate((1262, 1440, 1618, 1796)):
    layout["TX%d" % k] = {"kind": "dual", "x": x, "y": 364, "w": 100, "h": 262, "per": 20, "pitch": 12.7, "rot": 180}
    layout["FB" + "ABCD"[k]] = {"kind": "dual", "x": x, "y": 809, "w": 100, "h": 262, "per": 20, "pitch": 12.7, "rot": 180}

board = {
    "w": 1890, "h": 1380,
    "outline": "M100 100 H1868 V1098 H1289 V1173 H1144 V1108 H1128 V1173 H502 V1098 H100 Z",
    "bracket": [14, 108, 60, 1080],
    "back_box": [100, 1212, 1768, 152],          # x, y, w, h
    "view": [0, 60, 1960, 1320],                 # what "fit" shows
    "back_text": "no chips there, only small parts",
    # positions without a gold finger (from the photos of both sides)
    "no_finger": ["B2", "B7", "B8", "B10", "B14", "B18", "B39", "B40", "B42", "B60",
                  "A3", "A6", "A7", "A9", "A11", "A14", "A17", "A19", "A40", "A41", "A60"],
    "silk": [
        {"t": "3DFX REFERENCE BOARD", "x": 455, "y": 160, "s": 30, "b": 1},
        {"t": "600-0012-04 · MOJO2 BOARD VIEW", "x": 455, "y": 188, "s": 15},
    ],
}

# Small parts on the front. kind: r resistor, c capacitor, l ferrite bead, d diode,
# ra 4-line resistor array, tp test point, hole, empty (no part fitted), pad (bare copper)
# (ref, x, y, kind, rot, label x, label y, label rot)
parts = []
_TXA = "47 Ω series array in the texture data lines (texture memory side; assigned by position and count)."
_FBA = "47 Ω series array in the frame buffer data lines (assigned by position and count)."
_NOTE = {
    "RA35": "47 Ω series array in the texture data lines. Measured: its pin 2 is U1 pin 2 (I/O0).",
    "RA83": "47 Ω series array in the frame buffer data lines. Measured: its pin 1 is U9 pin 2 (I/O0).",
    "RA96": "47 Ω series array in the texture CAS lines. Traced on a second reference board: LCAS of U3 + U4 (TMU pin 134). There this resistor had 1.3 kΩ, and the texture memory failed above 25 MHz.",
    "RA97": "Series array. In the 50SB replica RA97 sits in the frame buffer CAS lines; not traced on this card.",
    "C1?": "The number is partly covered on the photo.", "C2?": "The number is partly covered on the photo.",
    "C?3": "The number is partly covered on the photo.",
    "GND1": "Test point GND: a good place for the black probe.", "GND2": "Test point GND: a good place for the black probe.",
    "GND4": "Test point GND: a good place for the black probe.",
    "U16": "Position for a clock oscillator, not fitted: the RAMDAC makes the clocks.",
    "Q1": "Position for a voltage regulator, not fitted. The bare copper is its cooling area.",
    "C240": "Not fitted.",
}
for ref, x, y, kind, rot, lx, ly, lr in [
        ("D1", 310, 339, "d", 0, 278, 340, 1), ("D2", 310, 377, "d", 0, 278, 377, 1), ("D3", 310, 416, "d", 0, 278, 416, 1),
        ("D4", 310, 454, "d", 0, 278, 454, 1), ("D5", 310, 492, "d", 0, 278, 492, 1),
        ("R198", 373, 359, "r", 90, 373, 313, 1), ("R199", 398, 359, "r", 90, 398, 313, 1), ("R197", 423, 359, "r", 90, 423, 313, 1),
        ("C18", 627, 341, "c", 90, 654, 341, 1), ("C227", 627, 467, "c", 90, 600, 467, 1),
        ("R49", 677, 442, "r", 0, 677, 425, 0), ("R48", 677, 467, "r", 0, 712, 467, 1), ("R35", 677, 493, "r", 0, 712, 496, 1),
        ("R195", 677, 520, "r", 0, 677, 541, 0), ("C229", 716, 594, "c", 90, 694, 594, 1), ("FB3", 742, 594, "l", 90, 764, 594, 1),
        ("R924", 900, 601, "r", 90, 877, 601, 1), ("R928", 962, 601, "r", 90, 939, 601, 1),
        ("C17", 1183, 594, "c", 90, 1206, 594, 1), ("C1", 1145, 329, "c", 90, 1167, 329, 1),
        ("R18", 1144, 682, "r", 0, 1176, 685, 0), ("R19", 1144, 783, "r", 0, 1176, 786, 0), ("FB4", 1144, 814, "l", 0, 1179, 817, 0),
        ("C228", 1804, 604, "c", 90, 1779, 604, 1), ("R109", 602, 607, "r", 90, 578, 607, 1), ("C2", 627, 669, "c", 90, 652, 669, 1),
        ("FB10", 271, 924, "l", 90, 256, 924, 1), ("C1?", 297, 924, "c", 90, 297, 960, 0), ("C2?", 322, 924, "c", 90, 322, 960, 0),
        ("C?3", 348, 924, "c", 90, 348, 960, 0), ("C15", 373, 924, "c", 90, 394, 924, 1),
        ("FB2", 297, 997, "l", 90, 297, 1036, 1), ("FB5", 322, 997, "l", 90, 322, 1036, 1), ("FB6", 348, 997, "l", 90, 348, 1036, 1),
        ("FB1", 373, 997, "l", 90, 373, 1036, 1), ("C20", 398, 997, "c", 90, 398, 1036, 1), ("FB7", 423, 997, "l", 90, 423, 1036, 1),
        ("FB8", 614, 1010, "l", 0, 655, 1014, 0), ("C226", 614, 1048, "c", 0, 658, 1052, 0),
        ("GND1", 627, 278, "tp", 0, 627, 256, 0), ("GND2", 1283, 579, "tp", 0, 1258, 606, 0), ("GND4", 450, 859, "tp", 0, 478, 842, 0)]:
    parts.append({"ref": ref, "x": x, "y": y, "kind": kind, "rot": rot, "lab": [lx, ly, lr], "note": _NOTE.get(ref, "")})
# resistor arrays: the number is written on the part (on the card, lines lead to it)
for ref, x, y, rot in [
        ("RA96", 867, 203, 90), ("RA97", 1044, 594, 90), ("RA30", 1095, 594, 90), ("RA59", 1133, 594, 90),
        ("RA60", 1132, 650, 0), ("RA62", 1132, 715, 0), ("RA65", 1132, 752, 0),
        ("RA33", 1145, 392, 0), ("RA32", 1145, 455, 0),
        ("RA37", 1348, 379, 0), ("RA34", 1348, 416, 0), ("RA36", 1348, 454, 0), ("RA35", 1348, 492, 0),
        ("RA38", 1526, 379, 0), ("RA41", 1526, 416, 0), ("RA39", 1526, 454, 0), ("RA40", 1526, 492, 0),
        ("RA45", 1703, 379, 0), ("RA42", 1703, 416, 0), ("RA44", 1703, 454, 0), ("RA43", 1703, 492, 0), ("RA46", 1703, 530, 0),
        ("RA47", 1792, 530, 0),
        ("RA81", 1157, 847, 0), ("RA80", 1157, 884, 0),
        ("RA85", 1348, 821, 0), ("RA82", 1348, 858, 0), ("RA84", 1348, 896, 0), ("RA83", 1348, 934, 0),
        ("RA89", 1526, 821, 0), ("RA86", 1526, 858, 0), ("RA88", 1526, 896, 0), ("RA87", 1526, 934, 0),
        ("RA93", 1703, 821, 0), ("RA90", 1703, 859, 0), ("RA92", 1703, 897, 0), ("RA91", 1703, 935, 0), ("RA94", 1703, 972, 0),
        ("RA95", 1792, 972, 0)]:
    n = int(ref[2:])
    parts.append({"ref": ref, "x": x, "y": y, "kind": "ra", "rot": rot,
                  "note": _NOTE.get(ref) or (_TXA if 32 <= n <= 47 else _FBA if 80 <= n <= 95 else "4-line series array, not traced.")})
parts += [
    {"ref": "U16", "x": 537, "y": 379, "kind": "empty", "rot": 0, "w": 126, "h": 128, "lab": [537, 308, 0], "note": _NOTE["U16"],
     "pads": [[500, 340], [577, 340], [500, 416], [577, 416]]},
    {"ref": "C240", "x": 526, "y": 1048, "kind": "empty", "rot": 0, "w": 60, "h": 26, "lab": [526, 1077, 0], "note": _NOTE["C240"],
     "pads": [[509, 1048], [543, 1048]]},
    {"ref": "Q1", "x": 599, "y": 922, "kind": "pad", "rot": 0, "w": 211, "h": 134, "lab": [566, 848, 0], "note": _NOTE["Q1"],
     "pads": [[450, 897], [425, 922], [450, 947]], "bore": [627, 922, 20]},
    {"ref": "", "x": 145, "y": 213, "kind": "hole", "rot": 0, "note": "Mounting hole."},
    {"ref": "", "x": 147, "y": 1047, "kind": "hole", "rot": 0, "note": "Mounting hole."},
    {"ref": "", "x": 1817, "y": 149, "kind": "hole", "rot": 0, "note": "Mounting hole."},
]
