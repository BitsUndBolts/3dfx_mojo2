"""Diamond Monster 3D (1997, rev A): designators, layout and notes.

Coordinates are photo pixels of the front photo (about 10 per mm). Which memory
chip carries which data group was measured on a real card in Dec 2026, with
14 of the 128 data lines: see docs/wiring/monster3d.csv.
"""
REF = {"FBI": "U4", "TMU": "U12", "DAC": "U10", "SW": "U11", "INV": "U3", "XTAL": "Y1", "VOUT": "P1", "VIN": "P2"}
DRAM_PART = "EM614163A 256K×16 EDO"
SOURCE_M = "Diamond Monster 3D: photos, and measurements on real cards (memory chips: Dec 2026)"

SW_PART, SW_SIDE = "QS3384 (= PI5C3384)", "back"
SW_DESC = ("10-bit bus switch on the back of the card. VGA_PASS picks the picture: pass-through from the "
           "2D card (A0–A4 → B0–B4) or the 3dfx picture (A5–A9 → B5–B9).")
SW_WHERE = "On the Monster 3D it is U11, a QS3384, on the back."
INV_DESC = ("Inverter. Gate 1 makes BEB# from VGA_PASS (forum pinout). Other gates: unused or reset "
            "buffering, depending on the card (not traced on the Monster 3D).")
VGA_NOTE = ""
VOUT_NOTE = "the 50SB adds a ferrite bead and ESD diodes on the way to the connector."
CAS_NOTE = ("On the Monster 3D it runs through a 100 Ω array (RP17/RP18, measured); 100 Ω array RA97 in the 50SB.")
RAS_NOTE = "Through RP17/RP18 (100 Ω) on the Monster 3D; 47 Ω in the 50SB."
WEOE_NOTE = ""
TCAS_NOTE = ""
XTAL_CAPS = "C5/C6 on the Monster 3D, "

XCHECK = [
    {"level": "same", "where": "Which memory chip is which (measured on this card)",
     "text": "FB-A to FB-D = U6, U9, U7, U8. TMU groups 0–3 = U13, U16, U14, U15. Measured with the card out on "
             "Dec 2026, one line per chip (I/O1, pin 3): 0 Ω each. The chips are not in order on the board: "
             "seen from the FBI they are B, A, D, C, seen from the TMU 3, 1, 2, 0."},
    {"level": "note", "where": "Memory data lines",
     "text": "14 of the 128 lines were measured: one of each chip, plus bits 0, 7, 8 and 15 of U6 and bits 7 and 8 of "
             "U13. All go straight through (bit n to I/O n) with 0 Ω: this card has no series arrays in them. The "
             "other lines are assumed to be straight as well."},
]
CAVEATS = [
    "<b>Layout</b> follows a Diamond Monster 3D (1997, rev A). Positions are traced from photos; pad positions of "
    "the VGA connectors are drawn schematically. Other Voodoo1 cards use the same chips and nets but a different "
    "layout and different designators.",
    "<b>Measured</b> on this card: which memory chip is which, and 14 of the 128 memory data lines. The other data "
    "lines are assumed to be straight, like the measured ones.",
    "<b>No resistors in the memory data lines.</b> A good line reads 0 Ω from the FBI or TMU to the memory chip. The "
    "3Dfx reference board has 47 Ω there.",
    "<b>Back side.</b> The only IC on the back of the Monster 3D is U11, the video switch. It is drawn in the "
    "\"back side\" box, and its real position (under the RAMDAC) is marked with a dashed outline. PCI side A "
    "fingers are in the same box, at the same position as side B.",
    "<b>Board-level parts differ between cards.</b> Series resistors, resistor packs and pull-ups come from the "
    "reference designs unless a note says \"Monster 3D\". If a net reads open, look for a resistor or resistor "
    "pack in between.",
]

# kind, centre x/y, rot = clockwise degrees from the standard drawing
# (QFP/PLCC/SO/SOJ standard: pin 1 top-left / top-centre, text upright).
layout = {
    "FBI":  {"kind": "qfp", "x": 949, "y": 784, "size": 318, "per": 60, "rot": 270},
    "TMU":  {"kind": "qfp", "x": 921, "y": 408, "size": 280, "per": 52, "rot": 270},
    "DAC":  {"kind": "plcc", "x": 568, "y": 522, "size": 243, "per": 17, "rot": 90},
    "INV":  {"kind": "dual", "x": 546, "y": 822, "w": 39, "h": 87, "per": 7, "pitch": 12.7, "rot": 270},
    "XTAL": {"kind": "xtal", "x": 525, "y": 687, "w": 114, "h": 48},
    "VOUT": {"kind": "db15", "x": 228, "y": 432, "h": 318},
    "VIN":  {"kind": "db15", "x": 228, "y": 787, "h": 318},
    "PCI":  {"kind": "edge", "x0": 605, "y": 1066, "pitch": 12.7, "len": 74},
    "SW":   {"kind": "dual", "x": 470, "y": 1322, "w": 40, "h": 88, "per": 12, "pitch": 6.35, "rot": 0},
}
FB_X = {"B": 1335, "A": 1487, "D": 1640, "C": 1792}          # U9, U6, U8, U7 from the FBI outwards
TX_X = {3: 1287, 1: 1460, 2: 1630, 0: 1802}                  # U15, U16, U14, U13 from the TMU outwards
for L, x in FB_X.items():
    layout["FB" + L] = {"kind": "dual", "x": x, "y": 780, "w": 100, "h": 260, "per": 20, "pitch": 12.7, "rot": 180}
for g, x in TX_X.items():
    layout["TX%d" % g] = {"kind": "dual", "x": x, "y": 365, "w": 100, "h": 260, "per": 20, "pitch": 12.7, "rot": 180}

board = {
    "w": 2009, "h": 1440,
    # PCB outline (front view), PCI tab and bracket
    "outline": "M193 80 H1925 V1062 H1386 V1144 H598 V1062 H340 V1140 H193 Z",
    "bracket": [56, 132, 128, 1210],
    "back_box": [205, 1180, 1720, 230],        # x, y, w, h
    "view": [40, 60, 1910, 1360],                # what "fit" shows
    "ghost": {"ref": "U11", "x": 557, "y": 445, "w": 40, "h": 88},   # where U11 sits, seen through
    "back_text": "solder side of the card · U11 sits under the RAMDAC (dashed outline on the front)",
    "silk": [
        {"t": "VOODOO GRAPHICS", "x": 535, "y": 180, "s": 28, "b": 1},
        {"t": "MOJO2 BOARD VIEW", "x": 535, "y": 215, "s": 15},
    ],
}

parts = []
# Front-side passives (landmarks only: not in the netlist). (ref, x, y, kind, rot)
for ref, x, y, kind, rot in [
        ("R46", 928, 133, "r", 0), ("R45", 966, 184, "r", 0), ("RP23", 913, 212, "rp", 90),
        ("C155", 1114, 195, "e", 0), ("C106", 1455, 172, "t", 0), ("C101", 1712, 170, "e", 0),
        ("C115", 505, 292, "e", 0), ("C121", 503, 346, "t", 0), ("L8", 572, 345, "r", 0),
        ("C2", 642, 345, "e", 0), ("C112", 690, 375, "r", 90), ("L4", 380, 322, "r", 0),
        ("C18", 380, 352, "r", 0), ("C19", 380, 382, "r", 0), ("R34", 433, 333, "r", 90),
        ("C113", 455, 345, "r", 90), ("R35", 412, 462, "r", 90), ("C12", 393, 540, "r", 90),
        ("C9", 420, 540, "r", 90), ("L1", 368, 540, "r", 90), ("C108", 380, 600, "r", 0),
        ("R33", 380, 620, "r", 0), ("C109", 398, 637, "r", 0), ("C7", 398, 662, "r", 0),
        ("C8", 398, 688, "r", 0), ("L7", 438, 712, "r", 0), ("C111", 437, 752, "e", 0),
        ("C120", 437, 797, "t", 0), ("C4", 481, 822, "r", 90), ("C5", 512, 742, "r", 90),
        ("C6", 538, 742, "r", 90), ("C123", 705, 688, "t", 0), ("C122", 612, 768, "e", 0),
        ("C154", 708, 768, "e", 0), ("R1", 619, 860, "r", 90), ("R4", 652, 860, "r", 90),
        ("R2", 619, 912, "r", 90), ("R3", 652, 912, "r", 90), ("R5", 588, 985, "r", 90),
        ("R21", 620, 985, "r", 90), ("R20", 652, 985, "r", 90), ("RP17", 1147, 560, "rp", 90),
        ("RP18", 1147, 600, "rp", 90), ("C107", 1307, 590, "t", 0), ("C102", 1441, 586, "e", 0),
        ("C105", 1595, 590, "t", 0), ("C104", 1745, 586, "e", 0), ("C103", 1517, 1006, "e", 0),
        ("C100", 1706, 1008, "t", 0)]:
    parts.append({"ref": ref, "x": x, "y": y, "kind": kind, "rot": rot})
PART_NOTE = {
    "RP17": "100 Ω resistor array in the FBI's RAS/CAS lines (FB_RAS_A/B, FB_CAS0–3), measured on a Monster 3D.",
    "RP18": "100 Ω resistor array in the FBI's RAS/CAS lines (FB_RAS_A/B, FB_CAS0–3), measured on a Monster 3D.",
    "C5": "Probably a crystal load capacitor (Y1 to GND).", "C6": "Probably a crystal load capacitor (Y1 to GND).",
}
for p in parts:
    p["note"] = PART_NOTE.get(p["ref"], "")
