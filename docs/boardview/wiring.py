"""Memory wiring of the known cards: load and check docs/wiring/*.csv.

One CSV row = one memory data line of one card. Everything that names a memory
chip or pin (the C table for MOJO2, NETLIST.TXT, the board view) comes from
here, so a correction is made once, in the CSV.

  python3 wiring.py      only runs the checks

Checks per card:
  * 128 lines, every net exactly once, every 3dfx chip pin and every memory
    chip pin exactly once
  * the 3dfx chip pin is the one the FBI / TMU pinout gives for that net
  * the memory pin really is that I/O of a 256K x 16 SOJ-40 DRAM
  * each group of 16 lines sits on one chip, eight chips in all
  * TEX byte rule: the texture DRAMs have separate LCAS / UCAS, so the bits of
    one byte must stay together in one byte of the chip. (The frame buffer
    DRAMs have both CAS pins tied together: any order would be allowed.)

How well a card is traced ("traced") is counted from the rows, not typed in:
  2 = all 128 lines measured, 1 = at least one line of each memory chip measured
  (the chip names are sure, the other lines are assumed straight), 0 = neither
"""
import csv, json, os

HERE = os.path.dirname(os.path.abspath(__file__))
WDIR = os.path.join(HERE, "..", "wiring")

# I/O0..15 of a 256K x 16 DRAM in SOJ-40
IO_PIN = [2, 3, 4, 5, 7, 8, 9, 10, 31, 32, 33, 34, 36, 37, 38, 39]
# FB_DATA_0..63 at the FBI (500-0003)
FBI_PIN = [27, 28, 29, 30, 31, 33, 34, 35, 36, 37, 38, 40, 42, 43, 44, 45,
           46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56, 58, 60, 61, 62, 63,
           64, 65, 66, 67, 68, 69, 71, 72, 73, 74, 75, 77, 79, 80, 81, 82,
           83, 84, 85, 86, 87, 88, 89, 90, 91, 93, 95, 97, 99, 100, 101, 102]
# TEX_DATA_<group>_0..15 at the TMU (500-0004)
TMU_PIN = [[52, 53, 54, 55, 56, 57, 59, 60, 61, 62, 64, 65, 66, 67, 69, 70],
           [90, 91, 92, 93, 94, 95, 97, 98, 100, 101, 103, 104, 105, 106, 107, 108],
           [71, 72, 74, 75, 76, 77, 79, 80, 81, 82, 84, 85, 86, 87, 88, 89],
           [110, 111, 112, 113, 114, 115, 117, 118, 119, 120, 122, 123, 124, 125, 126, 127]]


def _net(name):
    """'FB_DATA_17' -> ('FBI', 1, 1);  'TEX_DATA_2_5' -> ('TMU', 2, 5)"""
    p = name.split("_")
    if name.startswith("FB_DATA_") and len(p) == 3:
        return "FBI", int(p[2]) // 16, int(p[2]) % 16
    if name.startswith("TEX_DATA_") and len(p) == 4:
        return "TMU", int(p[2]), int(p[3])
    raise ValueError("unknown net " + name)


def load(card):
    path = os.path.join(WDIR, card["lines"])
    rows = list(csv.DictReader(open(path, encoding="utf-8", newline="")))
    err = []
    seen, chip_pins, dram_pins = set(), set(), set()
    pin = {"FBI": [[0] * 16 for _ in range(4)], "TMU": [[0] * 16 for _ in range(4)]}
    ref = {"FBI": [set() for _ in range(4)], "TMU": [set() for _ in range(4)]}
    line = {}
    for r in rows:
        who, grp, bit = _net(r["net"])
        cp, dp = int(r["chip_pin"]), int(r["dram_pin"])
        if not (0 <= grp < 4 and 0 <= bit < 16):
            err.append("%s: no such line" % r["net"]); continue
        want = FBI_PIN[grp * 16 + bit] if who == "FBI" else TMU_PIN[grp][bit]
        if r["chip_name"] != who: err.append("%s: chip %s, expected %s" % (r["net"], r["chip_name"], who))
        if cp != want: err.append("%s: %s pin %d, the pinout says %d" % (r["net"], who, cp, want))
        if r["net"] in seen: err.append("%s twice" % r["net"])
        if (who, cp) in chip_pins: err.append("%s pin %d twice" % (who, cp))
        if (r["dram"], dp) in dram_pins: err.append("%s pin %d twice" % (r["dram"], dp))
        seen.add(r["net"]); chip_pins.add((who, cp)); dram_pins.add((r["dram"], dp))
        if dp not in IO_PIN: err.append("%s: %s pin %d is not a data pin" % (r["net"], r["dram"], dp))
        elif r["dram_signal"] != "I/O%d" % IO_PIN.index(dp):
            err.append("%s: %s pin %d is I/O%d, not %s" % (r["net"], r["dram"], dp, IO_PIN.index(dp), r["dram_signal"]))
        pin[who][grp][bit] = dp
        ref[who][grp].add(r["dram"])
        line[r["net"]] = r
    if len(seen) != 128: err.append("%d of 128 lines" % len(seen))
    for who in ref:
        for g in range(4):
            if len(ref[who][g]) != 1: err.append("%s group %d on chips %s" % (who, g, sorted(ref[who][g])))
    allref = [c for who in ref for s in ref[who] for c in s]
    if len(set(allref)) != 8: err.append("%d different memory chips, expected 8" % len(set(allref)))
    if not err:
        for g in range(4):
            for lo in (0, 8):
                half = {IO_PIN.index(pin["TMU"][g][lo + k]) // 8 for k in range(8)}
                if len(half) != 1:
                    err.append("TEX byte rule: TEX_DATA_%d_%d-%d spread over both bytes of the chip" % (g, lo, lo + 7))
    if err:
        raise SystemExit("%s: wiring data wrong:\n  " % card["lines"] + "\n  ".join(err))
    done = [r["dram"] for r in line.values() if r["reading"] != "assumed"]
    traced = 2 if len(done) == 128 else 1 if len(set(done)) == 8 else 0
    out = dict(card)
    out.update(traced=traced, measured=len(done))
    out.update(fb_ref=[s.pop() for s in ref["FBI"]], tx_ref=[s.pop() for s in ref["TMU"]],
               fb_pin=pin["FBI"], tx_pin=pin["TMU"], line=line)
    return out


def load_all():
    j = json.load(open(os.path.join(WDIR, "cards.json"), encoding="utf-8"))
    banks = j["tmu_banks"]
    assert [b["bank"] for b in banks] == [0, 1, 2, 3], "tmu_banks: banks 0-3 in order"
    for b in banks:
        assert b["sure"] in ("confirmed", "inferred", "open"), b
        assert (len(b["groups"]) == 1) == (b["sure"] != "open"), ("open = several groups", b)
    assert {g for b in banks for g in b["groups"]} == {0, 1, 2, 3}, "tmu_banks: a group is missing"
    cards = [load(c) for c in j["cards"]]
    assert j["default_view"] in [c["id"] for c in cards]
    return {"default": j["default_view"], "cards": cards, "banks": banks}


def c_table(W):
    """src/wiretab.h: the same data for MOJO2 (included by src/wiring.c only)."""
    def row(v, n=16):
        return ",\n".join("          " + ", ".join("%3d" % x for x in v[i:i + n]) for i in range(0, len(v), n))
    flat = lambda g: [x for r in g for x in r]
    q = lambda v: ", ".join('"%s"' % x for x in v)
    straight = IO_PIN * 4
    o = ["/* GENERATED by docs/boardview/build.py from docs/wiring/ - do not edit.",
         "   Memory wiring of the known cards. Card 0 = not chosen: chips are named by",
         "   FB-A..D / bank, data bits straight (bit n = I/O n) as in both reference designs. */",
         "", "/* FBI pin of FB_DATA_0..63, TMU pin of TEX_DATA_<group>_0..15 */",
         "static const unsigned char w_fbi_pin[64] = {", row(FBI_PIN) + " };",
         "static const unsigned char w_tmu_pin[64] = {", row(flat(TMU_PIN)) + " };", "",
         "/* TMU data group(s) that can hold texel bank 0..3 (bit mask), and how sure:",
         "   2 = confirmed on a card, 1 = inferred, 0 = open. A property of the TMU, so",
         "   it holds for every card. */",
         "static const unsigned char w_bank_groups[4] = { %s };" % ", ".join(
             "0x%X" % sum(1 << g for g in b["groups"]) for b in W["banks"]),
         "static const unsigned char w_bank_sure[4] = { %s };" % ", ".join(
             {"confirmed": "2", "inferred": "1", "open": "0"}[b["sure"]] for b in W["banks"]), "",
         "static const CardWiring w_card[] = {",
         '    { "unknown", "not chosen", 0,', '      { "", "", "", "" }, { "", "", "", "" },',
         "      {", row(straight) + " },", "      {", row(straight) + " } },"]
    for c in W["cards"]:
        o += ['    { "%s", "%s", %d,' % (c["id"], c["short"], c["traced"]),
              "      { %s }, { %s }," % (q(c["fb_ref"]), q(c["tx_ref"])),
              "      {   /* DRAM pin of FB_DATA_0..63 */", row(flat(c["fb_pin"])) + " },",
              "      {   /* DRAM pin of TEX_DATA_<group>_0..15 */", row(flat(c["tx_pin"])) + " } },"]
    o += ["};", "#define W_CARDS ((int)(sizeof(w_card) / sizeof(w_card[0])))", ""]
    return "\n".join(o)


if __name__ == "__main__":
    W = load_all()
    for c in W["cards"]:
        print("%-10s OK: 128 lines, FB %s, TEX %s, %d measured, traced = %d"
              % (c["id"], c["fb_ref"], c["tx_ref"], c["measured"], c["traced"]))
