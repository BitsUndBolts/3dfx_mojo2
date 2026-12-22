"""Voodoo Graphics (SST-1) netlist + board layout for the MOJO2 board view.

Run `python3 build.py` (same folder) to regenerate docs/voodoo1-boardview.html
and dist/NETLIST.TXT. `python3 netlist.py` only checks the data.

Sources (other people's documents, not part of this repository):
  P = forum pinout images: FBI 500-0003, TMU 500-0004, PI5C3384 on a Voodoo1
      (vogons.org/viewtopic.php?t=97332)
  O = Obsidian GE schematics (Quantum3D / Midway, 1996): FBI, RAMDAC, TMU sheets
  R = "Obsidian 50SB Pro Replica" schematic by ZX-C64 (KiCad, 10 sheets)
  D = datasheets: EtronTech EM614163A (DRAM), Pericom PI5C3384, PCI 2.x edge
  M = Diamond Monster 3D: board photos (front/back) and owner checks

Chip pin NAMES come from P and were checked pin by pin against O and R.
Board CONNECTIONS follow O and R (reference designs). Series resistors and
pull-ups differ between cards; the notes say where.

The board drawing follows the Diamond Monster 3D (front photo, 1997 rev A).
Coordinates are in photo pixels of that picture (about 10 px per mm).
"""
import json

chips = {}        # id -> chip
nets = {}         # name -> {"pins": [(chip, pin)], "note": str, "group": str, "src": str}
xcheck = []       # cross-check findings shown on the page
parts = []        # board landmarks without a netlist (passives, logos)

# ---------------------------------------------------------------------------
# Monster 3D designators. Which DRAM sits on which lane is NOT confirmed yet:
# the order below is a guess (left to right = lane / group order).
# Confirm with a continuity beep (see the page) and edit here.
FB_REF = {"A": "U9", "B": "U6", "C": "U8", "D": "U7"}        # FB lane A..D
TX_REF = {0: "U15", 1: "U16", 2: "U14", 3: "U13"}             # TEX_DATA_0..3
DRAM_REF_CONFIRMED = False


def chip(cid, ref, label, part, pkg, desc, side="front", src=""):
    chips[cid] = {"id": cid, "ref": ref, "label": label, "part": part, "pkg": pkg,
                  "desc": desc, "side": side, "src": src, "pins": {}}


def pin(cid, n, name, alt=""):
    chips[cid]["pins"][str(n)] = {"name": name, "alt": alt or ""}


def connect(net, members, note="", group="", src=""):
    e = nets.setdefault(net, {"pins": [], "note": "", "group": group, "src": ""})
    for c, p in members:
        m = (c, str(p))
        if m not in e["pins"]:
            e["pins"].append(m)
    if note and note not in e["note"]:
        e["note"] = (e["note"] + " " + note).strip()
    if group:
        e["group"] = group
    if src and src not in e["src"]:
        e["src"] = (e["src"] + src)


G_PCI, G_FB, G_TX, G_FT, G_DAC, G_VID, G_CLK, G_PWR, G_GND, G_STRAP, G_NC = (
    "pci", "fbmem", "texmem", "fttf", "dac", "video", "clock", "power", "gnd", "strap", "nc")

# =========================================================================== FBI
chip("FBI", "U4", "FBI", "3dfx 500-0003", "PQFP-240",
     "Frame Buffer Interface: PCI bus, frame buffer DRAM, RAMDAC, sends commands to the TMU (FT bus) "
     "and receives textured pixels back (TF bus).", src="P, O, R")
F = {}
def f(n, name, alt=""): F[n] = (name, alt)
for n, s in [(1, "PCI_STOP"), (2, "PCI_PAR"), (3, "PCI_AD_15"), (4, "PCI_CBE1"), (5, "PCI_AD_14"),
             (6, "PCI_AD_13"), (7, "PCI_AD_12"), (8, "PCI_AD_11"), (9, "PCI_AD_10"), (10, "GND"),
             (11, "PCI_RST"), (12, "VCC"), (13, "PCI_AD_9"), (14, "PCI_AD_8"), (15, "PCI_CBE0"),
             (16, "PCI_AD_7"), (17, "PCI_AD_6"), (18, "PCI_AD_5"), (19, "PCI_AD_4"), (20, "PCI_AD_3"),
             (21, "VCC"), (22, "PCI_AD_2"), (23, "GND"), (24, "PCI_AD_1"), (25, "PCI_AD_0"), (26, "VCC")]:
    f(n, s)
# frame buffer data: lane A 27-45, B 46-63, C 64-82, D 83-102 (P, O and R agree)
fbd_pins = [27, 28, 29, 30, 31, 33, 34, 35, 36, 37, 38, 40, 42, 43, 44, 45,
            46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56, 58, 60, 61, 62, 63,
            64, 65, 66, 67, 68, 69, 71, 72, 73, 74, 75, 77, 79, 80, 81, 82,
            83, 84, 85, 86, 87, 88, 89, 90, 91, 93, 95, 97, 99, 100, 101, 102]
for i, p in enumerate(fbd_pins):
    alt = "D_%s[%d] (50SB)" % ("ABCD"[i // 16], i % 16)
    if 3 <= i <= 10:
        alt += ", RAMDAC D%d" % (i - 3)
    elif 11 <= i <= 13:
        alt += ", RAMDAC RS%d" % (i - 11)
    f(p, "FB_DATA_%d" % i, alt)
FBI_GND = [10, 23, 32, 41, 59, 70, 76, 92, 96, 112, 139, 150, 159, 173, 181, 193, 214, 227, 240]
FBI_VCC = [12, 21, 26, 39, 57, 78, 94, 98, 115, 145, 153, 171, 176, 191, 207, 210, 223, 229]
for p in FBI_GND:
    f(p, "GND")
for p in FBI_VCC:
    f(p, "VCC")
# FB address bank A (DRAMs of lanes A, B). Names = DRAM address pin reached (P, O);
# the 50SB replica numbers them by internal bit instead (A_AB[n]).
fa = {103: (8, 8), 104: (7, 0), 105: (6, 7), 106: (5, 1), 107: (4, 6), 108: (3, 2),
      109: (2, 5), 110: (1, 3), 111: (0, 4)}
for p, (pn, rn) in fa.items():
    f(p, "FB_ADDR_A%d" % pn, "A_AB[%d] (50SB)" % rn)
fb = {113: 8, 114: 7, 116: 6, 117: 5, 118: 4, 119: 3, 120: 2, 121: 1, 122: 0}
for p, b in fb.items():
    f(p, "FB_ADDR_B%d" % b, "A_CD[%d] (50SB)" % b)
f(123, "FB_WE"); f(124, "FB_RAS_B", "RAS_CD_0 (50SB)"); f(125, "FB_RAS_A", "RAS_AB_0 (50SB)")
f(126, "FB_CAS0", "FBI_CAS_A (50SB)"); f(127, "FB_CAS1", "FBI_CAS_B (50SB)")
f(128, "FB_CAS2", "FBI_CAS_C (50SB)"); f(129, "FB_CAS3", "FBI_CAS_D (50SB)"); f(130, "FB_OE")
tf = {131: 15, 132: 14, 133: 13, 134: 12, 135: 11, 136: 10, 137: 9, 138: 8, 142: 7, 143: 6,
      144: 5, 146: 4, 147: 3, 148: 2, 149: 1, 151: 0}
for p, b in tf.items():
    f(p, "TF_DATA_%d" % b)
f(140, "TF_VLD"); f(141, "TF_CLK"); f(152, "FT_STALL"); f(154, "TF_STALL")
ft = {155: 15, 156: 14, 157: 13, 158: 12, 160: 11, 161: 10, 162: 9, 163: 8, 164: 7,
      167: 6, 168: 5, 169: 4, 170: 3, 172: 2, 174: 1, 175: 0}
for p, b in ft.items():
    f(p, "FT_DATA_%d" % b)
f(165, "FT_CLK"); f(166, "FT_VLD"); f(177, "FT_ADDR_2"); f(178, "FT_ADDR_1"); f(179, "FT_ADDR_0")
f(180, "PCI_FIFO_STALL", "PCI_TFIFO_STALL (Obsidian)")
f(182, "DAC_HSYNC"); f(183, "DAC_VSYNC"); f(184, "DAC_BLANK"); f(185, "DAC_WR"); f(186, "DAC_RD")
dd = {187: 15, 188: 14, 189: 13, 190: 12, 192: 11, 194: 10, 195: 9, 196: 8, 197: 7, 198: 6,
      200: 5, 201: 4, 202: 3, 203: 2, 204: 1, 205: 0}
for p, b in dd.items():
    f(p, "DAC_DATA_%d" % b, "DAC_P%d (50SB)" % b)
f(199, "VID_CLK_SLAVE", "SLI_CLK (50SB)"); f(206, "DAC_DCLK", "DAC_PCLK (50SB)")
f(208, "VID_CLK_2X", "VIDEO_CLK (50SB)"); f(209, "PCI_CLK")
f(211, "GRX_CLK", "MEM_CLK (50SB)"); f(212, "VGA_PASS", "GPO_OUT_EN (50SB)")
for p, s in [(213, "PCI_AD_31"), (215, "PCI_AD_30"), (216, "PCI_AD_29"), (217, "PCI_AD_28"),
             (218, "PCI_AD_27"), (219, "PCI_AD_26"), (220, "PCI_AD_25"), (221, "PCI_AD_24"),
             (222, "PCI_CBE3"), (224, "PCI_IDSEL"), (225, "PCI_AD_23"), (226, "PCI_AD_22"),
             (228, "PCI_AD_21"), (230, "PCI_AD_20"), (231, "PCI_AD_19"), (232, "PCI_AD_18"),
             (233, "PCI_AD_17"), (234, "PCI_AD_16"), (235, "PCI_CBE2"), (236, "PCI_FRAME"),
             (237, "PCI_IRDY"), (238, "PCI_TRDY"), (239, "PCI_DEVSEL")]:
    f(p, s)
assert sorted(F) == list(range(1, 241)), set(range(1, 241)) - set(F)
for n, (s, a) in F.items():
    pin("FBI", n, s, a)

# =========================================================================== TMU
chip("TMU", "U12", "TMU", "3dfx 500-0004", "PQFP-208",
     "Texture Mapping Unit: owns the texture DRAM, gets commands from the FBI over the FT bus "
     "and returns textured pixels over the TF bus.", src="P, O, R")
T = {}
def t(n, name, alt=""): T[n] = (name, alt)
t(1, "FT_STALL_CASC"); t(2, "FT_ADDR_0"); t(3, "FT_ADDR_1"); t(4, "FT_ADDR_2")
for i, p in enumerate([6, 7, 8, 9, 10, 11, 12, 16, 17, 18, 19, 20, 22, 23, 24, 25]):
    t(p, "FT_DATA_%d" % i)
t(13, "FT_VLD"); t(14, "FT_CLK"); t(26, "TF_STALL"); t(28, "FT_STALL")
for i, p in enumerate([30, 32, 33, 34, 35, 36, 37, 38, 42, 44, 45, 46, 47, 48, 49, 50]):
    t(p, "TF_DATA_%d" % i)
t(40, "TF_CLK"); t(41, "TF_VLD")
# texture data groups: pins (P), letter used by the 50SB replica
grp = {0: ([52, 53, 54, 55, 56, 57, 59, 60, 61, 62, 64, 65, 66, 67, 69, 70], "A"),
       2: ([71, 72, 74, 75, 76, 77, 79, 80, 81, 82, 84, 85, 86, 87, 88, 89], "B"),
       1: ([90, 91, 92, 93, 94, 95, 97, 98, 100, 101, 103, 104, 105, 106, 107, 108], "C"),
       3: ([110, 111, 112, 113, 114, 115, 117, 118, 119, 120, 122, 123, 124, 125, 126, 127], "D")}
for g, (pl, rl) in grp.items():
    for i, p in enumerate(pl):
        t(p, "TEX_DATA_%d_%d" % (g, i), "D_%s[%d] (50SB)" % (rl, i))
t(129, "TEX_RAS0", "RAS[0] (50SB)"); t(130, "TEX_RAS1", "RAS[1] (50SB)")
t(131, "TEX_CAS0", "LCAS_1_3 (50SB)"); t(132, "TEX_CAS1", "UCAS_1_3 (50SB)")
t(134, "TEX_CAS2", "LCAS_2_4 (50SB)"); t(135, "TEX_CAS3", "UCAS_2_4 (50SB)"); t(136, "TEX_WE")
agrp = {0: ([138, 139, 141, 142, 144, 145, 146, 147, 149], "A"),
        2: ([150, 151, 152, 154, 155, 156, 157, 158, 160], "B"),
        1: ([161, 162, 164, 165, 166, 167, 168, 169, 171], "C"),
        3: ([172, 174, 175, 176, 177, 178, 179, 180, 182], "D")}
for g, (pl, rl) in agrp.items():
    for i, p in enumerate(pl):
        t(p, "TEX_ADDR_%d_%d" % (g, i), "A_%s[%d] (50SB)" % (rl, i))
TMU_GND = [5, 21, 29, 39, 51, 63, 68, 83, 99, 102, 121, 133, 137, 148, 159, 170, 181, 185, 198]
TMU_VCC = [15, 27, 31, 43, 58, 73, 78, 96, 109, 116, 128, 140, 143, 153, 163, 173, 183, 187, 203]
for p in TMU_GND:
    t(p, "GND")
for p in TMU_VCC:
    t(p, "VCC")
t(184, "TT_STALL"); t(186, "CLK")
for i, p in enumerate([188, 189, 190, 191, 192, 193, 194, 195, 199, 200, 201, 202, 204, 205, 206, 207]):
    t(p, "TT_DATA_%d" % i)
t(196, "TT_CLK"); t(197, "TT_VLD"); t(208, "RESET")
assert sorted(T) == list(range(1, 209)), set(range(1, 209)) - set(T)
for n, (s, a) in T.items():
    pin("TMU", n, s, a)

# =========================================================================== DRAM
DRAM_PINS = {1: "VCC", 2: "I/O0", 3: "I/O1", 4: "I/O2", 5: "I/O3", 6: "VCC", 7: "I/O4", 8: "I/O5",
             9: "I/O6", 10: "I/O7", 11: "NC", 12: "NC", 13: "WE#", 14: "RAS#", 15: "NC", 16: "A0",
             17: "A1", 18: "A2", 19: "A3", 20: "VCC", 21: "GND", 22: "A4", 23: "A5", 24: "A6",
             25: "A7", 26: "A8", 27: "OE#", 28: "UCAS#", 29: "LCAS#", 30: "NC", 31: "I/O8",
             32: "I/O9", 33: "I/O10", 34: "I/O11", 35: "GND", 36: "I/O12", 37: "I/O13",
             38: "I/O14", 39: "I/O15", 40: "GND"}
IO_PIN = [2, 3, 4, 5, 7, 8, 9, 10, 31, 32, 33, 34, 36, 37, 38, 39]
ADDR_PIN = [16, 17, 18, 19, 22, 23, 24, 25, 26]
UNCONF = "" if DRAM_REF_CONFIRMED else " Which U-number holds which lane is not confirmed yet."
for i, L in enumerate("ABCD"):
    chip("FB" + L, FB_REF[L], "FB " + L, "EM614163A 256K×16 EDO", "SOJ-40",
         "Frame buffer DRAM, lane %s: FB_DATA_%d–%d (MOJO2 lane %d). 512 KB." % (L, i * 16, i * 16 + 15, i)
         + UNCONF, src="D, O, R")
    for n, s in DRAM_PINS.items():
        pin("FB" + L, n, s)
for g in range(4):
    chip("TX%d" % g, TX_REF[g], "TEX %d" % g, "EM614163A 256K×16 EDO", "SOJ-40",
         "Texture DRAM holding TEX_DATA_%d_0–15 (TMU group %d, %s in the 50SB replica). 512 KB."
         % (g, g, "D_" + grp[g][1]) + UNCONF, src="D, O, R")
    for n, s in DRAM_PINS.items():
        pin("TX%d" % g, n, s)

# =========================================================================== RAMDAC ICS5342 (PLCC-68)
chip("DAC", "U10", "RAMDAC", "ICS5342-3 GENDAC", "PLCC-68",
     "Palette DAC plus two clock synthesisers: CLK1 = graphics/memory clock for FBI and TMU, "
     "CLK0 = video clock. Its register port shares frame buffer lines FB_DATA_3–13.", src="R, O")
D = {37: "RED", 38: "GREEN", 40: "BLUE", 11: "CLK1", 8: "CLK0", 6: "STROBE#",
     9: "CVDD", 27: "CVDD", 61: "CVDD", 41: "AVDD", 43: "DVDD", 50: "XVDD", 68: "SENSE#",
     10: "CGND", 26: "CGND", 60: "CGND", 47: "XGND", 36: "AGND", 44: "DGND", 2: "CS0", 3: "CS1",
     25: "MSW", 46: "VREF", 42: "RSET", 59: "PCLK", 5: "RD#", 22: "WR#", 7: "BLANK#",
     23: "RS0", 24: "RS1", 63: "RS2", 48: "XIN", 49: "XOUT"}
for i, p in enumerate([51, 52, 53, 54, 55, 56, 57, 58, 64, 65, 66, 67, 1, 4, 12, 13]):
    D[p] = "P%d" % i
for i, p in enumerate([14, 15, 16, 17, 18, 19, 20, 21]):
    D[p] = "D%d" % i
for p in [28, 29, 30, 31, 32, 33, 34, 35, 39, 45, 62]:
    D[p] = "NC"
assert sorted(D) == list(range(1, 69)), set(range(1, 69)) - set(D)
DALT = {2: "FS0 (Obsidian)", 3: "FS1 (Obsidian)", 8: "OUTCLKA", 11: "OUTCLKB", 62: "RESET on other DACs",
        45: "COMP on other DACs", 39: "AGND on other DACs", 25: "GND on other DACs"}
for n, s in D.items():
    pin("DAC", n, s, DALT.get(n, ""))

# =========================================================================== small parts
chip("SW", "U11", "VIDEO SW", "QS3384 (= PI5C3384)", "QSOP-24",
     "10-bit bus switch on the back of the card. VGA_PASS picks the picture: pass-through from the "
     "2D card (A0–A4 → B0–B4) or the 3dfx picture (A5–A9 → B5–B9).", side="back", src="P, D, R, M")
SWP = {1: ("BEA#", ""), 2: ("B0", "R.VGA2"), 3: ("A0", "R.PTHRU"), 4: ("A1", "G.PTHRU"),
       5: ("B1", "G.VGA2"), 6: ("B2", "B.VGA2"), 7: ("A2", "B.PTHRU"), 8: ("A3", "H.SYNC.PTHRU"),
       9: ("B3", "H.SYNC.VGA2"), 10: ("B4", "V.SYNC.VGA2"), 11: ("A4", "V.SYNC.PTHRU"),
       12: ("GND", ""), 13: ("BEB#", ""), 14: ("A5", "R.3DFX"), 15: ("B5", "R.VGA1"),
       16: ("B6", "G.VGA1"), 17: ("A6", "G.3DFX"), 18: ("A7", "B.3DFX"), 19: ("B7", "B.VGA1"),
       20: ("B8", "H.SYNC.VGA1"), 21: ("A8", "H.SYNC.3DFX"), 22: ("A9", "V.SYNC.3DFX"),
       23: ("B9", "V.SYNC.VGA1"), 24: ("VCC", "")}
for n, (s, a) in SWP.items():
    pin("SW", n, s, a)
chip("INV", "U3", "74F04", "74F04 hex inverter", "SO-14",
     "Inverter. Gate 1 makes BEB# from VGA_PASS (forum pinout). Other gates: unused or reset "
     "buffering, depending on the card (not traced on the Monster 3D).", src="P, M")
for n, s in {1: "1A", 2: "1Y", 3: "2A", 4: "2Y", 5: "3A", 6: "3Y", 7: "GND", 8: "4Y", 9: "4A",
             10: "5Y", 11: "5A", 12: "6Y", 13: "6A", 14: "VCC"}.items():
    pin("INV", n, s)
chip("XTAL", "Y1", "14.318", "14.31818 MHz crystal", "HC-49/S",
     "Reference crystal for the RAMDAC's clock synthesisers.", src="O, R, M")
pin("XTAL", 1, "X1"); pin("XTAL", 2, "X2")
VGA = {1: "RED", 2: "GREEN", 3: "BLUE", 4: "ID2", 5: "GND", 6: "RED_RET", 7: "GREEN_RET",
       8: "BLUE_RET", 9: "+5V/KEY", 10: "SYNC_GND", 11: "ID0", 12: "ID1/SDA", 13: "HSYNC",
       14: "VSYNC", 15: "ID3/SCL"}
chip("VOUT", "P1", "VGA OUT", "DE-15 (blue)", "DE-15", "To the monitor.", src="R, M")
chip("VIN", "P2", "VGA IN", "DE-15 (black)", "DE-15", "Input from the 2D card (pass-through cable).", src="R, M")
for c in ("VOUT", "VIN"):
    for n, s in VGA.items():
        pin(c, n, s)

# =========================================================================== PCI edge (5 V, 32 bit)
chip("PCI", "PCI", "edge", "PCI edge, 5 V, 32-bit", "edge",
     "Side B = component side (front), side A = solder side (back). Pin 1 is at the bracket end; "
     "the 5 V key sits at positions 50–51.", src="D, R")
PB = {1: "-12V", 2: "TCK", 3: "GND", 4: "TDO", 5: "+5V", 6: "+5V", 7: "INTB#", 8: "INTD#",
      9: "PRSNT1#", 10: "RSVD", 11: "PRSNT2#", 12: "GND", 13: "GND", 14: "RSVD", 15: "GND",
      16: "CLK", 17: "GND", 18: "REQ#", 19: "+5V(I/O)", 20: "AD31", 21: "AD29", 22: "GND",
      23: "AD27", 24: "AD25", 25: "+3.3V", 26: "C/BE3#", 27: "AD23", 28: "GND", 29: "AD21",
      30: "AD19", 31: "+3.3V", 32: "AD17", 33: "C/BE2#", 34: "GND", 35: "IRDY#", 36: "+3.3V",
      37: "DEVSEL#", 38: "GND", 39: "LOCK#", 40: "PERR#", 41: "+3.3V", 42: "SERR#", 43: "+3.3V",
      44: "C/BE1#", 45: "AD14", 46: "GND", 47: "AD12", 48: "AD10", 49: "GND", 52: "AD8",
      53: "AD7", 54: "+3.3V", 55: "AD5", 56: "AD3", 57: "GND", 58: "AD1", 59: "+5V(I/O)",
      60: "ACK64#", 61: "+5V", 62: "+5V"}
PA = {1: "TRST#", 2: "+12V", 3: "TMS", 4: "TDI", 5: "+5V", 6: "INTA#", 7: "INTC#", 8: "+5V",
      9: "RSVD", 10: "+5V(I/O)", 11: "RSVD", 12: "GND", 13: "GND", 14: "RSVD", 15: "RST#",
      16: "+5V(I/O)", 17: "GNT#", 18: "GND", 19: "RSVD", 20: "AD30", 21: "+3.3V", 22: "AD28",
      23: "AD26", 24: "GND", 25: "AD24", 26: "IDSEL", 27: "+3.3V", 28: "AD22", 29: "AD20",
      30: "GND", 31: "AD18", 32: "AD16", 33: "+3.3V", 34: "FRAME#", 35: "GND", 36: "TRDY#",
      37: "GND", 38: "STOP#", 39: "+3.3V", 40: "SDONE", 41: "SBO#", 42: "GND", 43: "PAR",
      44: "AD15", 45: "+3.3V", 46: "AD13", 47: "AD11", 48: "GND", 49: "AD9", 52: "C/BE0#",
      53: "+3.3V", 54: "AD6", 55: "AD4", 56: "GND", 57: "AD2", 58: "AD0", 59: "+5V(I/O)",
      60: "REQ64#", 61: "+5V", 62: "+5V"}
for n, s in PB.items():
    pin("PCI", "B%d" % n, s)
for n, s in PA.items():
    pin("PCI", "A%d" % n, s)

# =========================================================================== CONNECTIONS
fing = {}
for side, tab in (("B", PB), ("A", PA)):
    for n, s in tab.items():
        fing.setdefault(s, []).append(side + str(n))

def fbi_pin(name):
    return [p for p, (s, a) in F.items() if s == name][0]

def tmu_pin(name):
    return [p for p, (s, a) in T.items() if s == name][0]

# ---- PCI
for b in range(32):
    connect("PCI_AD%d" % b, [("FBI", fbi_pin("PCI_AD_%d" % b)), ("PCI", fing["AD%d" % b][0])],
            group=G_PCI, src="P, R, D")
for nm, fn, fg in [("PCI_CBE0", 15, "C/BE0#"), ("PCI_CBE1", 4, "C/BE1#"), ("PCI_CBE2", 235, "C/BE2#"),
                   ("PCI_CBE3", 222, "C/BE3#"), ("PCI_PAR", 2, "PAR"), ("PCI_FRAME", 236, "FRAME#"),
                   ("PCI_IRDY", 237, "IRDY#"), ("PCI_TRDY", 238, "TRDY#"), ("PCI_STOP", 1, "STOP#"),
                   ("PCI_DEVSEL", 239, "DEVSEL#")]:
    connect(nm, [("FBI", fn), ("PCI", fing[fg][0])], group=G_PCI, src="P, R, D")
connect("PCI_IDSEL", [("FBI", 224), ("PCI", "A26")],
        "Configuration select from the slot. The motherboard ties each slot's IDSEL to one AD line.",
        G_PCI, "P, R, D")
connect("PCI_CLK", [("FBI", 209), ("PCI", "B16")], "33 MHz PCI clock from the slot.", G_CLK, "P, O, R, D")
connect("PCI_RST", [("PCI", "A15"), ("FBI", 11), ("TMU", 208)],
        "Reset from the slot to FBI pin 11 and TMU pin 208. Both reference designs pass it through "
        "a buffer first (74LS04 pair in the Obsidian, 74AC244 in the 50SB), so on your card there "
        "may be a gate between the finger and the chips. Measure on both sides of it.", G_PCI, "P, O, R")
connect("+5V", [("PCI", p) for p in fing["+5V"] + fing["+5V(I/O)"]],
        "Card supply. The whole Voodoo1 runs on 5 V.", G_PWR, "D")
connect("GND", [("PCI", p) for p in fing["GND"]], "", G_GND, "D")
connect("PCI_3V3", [("PCI", p) for p in fing["+3.3V"]],
        "Slot 3.3 V. Not used by the Voodoo1 (5 V design); normally not connected on the card.", G_NC, "D")
UNUSED_NOTE = {"PRSNT1#": "Presence pin: tied on the card to report its power class.",
               "PRSNT2#": "Presence pin: tied on the card to report its power class.",
               "TDI": "JTAG: TDI is usually bridged to TDO on the card.",
               "TDO": "JTAG: TDI is usually bridged to TDO on the card.",
               "INTA#": "The Voodoo1 uses no interrupt."}
for s in ("-12V", "+12V", "TCK", "TDO", "TMS", "TDI", "TRST#", "INTA#", "INTB#", "INTC#", "INTD#",
          "REQ#", "GNT#", "LOCK#", "PERR#", "SERR#", "SDONE", "SBO#", "ACK64#", "REQ64#",
          "PRSNT1#", "PRSNT2#", "RSVD"):
    for p in fing[s]:
        connect("PCI_" + s.replace("#", "_N").replace("+", "P").replace("-", "M") + "_" + p,
                [("PCI", p)], UNUSED_NOTE.get(s, "Not used by the Voodoo1."), G_NC, "D")

# ---- supply pins
for p in FBI_VCC:
    connect("+5V", [("FBI", p)])
for p in FBI_GND:
    connect("GND", [("FBI", p)])
for p in TMU_VCC:
    connect("+5V", [("TMU", p)])
for p in TMU_GND:
    connect("GND", [("TMU", p)])
for c in ["FB" + L for L in "ABCD"] + ["TX%d" % g for g in range(4)]:
    connect("+5V", [(c, 1), (c, 6), (c, 20)])
    connect("GND", [(c, 21), (c, 35), (c, 40)])
    for n in (11, 12, 15, 30):
        connect("NC_%s_%d" % (c, n), [(c, n)], "Not connected (pin 15 is RAS1 on two-bank DRAM types).", G_NC, "D")
connect("+5V", [("SW", 24), ("INV", 14)]); connect("GND", [("SW", 12), ("INV", 7)])

# ---- frame buffer: FBI -> DRAM
for i in range(64):
    L = "ABCD"[i // 16]; b = i % 16
    connect("FB_DATA_%d" % i, [("FBI", fbd_pins[i]), ("FB" + L, IO_PIN[b])],
            "Direct in the 50SB replica; 100 Ω series termination per line in the Obsidian original.",
            G_FB, "P, O, R")
STRAP = {  # FB_ADDR_Ax (DRAM pin name) -> Obsidian strap level / function
    0: ("pull-up 4.7 kΩ", ""), 1: ("pull-up 4.7 kΩ", ""), 2: ("pull-up 4.7 kΩ", ""),
    3: ("pull-down 4.7 kΩ", "VGA pass-through"), 4: ("pull-down 4.7 kΩ (pull-up position empty)", "VGA_PASS reset value"),
    5: ("pull-down 4.7 kΩ", "hard-wired PCI address"), 6: ("pull-up 4.7 kΩ", "PCI multimedia device"),
    7: ("pull-down 4.7 kΩ", "VGA pass-through"), 8: ("pull-up 4.7 kΩ", "fast PCI device (fast DEVSEL)")}
for p, (pn, rn) in fa.items():
    lvl, fn = STRAP[pn]
    connect("FB_ADDR_A%d" % pn, [("FBI", p), ("FBA", ADDR_PIN[pn]), ("FBB", ADDR_PIN[pn])],
            "Address bank A (DRAMs of lanes A and B), DRAM pin A%d. Also a power-on strap: the FBI "
            "reads this line at reset. Obsidian: %s%s. Reading about 4.7 kΩ to +5 V or GND is normal."
            % (pn, lvl, (", " + fn) if fn else ""), G_FB, "P, O, R")
for p, b in fb.items():
    connect("FB_ADDR_B%d" % b, [("FBI", p), ("FBC", ADDR_PIN[b]), ("FBD", ADDR_PIN[b])],
            "Address bank B (DRAMs of lanes C and D), DRAM pin A%d. 47 Ω series in the Obsidian." % b,
            G_FB, "P, O, R")
for k, L in enumerate("ABCD"):
    connect("FB_CAS%d" % k, [("FBI", 126 + k), ("FB" + L, 28), ("FB" + L, 29)],
            "Drives UCAS# and LCAS# of lane %s's DRAM together. On the Monster 3D it runs through a "
            "100 Ω array (RP17/RP18, measured); 100 Ω array RA97 in the 50SB." % L, G_FB, "P, O, R, M")
connect("FB_RAS_A", [("FBI", 125), ("FBA", 14), ("FBB", 14)],
        "Row strobe for lanes A and B. Through RP17/RP18 (100 Ω) on the Monster 3D; 47 Ω in the 50SB.",
        G_FB, "P, O, R, M")
connect("FB_RAS_B", [("FBI", 124), ("FBC", 14), ("FBD", 14)],
        "Row strobe for lanes C and D. Through RP17/RP18 (100 Ω) on the Monster 3D; 47 Ω in the 50SB.",
        G_FB, "P, O, R, M")
connect("FB_WE", [("FBI", 123)] + [("FB" + L, 13) for L in "ABCD"],
        "Write enable for all four frame buffer DRAMs (0 Ω in the 50SB, 100 Ω in the Obsidian).", G_FB, "P, O, R")
connect("FB_OE", [("FBI", 130)] + [("FB" + L, 27) for L in "ABCD"],
        "Output enable for all four frame buffer DRAMs.", G_FB, "P, O, R")

# ---- texture memory: TMU -> DRAM
for g in range(4):
    for b in range(16):
        connect("TEX_DATA_%d_%d" % (g, b), [("TMU", grp[g][0][b]), ("TX%d" % g, IO_PIN[b])],
                "47 Ω series termination per line in the Obsidian.", G_TX, "P, O, R")
    for b in range(9):
        note = "DRAM pin A%d of TEX %d." % (b, g)
        if g == 0 and b < 5:
            note += (" Also a TMU power-on strap (memory type / TMU ID): 4.7 kΩ pull-up or pull-down, "
                     "so about 4.7 kΩ to +5 V or GND is normal.")
        connect("TEX_ADDR_%d_%d" % (g, b), [("TMU", agrp[g][0][b]), ("TX%d" % g, ADDR_PIN[b])],
                note, G_TX, "P, O, R")
connect("TEX_RAS0", [("TMU", 129)] + [("TX%d" % g, 14) for g in range(4)],
        "Row strobe for all four texture DRAMs.", G_TX, "P, O, R")
connect("TEX_RAS1", [("TMU", 130)], "Second texture bank (4 MB texture cards only). Unused here.", G_NC, "P, O, R")
connect("TEX_CAS0", [("TMU", 131), ("TX0", 29), ("TX1", 29)], "LCAS# (low byte) of TEX 0 and TEX 1.", G_TX, "P, O, R")
connect("TEX_CAS1", [("TMU", 132), ("TX0", 28), ("TX1", 28)], "UCAS# (high byte) of TEX 0 and TEX 1.", G_TX, "P, O, R")
connect("TEX_CAS2", [("TMU", 134), ("TX2", 29), ("TX3", 29)], "LCAS# (low byte) of TEX 2 and TEX 3.", G_TX, "P, O, R")
connect("TEX_CAS3", [("TMU", 135), ("TX2", 28), ("TX3", 28)], "UCAS# (high byte) of TEX 2 and TEX 3.", G_TX, "P, O, R")
connect("TEX_WE", [("TMU", 136)] + [("TX%d" % g, 13) for g in range(4)],
        "Write enable for all four texture DRAMs (split into two buffered copies in the Obsidian).", G_TX, "P, O, R")
connect("GND", [("TX%d" % g, 27) for g in range(4)])   # texture DRAM OE# tied low (O, R)

# ---- FBI <-> TMU
for b in range(16):
    connect("FT_DATA_%d" % b, [("FBI", fbi_pin("FT_DATA_%d" % b)), ("TMU", tmu_pin("FT_DATA_%d" % b))],
            "FBI → TMU command bus. 47 Ω arrays in the 50SB (RA49–RA54).", G_FT, "P, R")
    connect("TF_DATA_%d" % b, [("FBI", fbi_pin("TF_DATA_%d" % b)), ("TMU", tmu_pin("TF_DATA_%d" % b))],
            "TMU → FBI pixel bus, direct.", G_FT, "P, R")
for b in range(3):
    connect("FT_ADDR_%d" % b, [("FBI", fbi_pin("FT_ADDR_%d" % b)), ("TMU", tmu_pin("FT_ADDR_%d" % b))],
            "FBI → TMU, 47 Ω array in the 50SB.", G_FT, "P, R")
connect("FT_CLK", [("FBI", 165), ("TMU", 14)], "FBI → TMU bus clock, 47 Ω array in the 50SB.", G_CLK, "P, R")
connect("FT_VLD", [("FBI", 166), ("TMU", 13)], "FBI → TMU data valid, 47 Ω array in the 50SB.", G_FT, "P, R")
connect("TF_CLK", [("FBI", 141), ("TMU", 40)], "TMU → FBI bus clock, 100 Ω series in the 50SB (R222).", G_CLK, "P, R")
connect("TF_VLD", [("FBI", 140), ("TMU", 41)], "TMU → FBI data valid.", G_FT, "P, R")
connect("TF_STALL", [("FBI", 154), ("TMU", 26)], "FBI tells the TMU to hold its output (0 Ω, R223 in the 50SB).", G_FT, "P, R")
connect("FT_STALL", [("FBI", 152), ("TMU", 28)], "TMU tells the FBI to hold the command bus.", G_FT, "P, R")
connect("TMU_FT_STALL_CASC", [("TMU", 1)],
        "Stall input from a cascaded second TMU. Pulled to a fixed level on single-TMU cards.", G_NC, "P, R")
for n in [184, 196, 197] + [p for p, (s, a) in T.items() if s.startswith("TT_DATA")]:
    connect("TMU_" + T[n][0], [("TMU", n)],
            "Cascade port to a second TMU. Unused on single-TMU cards (4.7 kΩ pull-ups in the 50SB).", G_NC, "P, R")
connect("PCI_FIFO_STALL", [("FBI", 180)],
        "Status output. 4.7 kΩ pull-down in both reference designs.", G_STRAP, "P, O, R")

# ---- clocks
connect("GRX_CLK", [("DAC", 11), ("FBI", 211), ("TMU", 186)],
        "Graphics / memory clock from RAMDAC CLK1. Each branch has its own 47 Ω series resistor "
        "(DAC → FBI and DAC → TMU), so expect about 47 Ω from the DAC to either chip and about 94 Ω "
        "FBI to TMU. 16 MHz during init, about 50 MHz in games.", G_CLK, "P, O, R")
connect("VID_CLK", [("DAC", 8), ("FBI", 208)],
        "Video clock (CLK0, twice the dot clock) from the RAMDAC to the FBI, 47 Ω series. The 50SB "
        "buffers it for SLI.", G_CLK, "P, O, R")
connect("DAC_DCLK", [("FBI", 206), ("DAC", 59)],
        "Pixel clock FBI → RAMDAC PCLK, small series resistor (33 Ω Obsidian, 47 Ω 50SB).", G_CLK, "P, O, R")
connect("VID_CLK_SLAVE", [("FBI", 199)], "SLI slave clock input. Unused on single cards.", G_NC, "P, R")
connect("XTAL_X1", [("DAC", 48), ("XTAL", 1)],
        "Crystal to RAMDAC XIN. Which crystal leg goes to XIN is not traced (the crystal has no polarity). "
        "Load capacitors to GND next to the crystal (C5/C6 on the Monster 3D, 22 pF in the Obsidian).",
        G_CLK, "O, R, M")
connect("XTAL_X2", [("DAC", 49), ("XTAL", 2)], "Crystal to RAMDAC XOUT.", G_CLK, "O, R, M")

# ---- RAMDAC
for b in range(16):
    connect("DAC_DATA_%d" % b, [("FBI", [p for p, v in dd.items() if v == b][0]),
                                ("DAC", [p for p, s in D.items() if s == "P%d" % b][0])],
            "Pixel bus FBI → RAMDAC (0 Ω arrays RA98–RA101 in the 50SB).", G_DAC, "P, O, R")
for k in range(8):
    connect("FB_DATA_%d" % (3 + k), [("DAC", 14 + k)],
            "Shared line: also RAMDAC register data D%d. Both schematics agree." % k)
for k, dp in enumerate([23, 24, 63]):
    connect("FB_DATA_%d" % (11 + k), [("DAC", dp)],
            "Shared line: also RAMDAC register select RS%d%s." % (k, " (47 Ω, R136 in the 50SB)" if k == 2 else ""))
connect("DAC_RD", [("FBI", 186), ("DAC", 5)], "RAMDAC register read strobe.", G_DAC, "P, O, R")
connect("DAC_WR", [("FBI", 185), ("DAC", 22)], "RAMDAC register write strobe.", G_DAC, "P, O, R")
connect("DAC_BLANK", [("FBI", 184), ("DAC", 7)], "Blanking from the FBI.", G_DAC, "P, O, R")
connect("DAC_STROBE", [("DAC", 6)], "Unused input, 470 Ω pull-up to CVDD.", G_STRAP, "O, R")
connect("DAC_CS0", [("DAC", 2)], "Strap: 470 Ω to GND.", G_STRAP, "R")
connect("DAC_CS1", [("DAC", 3)], "Strap: 470 Ω to GND.", G_STRAP, "R")
connect("GND", [("DAC", 25)])   # MSW strapped to GND (R); GND pin on the generic Obsidian DAC
connect("DAC_VREF", [("DAC", 46)], "Voltage reference, 0.1 µF to GND.", G_DAC, "O, R")
connect("DAC_RSET", [("DAC", 42)], "Sets the DAC output current: 141 Ω to GND (1 %).", G_DAC, "O, R")
connect("DAC_SENSE", [("DAC", 68)], "Monitor sense output, unused.", G_NC, "O, R")
connect("DAC_CVDD", [("DAC", 9), ("DAC", 27), ("DAC", 61)],
        "Clock-synthesiser and digital supply: 5 V through a ferrite bead, with 2.2 µF / 0.1 µF / 10 nF "
        "decoupling (50SB).", G_PWR, "O, R")
connect("DAC_AVDD", [("DAC", 41), ("DAC", 43)],
        "Analog DAC supply (AVDD + DVDD): 5 V through its own ferrite bead.", G_PWR, "O, R")
connect("DAC_XVDD", [("DAC", 50)], "Crystal oscillator supply: 5 V through its own ferrite bead.", G_PWR, "O, R")
for n in (10, 26, 60, 47, 36, 44):
    connect("GND", [("DAC", n)])
for n in [p for p, s in D.items() if s == "NC"]:
    connect("NC_DAC_%d" % n, [("DAC", n)], "Not connected on the ICS5342 (50SB)." +
            {62: " Other RAMDACs use it as RESET (Obsidian).", 45: " Other RAMDACs use it as COMP.",
             39: " AGND on other RAMDACs."}.get(n, ""), G_NC, "R, O")

# ---- video path
connect("DAC_RED", [("DAC", 37), ("SW", 14)], "Analog red from the RAMDAC, 75 Ω to GND.", G_VID, "P, R")
connect("DAC_GREEN", [("DAC", 38), ("SW", 17)], "Analog green from the RAMDAC, 75 Ω to GND.", G_VID, "P, R")
connect("DAC_BLUE", [("DAC", 40), ("SW", 18)], "Analog blue from the RAMDAC, 75 Ω to GND.", G_VID, "P, R")
connect("HSYNC_3DFX", [("FBI", 182), ("SW", 21)], "3dfx horizontal sync. Series resistor (100 Ω) and "
        "possibly a buffer on the way.", G_VID, "P, R")
connect("VSYNC_3DFX", [("FBI", 183), ("SW", 22)], "3dfx vertical sync. Series resistor (100 Ω) and "
        "possibly a buffer on the way.", G_VID, "P, R")
connect("VGA_PASS", [("FBI", 212), ("SW", 1), ("INV", 1)],
        "FBI output that picks the picture source. Drives BEA# (pass-through half) directly and "
        "BEB# (3dfx half) through the inverter.", G_VID, "P")
connect("VGA_PASS_N", [("INV", 2), ("SW", 13)], "Inverted VGA_PASS → BEB#.", G_VID, "P")
for n in (3, 4, 5, 6, 8, 9, 10, 11, 12, 13):
    connect("U3_%d" % n, [("INV", n)], "Not traced on the Monster 3D (spare gate or reset buffer).", G_NC, "M")
for nm, a, bvga2, bvga1, pin_ in [("RED", 3, 2, 15, 1), ("GREEN", 4, 5, 16, 2), ("BLUE", 7, 6, 19, 3),
                                  ("HSYNC", 8, 9, 20, 13), ("VSYNC", 11, 10, 23, 14)]:
    connect(nm + "_IN", [("VIN", pin_), ("SW", a)], "From the 2D card (P2).", G_VID, "P, R, M")
    connect(nm + "_OUT", [("SW", bvga2), ("SW", bvga1), ("VOUT", pin_)],
            "To the monitor (P1). Both switch outputs meet here; the 50SB adds a ferrite bead "
            "and ESD diodes on the way to the connector.", G_VID, "P, R, M")
for n in (4, 11, 12, 15):
    connect("VGA_ID_%d" % n, [("VIN", n), ("VOUT", n)], "Monitor ID / DDC, passed straight through "
            "(ferrite bead in the 50SB).", G_VID, "R")
for n in (5, 6, 7, 8, 10):
    connect("GND", [("VIN", n), ("VOUT", n)])
connect("VGA_5V", [("VIN", 9), ("VOUT", 9)], "+5 V / key pin, often unused.", G_NC, "R")

# =========================================================================== cross-check
X = xcheck.append
X({"level": "same", "where": "FBI pins 209 / 210",
   "text": "209 = PCI_CLK, 210 = VCC in the forum image, the Obsidian schematic (VCC list …207, 210, 223…) "
           "and the 50SB replica. (An earlier version of this page wrongly reported a conflict here.)"})
X({"level": "same", "where": "FBI power pins",
   "text": "VCC and GND lists of the forum image match the Obsidian schematic exactly "
           "(VCC 12 21 26 39 57 78 94 98 115 145 153 171 176 191 207 210 223 229; "
           "GND 10 23 32 41 59 70 76 92 96 112 139 150 159 173 181 193 214 227 240)."})
X({"level": "same", "where": "FBI frame buffer data, address, RAS/CAS/WE/OE",
   "text": "All 64 data pins, 18 address pins and the 7 control pins agree in all three sources. "
           "Obsidian sheet 36: FB_TCAS0 → DRAM of FB_DATA 0–15, TCAS1 → 16–31, TCAS2 → 32–47, TCAS3 → 48–63; "
           "the replica agrees (CAS_A → U9 …)."})
X({"level": "note", "where": "FB_CAS0 / FB_CAS1 colours in the forum image",
   "text": "The coloured boxes in the FBI image pair FB_CAS0 with 'FB MEM DATA 2' and FB_CAS1 with 'DATA 1'. "
           "Both schematics say CAS0 → FB_DATA 0–15 and CAS1 → 16–31. The board view follows the schematics.",
   "check": "Beep FBI pin 126 to pin 28 of the lane A DRAM."})
X({"level": "same", "where": "FBI address pins 103–111 (FB_ADDR_A)",
   "text": "The image and the Obsidian name each pin after the DRAM address pin it reaches (pin 104 → A7). "
           "The replica names it after the FBI's internal bit (104 = A_AB[0]) and scrambles it back at the "
           "DRAM. The physical connection is the same: pin 111 → DRAM pin 16 (A0) … pin 103 → pin 26 (A8)."})
X({"level": "note", "where": "Power-on straps on FB_ADDR_A",
   "text": "The Obsidian (sheet 34) puts 4.7 kΩ pull-ups/downs on FB_ADDR_A0–A8 and lists A3 VGA pass-through, "
           "A4 VGA_PASS reset value, A5 hard-wired PCI address, A6 multimedia device, A7 VGA pass-through, "
           "A8 fast PCI device. The replica's strap sheet numbers them by internal bit and gives some "
           "bits different functions. Both agree that the lines carry straps and that A8 (pin 103) is "
           "fast DEVSEL. Your card may stuff different values."})
X({"level": "same", "where": "TMU pin names",
   "text": "All 208 pins of the forum image checked against the replica: FT/TF buses, four texture data "
           "groups, address groups, RAS/CAS/WE, cascade port, CLK 186, RESET 208, and the VCC/GND lists."})
X({"level": "same", "where": "TMU texture groups",
   "text": "Image TEX_DATA_0/1/2/3 = replica D_A / D_C / D_B / D_D (pins 52–70, 90–108, 71–89, 110–127). "
           "Same pins, different letters. Address groups likewise."})
X({"level": "same", "where": "TMU CAS lines",
   "text": "Obsidian sheet 42: TEX DRAM 0 and 1 get LCAS = TCAS0, UCAS = TCAS1; DRAM 2 and 3 get "
           "LCAS = TCAS2, UCAS = TCAS3. The replica (LCAS_1_3, UCAS_1_3, LCAS_2_4, UCAS_2_4) agrees. "
           "Texture DRAM OE# is tied to GND in both."})
X({"level": "same", "where": "DRAM pinout",
   "text": "EM614163A (Monster 3D) and AS4C256K16E0 have the same SOJ-40 pinout; it matches the DRAM "
           "symbols in both schematics."})
X({"level": "note", "where": "RAMDAC",
   "text": "Pin functions follow the replica's ICS5342-3 symbol. The Obsidian uses a generic 68-pin DAC "
           "symbol with a few differences (25 = GND, 39 = AGND, 45 = COMP, 62 = RESET); on the ICS5342 "
           "those are MSW (tied to GND) and three unused pins. Both: D0–D7 = FB_DATA_3–10, RS0–RS2 = "
           "FB_DATA_11–13, P0–P15 = DAC_DATA_0–15, CLK1 = graphics clock, CLK0 = video clock."})
X({"level": "same", "where": "Video switch",
   "text": "The forum PI5C3384 labels match the replica (U5, 3384Q): A = sources (pass-through input, "
           "RAMDAC, syncs), B = the monitor connector. On the Monster 3D it is U11, a QS3384, on the back."})
X({"level": "same", "where": "PCI edge",
   "text": "The replica names the sides C (component) and S (solder): C27 = AD23 = B27, so side B is the "
           "component side. All AD/CBE/control fingers match the PCI pinout."})
X({"level": "note", "where": "Monster 3D designators",
   "text": "Chip positions and U-numbers come from photos of a Diamond Monster 3D. Which frame buffer DRAM "
           "(U9, U6, U8, U7) carries which lane, and which texture DRAM (U15, U16, U14, U13) which TMU group, "
           "is a guess from left to right until someone beeps it out.",
   "check": "Beep DRAM pin 2 against FBI 27 / 46 / 64 / 83 (lanes A–D) and TMU 52 / 90 / 71 / 110 (groups 0–3)."})

# =========================================================================== layout (Monster 3D)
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
FB_X = {"A": 1335, "B": 1487, "C": 1640, "D": 1792}
TX_X = {0: 1287, 1: 1460, 2: 1630, 3: 1802}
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
    "ghost": {"ref": "U11", "x": 557, "y": 445, "w": 40, "h": 88},   # where U11 sits, seen through
    "silk": [
        {"t": "VOODOO GRAPHICS", "x": 535, "y": 180, "s": 28, "b": 1},
        {"t": "MOJO2 BOARD VIEW", "x": 535, "y": 215, "s": 15},
    ],
}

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

# =========================================================================== MOJO2 cross-reference
mojo = {}
for i in range(64):
    lane, b = i // 16, i % 16
    col = "red" if b >= 11 else "green" if b >= 5 else "blue"
    mojo["FB_DATA_%d" % i] = ("MOJO2 frame buffer lane %d bit %d (%s bit %d of the RGB565 pixel). "
                              "CPU writes carry lanes 0+2 on AD0–15 and lanes 1+3 on AD16–31."
                              % (lane, b, col, b - (11 if b >= 11 else 5 if b >= 5 else 0)))
for b in range(32):
    lanes = "lanes 0+2 bit %d" % b if b < 16 else "lanes 1+3 bit %d" % (b - 16)
    mojo["PCI_AD%d" % b] = "MOJO2 test 3b exercises AD2–AD27. In CPU-written pixel data this line is %s." % lanes
mojo["GRX_CLK"] = "MOJO2 section 2 reads the graphics clock PLL back."

# best probe point: the part that is easiest to reach with a probe
PRIO = {"PCI": 0, "FBA": 1, "FBB": 1, "FBC": 1, "FBD": 1, "TX0": 1, "TX1": 1, "TX2": 1, "TX3": 1,
        "VIN": 2, "VOUT": 2, "XTAL": 2, "INV": 3, "SW": 4, "DAC": 4, "TMU": 5, "FBI": 6}
BIG = ("+5V", "GND")
out_nets = {}
for nm, e in nets.items():
    pins = [[c, p] for c, p in e["pins"]]
    best = None
    if len(pins) > 1 and nm not in BIG:
        best = sorted(pins, key=lambda x: PRIO.get(x[0], 9))[0]
    grp_ = e["group"] or (G_FB if nm.startswith("FB_") else G_NC)
    out_nets[nm] = {"pins": pins, "note": e["note"], "group": grp_, "best": best,
                    "mojo": mojo.get(nm, ""), "src": e["src"]}

# every pin belongs to exactly one net
owner = {}
for nm, e in out_nets.items():
    for c, p in e["pins"]:
        assert (c, p) not in owner, ("pin in two nets", (c, p), owner[(c, p)], nm)
        owner[(c, p)] = nm
missing = [(c, p) for c in chips for p in chips[c]["pins"] if (c, p) not in owner]
assert not missing, missing
for c in chips:
    for p, d in chips[c]["pins"].items():
        d["net"] = owner[(c, p)]
assert set(layout) == set(chips), set(chips) ^ set(layout)

SOURCES = {
    "P": "Forum pinout images (vogons.org t=97332): FBI 500-0003, TMU 500-0004, PI5C3384",
    "O": "Obsidian GE schematics, Quantum3D / Midway 1996",
    "R": "Obsidian 50SB Pro Replica schematic by ZX-C64",
    "D": "Datasheets: EM614163A, PI5C3384, PCI 2.x connector pinout",
    "M": "Diamond Monster 3D photos and checks on a real card",
}

data = {"chips": chips, "nets": out_nets, "xcheck": xcheck, "layout": layout, "board": board,
        "parts": parts, "sources": SOURCES,
        "refs_confirmed": DRAM_REF_CONFIRMED}

if __name__ == "__main__":
    npins = sum(len(c["pins"]) for c in chips.values())
    multi = sum(1 for n in out_nets.values() if len(n["pins"]) > 1)
    print("chips", len(chips), "pins", npins, "nets", len(out_nets), "multi-pin nets", multi)
    for nm in ("FB_DATA_23", "PCI_AD23", "GRX_CLK", "FB_ADDR_A7", "PCI_CLK", "FB_CAS0", "TEX_CAS1"):
        print(nm, out_nets[nm]["pins"], "best", out_nets[nm]["best"])
