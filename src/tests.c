/*
 * MOJO2 - the tests
 */
#include "mojo2.h"

Results R;

#define PRE_RGB 0x3060C0UL      /* pre-paint colour: never produced by the TMU tests */

static FxU16 rotl16(FxU16 v, int n)
{
    n &= 15;
    return (FxU16)((v << n) | (v >> ((16 - n) & 15)));
}

static FxU32 mix32(FxU32 x)
{
    x ^= x >> 7;
    x *= 0x9E3779B1UL;
    x ^= x >> 15;
    x *= 0x85EBCA6BUL;
    x ^= x >> 13;
    return x;
}

static FxU16 hash16(FxU32 key) { FxU32 m = mix32(key); return (FxU16)(m ^ (m >> 16)); }

/* ---- bridge analysis: which written bit does a wrong bit copy? ---- */
typedef struct { unsigned long err[32]; unsigned long fol[32][32]; unsigned long words, ones[32]; } Bridge;
static Bridge BB;

static void bridge_clear(void) { memset(&BB, 0, sizeof(BB)); }

static void bridge_add(FxU32 wrote, FxU32 got)
{
    FxU32 x = wrote ^ got;
    int k, j;
    if (!x || BB.words > 400000UL) return;
    BB.words++;
    for (j = 0; j < 32; j++) BB.ones[j] += (wrote >> j) & 1;
    for (k = 0; k < 32; k++)
        if ((x >> k) & 1) {
            FxU32 gb = (got >> k) & 1;
            BB.err[k]++;
            for (j = 0; j < 32; j++)
                if (j != k && ((wrote >> j) & 1) == gb) BB.fol[k][j]++;
        }
}

/* prints findings, returns 1 and the first victim/driver pair if found.
   g_bridge_neutral: say only WHAT is copied, not where (4b decides that) */
static int g_bridge_neutral = 0;
static int bridge_report(const char *bus, int *victim, int *driver)
{
    int k, j, found = 0;
    for (k = 0; k < 32; k++) {
        int best = -1;
        unsigned long bc = 0;
        if (BB.err[k] < 16) continue;
        /* a partner must have held both values in the failing words: a bit
           that is always 0 (not tested) would "match" every lost 1 */
        for (j = 0; j < 32; j++)
            if (BB.fol[k][j] > bc && BB.ones[j] * 20 >= BB.words && BB.ones[j] * 20 <= BB.words * 19) {
                bc = BB.fol[k][j]; best = j;
            }
        if (best >= 0 && bc * 100 >= BB.err[k] * 98) {
            if (g_bridge_neutral)
                out("    bit %d of the 32-bit word takes the value of bit %d in %lu of %lu\n"
                    "    errors -> %s%d copies %s%d (where it happens: see the verdict below)\n",
                    k, best, bc, BB.err[k], bus, k, bus, best);
            else
                out("    bit %d of the 32-bit word takes the value of bit %d in %lu of %lu\n"
                    "    errors -> %s%d is pulled to %s%d: leak/short between these two lines\n",
                    k, best, bc, BB.err[k], bus, k, bus, best);
            if (!found) { *victim = k; *driver = best; }
            found = 1;
        }
    }
    return found;
}

static int npat16(FxU16 *p)
{
    int i, n = 0;
    for (i = 0; i < 16; i++) p[n++] = (FxU16)(1u << i);
    for (i = 0; i < 16; i++) p[n++] = (FxU16)~(1u << i);
    p[n++] = 0x0000; p[n++] = 0xFFFF; p[n++] = 0x5555; p[n++] = 0xAAAA;
    p[n++] = 0x3333; p[n++] = 0xCCCC;
    return n;
}

static void chip_table(const char *what, FxU16 *s0, FxU16 *s1)
{
    int l;
    out("    DRAM chip   %-26s %-26s\n", "bits stuck/reading 0", "bits stuck/reading 1");
    out("                RRRRR GGGGGG BBBBB           RRRRR GGGGGG BBBBB\n");
    for (l = 0; l < 4; l++) {
        char a[24], b[24];
        bits16(a, s0[l]); bits16(b, s1[l]);
        outa((s0[l] | s1[l]) ? A_FAIL : A_NORM, "    %-10s  %s  (%04x)   %s  (%04x)\n",
             fb_name(l), a, s0[l], b, s1[l]);
    }
    out("    (bit 15 left, '.' = good, '1' = wrong.  %s)\n", what);
}

/* classify the error masks: one chip / the two chips of one CPU half / all */
static void bitlist(char *o, FxU16 m)
{
    int b, first = 1;
    *o = 0;
    for (b = 15; b >= 0; b--)
        if (m & (1u << b)) { sprintf(o + strlen(o), first ? "%d" : ",%d", b); first = 0; }
}

static void chip_classify(FxU16 *m)
{
    FxU16 one[4] = { 0, 0, 0, 0 }, p02 = 0, p13 = 0, all = 0, oth = 0;
    char bl[64];
    int b, l;
    for (b = 15; b >= 0; b--) {
        int set = 0, cnt = 0;
        FxU16 bit = (FxU16)(1u << b);
        for (l = 0; l < 4; l++) if (m[l] & bit) { set |= 1 << l; cnt++; }
        if (!cnt) continue;
        if (cnt == 1) { for (l = 0; l < 4; l++) if (set & (1 << l)) one[l] |= bit; }
        else if (set == 0x5) p02 |= bit;
        else if (set == 0xA) p13 |= bit;
        else if (cnt == 4) all |= bit;
        else oth |= bit;
    }
    for (l = 0; l < 4; l++)
        if (one[l]) {
            bitlist(bl, one[l]);
            out("    %s only, bit(s) %s\n      -> that DRAM's data pin(s), the trace, a via, a series resistor\n"
                "         or the FBI pin of that line\n", fb_name(l), bl);
        }
    if (p02) { bitlist(bl, p02); out("    FB-A + FB-C (every even pixel), bit(s) %s\n      -> low half of the 32-bit write: PCI AD bit(s) %s\n", bl, bl); }
    if (p13) { bitlist(bl, p13); out("    FB-B + FB-D (every odd pixel), bit(s) %s\n      -> high half of the 32-bit write: PCI AD bit(s) +16\n", bl); }
    if (all) { bitlist(bl, all); out("    all four chips, bit(s) %s\n      -> common path, not one DRAM: FBI memory controller / PCI data path\n", bl); }
    if (oth) { bitlist(bl, oth); out("    several chips, bit(s) %s\n      -> more than one chip: look for a short or a shared trace\n", bl); }
}

/* 2.9c: a test that cannot run says so and leaves its results at "not run"
   (ran = 0), so SUMMARY, HEALTH and RESULT do not count it as a failure. */
static int skipped(void)
{
    if (g_dead) { warnl("skipped (the card stopped answering)\n"); return 1; }
    if (R.init.pass) return 0;
    warnl(pci_bus < 0 ? "skipped (no Voodoo on the PCI bus)\n" : "skipped (init failed)\n");
    return 1;
}

/* A test stopped with ESC before it found an error proves nothing: neither
   PASS (sections 4 and 7 up to 2.14) nor FAIL (section 4d: "0 of 0 cells
   wrong", frame buffer memory 69%). It counts as not run. Errors found
   before the ESC are real, those tests stay FAIL. */
static void not_run(TR *t)
{
    t->ran = t->pass = 0;
    infol("stopped before the end, no error up to there: counts as NOT RUN\n");
}

/* ===================================================================== */
void t_pci(void)
{
    FxU32 id, cmd, cls, bar, lat, irq, ie, sn0, sn1, st;
    hr("1  PCI bus");
    R.pci.ran = 1;
    if (!pci_find_3dfx()) out("  no 3dfx devices on the PCI bus\n");
    if (pci_bus < 0) {
        if (!R.pci_ndev) {
            res(0, "no PCI device answers at all, not even the chipset: MOJO2 cannot\n"
                   "         read PCI configuration space here. Run it from plain DOS (no\n"
                   "         EMM386/QEMM, no Windows). This says nothing about the card yet.\n");
        } else if (R.pci_other_id && !R.pci_near_bits) {
            res(0, "no Voodoo Graphics (121A:0001) found. The 3dfx card at %d:%02d is a\n"
                   "         %s (%04lx:%04lx). MOJO2 is made for the first Voodoo\n"
                   "         (Voodoo1) only and cannot test this card.\n", R.pci_other_bus,
                R.pci_other_dev, pci_other_name(), (unsigned long)(R.pci_other_id & 0xFFFF),
                (unsigned long)(R.pci_other_id >> 16));
        } else if (R.pci_near_bits) {
            FxU32 x = R.pci_near_id ^ 0x0001121AUL;
            int ad;
            res(0, "no Voodoo Graphics (121A:0001), but %d:%02d answers as %04lx:%04lx,\n"
                   "         %d bit(s) off the Voodoo's ID: probably the Voodoo itself with a\n"
                   "         broken PCI AD line (if that is really another card in this PC,\n"
                   "         ignore this):\n", R.pci_near_bus, R.pci_near_dev,
                (unsigned long)(R.pci_near_id & 0xFFFF), (unsigned long)(R.pci_near_id >> 16),
                R.pci_near_bits);
            for (ad = 0; ad < 32; ad++)
                if ((x >> ad) & 1)
                    out("         AD%d reads %d (should be %d): finger %s, FBI pin %d\n", ad,
                        (int)((R.pci_near_id >> ad) & 1), (int)((0x0001121AUL >> ad) & 1),
                        pci_pin(ad), pci_fbi_pin(ad));
        } else {
            res(0, "no Voodoo Graphics (121A:0001) found. %d other device(s) answer, so\n"
                   "         PCI access works: the Voodoo does not answer at all. Check\n"
                   "         seating, PCI slot, 5V; see DIAGNOSIS.\n", R.pci_ndev);
        }
        return;
    }
    id = pci_rd(pci_bus, pci_dev, 0, 0x00);
    cmd = pci_rd(pci_bus, pci_dev, 0, 0x04);
    cls = pci_rd(pci_bus, pci_dev, 0, 0x08);
    lat = pci_rd(pci_bus, pci_dev, 0, 0x0C);
    bar = pci_rd(pci_bus, pci_dev, 0, 0x10);
    irq = pci_rd(pci_bus, pci_dev, 0, 0x3C);
    ie  = pci_rd(pci_bus, pci_dev, 0, 0x40);
    sn0 = pci_rd(pci_bus, pci_dev, 0, 0x44);
    sn1 = pci_rd(pci_bus, pci_dev, 0, 0x48);
    out("  Voodoo at bus %d dev %d   id %08lx  rev %lu  class %06lx\n", pci_bus, pci_dev,
        (unsigned long)id, (unsigned long)(cls & 0xFF), (unsigned long)(cls >> 8));
    out("  command %04lx  status %04lx  latency %lu  BAR0 %08lx  irq %08lx\n",
        (unsigned long)(cmd & 0xFFFF), (unsigned long)(cmd >> 16),
        (unsigned long)((lat >> 8) & 0xFF), (unsigned long)bar, (unsigned long)irq);
    out("  initEnable(40) %08lx  busSnoop0(44) %08lx  busSnoop1(48) %08lx\n",
        (unsigned long)ie, (unsigned long)sn0, (unsigned long)sn1);
    st = cmd >> 16;
    R.pci_status_before = st;
    R.pci.pass = 1;
    if (bar & 1) { res(0, "BAR0 is an I/O BAR - config space reads look corrupted\n"); R.pci.pass = 0; }
    R.pci_nobar = 0;
    if ((bar & 0xFFFFFFF0UL) == 0) {
        res(0, "BAR0 not assigned by the BIOS: the Voodoo has no memory address\n");
        out("         Usually the PC, not the card: with \"PnP OS installed\" set to Yes some\n"
            "         BIOSes leave this to Windows. DIAGNOSIS says what to try.\n");
        R.pci.pass = 0; R.pci_nobar = 1;
    }
    if (st & 0xF900) {
        warnl("PCI status error bits already set at start:%s%s%s%s%s\n",
              (st & 0x8000) ? " PARITY-ERROR" : "", (st & 0x4000) ? " SERR" : "",
              (st & 0x2000) ? " MASTER-ABORT" : "", (st & 0x1000) ? " TARGET-ABORT(rx)" : "",
              (st & 0x0800) ? " TARGET-ABORT(tx)" : "");
        out("         (cleared now; checked again at the end)\n");
    }
    pci_wr(pci_bus, pci_dev, 0, 0x04, (cmd & 0xFFFF) | 0xF9000000UL);
    if (R.pci.pass) res(1, "PCI configuration space readable, BAR0 assigned\n");
}

void t_pci_after(void)
{
    FxU32 st;
    if (pci_bus < 0) return;
    st = pci_rd(pci_bus, pci_dev, 0, 0x04) >> 16;
    R.pci_status_after = st;
    if (st & 0x8000)
        res(0, "PCI 'detected parity error' set during the tests: a PCI AD/PAR line\n"
               "         between slot and FBI is marginal (edge contacts, corrosion near the\n"
               "         gold fingers, series resistors).\n");
    if (st & 0x4000) res(0, "PCI SERR# was signalled during the tests\n");
    if (st & 0x1800) warnl("PCI target abort flagged during the tests (status %04lx)\n",
                           (unsigned long)st);
}

/* ===================================================================== */
static const char *dacname(int t)
{
    switch (t) {
    case SST_FBI_DACTYPE_ATT: return "AT&T ATT20C409";
    case SST_FBI_DACTYPE_ICS: return "ICS ICS5342";
    case SST_FBI_DACTYPE_TI:  return "TI TVP3409";
    }
    return "not detected";
}

/* Read back the graphics clock PLL from the ICS5342: did 3dfx's 16 MHz
   programming actually take? f = 14.318 * (M+2) / ((N+2) * 2^P) */
static int g_saw4, g_sizing_mixed;

/* the same for the TI TVP3409 and the AT&T ATT20C409, which share one register
   set. 3dfx puts the graphics clock into BD0-BD2 and selects it in CC:
   f = 14.318 * (M+2) / ((N+2) * 2^P). Returns the clock, 0 = not readable. */
static double gclk_read_indexed(FxU32 r[4])
{
    static const FxU8 idx[4] = { SST_DACREG_INDEX_BD0, SST_DACREG_INDEX_BD1,
                                 SST_DACREG_INDEX_BD2, SST_DACREG_INDEX_CC };
    int i, ok = sst1InitDacIndexedEnable(sstbase, 1) != FXFALSE;
    for (i = 0; i < 4; i++) {
        r[i] = 0xFF;
        if (!ok) continue;
        DAC_INDEXWRADDR(idx[i]);
        r[i] = DAC_INDEXRD() & 0xFF;
    }
    sst1InitDacIndexedEnable(sstbase, 0);
    if (!ok || (r[0] == r[1] && r[1] == r[2] && r[2] == r[3])) return 0;
    return 14.31818 * ((r[0] & 0x7F) + 2) / (((r[1] & 0x3F) + 2) * (double)(1 << (r[1] >> 6)));
}

static void gclk_report_indexed(void)
{
    FxU32 r[4];
    double f = gclk_read_indexed(r);
    if (f == 0) {
        infol("graphics clock: PLL registers not readable on this DAC - ignored\n");
        return;
    }
    out("  graphics clock readback: BD0-2 %02lx/%02lx/%02lx = %.1f MHz\n"
        "    clock control %02lx -> memory clock from %s\n",
        (unsigned long)r[0], (unsigned long)r[1], (unsigned long)r[2], f, (unsigned long)r[3],
        (r[3] & 0xB) == 0xB ? "BD" : "another setting");
    if (f < 14.0 || f > 18.0 || (r[3] & 0xB) != 0xB)
        res(0, "the DAC does not hold the 16 MHz graphics clock 3dfx init asked for:\n"
               "         the write did not take (DAC data/control lines, DAC power)\n");
}

static void gclk_report(void)
{
    FxU32 i1, i2, m, np, ctl, g1m, g1np;
    double f0, f1;
    if (R.dac_type == SST_FBI_DACTYPE_TI || R.dac_type == SST_FBI_DACTYPE_ATT) {
        gclk_report_indexed();
        return;
    }
    if (R.dac_type != SST_FBI_DACTYPE_ICS) return;
    sst1InitIdleFBINoNOP(sstbase);
    i1 = IGET(sst->fbiInit1); i2 = IGET(sst->fbiInit2);
    ISET(sst->fbiInit1, i1 | SST_VIDEO_RESET);
    ISET(sst->fbiInit2, i2 & ~SST_EN_DRAM_REFRESH);
    sst1InitIdleFBINoNOP(sstbase);
    pci_wr(pci_bus, pci_dev, 0, 0x40, SST_INITWR_EN | SST_FBIINIT23_REMAP);
    sst1InitIdleFBINoNOP(sstbase);
    sst1InitDacWr(sstbase, SST_DACREG_ICS_PLLADDR_RD, SST_DACREG_ICS_PLLADDR_GCLK0);
    m  = sst1InitDacRd(sstbase, SST_DACREG_ICS_PLLADDR_DATA) & 0xFF;
    np = sst1InitDacRd(sstbase, SST_DACREG_ICS_PLLADDR_DATA) & 0xFF;
    sst1InitDacWr(sstbase, SST_DACREG_ICS_PLLADDR_RD, SST_DACREG_ICS_PLLADDR_GCLK1);
    g1m  = sst1InitDacRd(sstbase, SST_DACREG_ICS_PLLADDR_DATA) & 0xFF;
    g1np = sst1InitDacRd(sstbase, SST_DACREG_ICS_PLLADDR_DATA) & 0xFF;
    sst1InitDacWr(sstbase, SST_DACREG_ICS_PLLADDR_RD, SST_DACREG_ICS_PLLADDR_CTRL);
    ctl = sst1InitDacRd(sstbase, SST_DACREG_ICS_PLLADDR_DATA) & 0xFF;
    sst1InitDacRd(sstbase, SST_DACREG_ICS_PLLADDR_DATA);
    pci_wr(pci_bus, pci_dev, 0, 0x40, SST_INITWR_EN | SST_PCI_FIFOWR_EN);
    sst1InitIdleFBINoNOP(sstbase);
    ISET(sst->fbiInit1, i1);
    ISET(sst->fbiInit2, i2);
    sst1InitIdleFBINoNOP(sstbase);
    f0 = 14.31818 * ((m & 0x7F) + 2) / (((np & 0x1F) + 2) * (double)(1 << ((np >> 5) & 3)));
    f1 = 14.31818 * ((g1m & 0x7F) + 2) / (((g1np & 0x1F) + 2) * (double)(1 << ((g1np >> 5) & 3)));
    out("  graphics clock readback: GCLK0 %02lx/%02lx = %.1f MHz  GCLK1 %02lx/%02lx = %.1f MHz\n"
        "    PLL ctrl %02lx -> memory clock from %s\n",
        (unsigned long)m, (unsigned long)np, f0, (unsigned long)g1m, (unsigned long)g1np, f1,
        (unsigned long)ctl, (ctl & SST_DACREG_ICS_PLLCTRL_CLK1SEL) ? "GCLK1" : "GCLK0");
    if (m == 0xFF && np == 0xFF) {
        infol("PLL registers read FF: not readable here (emulator) - ignored\n");
        return;
    }
    {
        double fu = (ctl & SST_DACREG_ICS_PLLCTRL_CLK1SEL) ? f1 : f0;
        if (fu < 14.0 || fu > 18.0)
            res(0, "graphics clock is %.1f MHz, 3dfx init asked for 16 MHz: the DAC PLL\n"
                   "         write did not take (DAC data/control lines, DAC power, 14.318 MHz ref)\n", fu);
    }
}

/* 16-bit LFB access exactly like 3dfx fbiMemSize() */
static FxU16 lfb16(int x, int y)
{
    return *(volatile FxU16 *)((FxU8 *)sstbase + 0x400000 + (x << 1) + (y << 11));
}
static void lfb16w(int x, int y, FxU16 v)
{
    *(volatile FxU16 *)((FxU8 *)sstbase + 0x400000 + (x << 1) + (y << 11)) = v;
}

static int sd_line(const char *buf, int chip, int x, int y, FxU16 want, FxU16 got, FxU16 got2,
                   FxU16 *bad_or, int *chips, int count)
{
    char b[20];
    FxU16 d = (FxU16)(want ^ got);
    int bx = x & ~3, i, bad = d || got != got2;
    /* one line, < 80 columns: where, chip, wrote -> read twice, verdict,
       the pixels x & ~3 .. +3 around it (this one = ****) */
    out("    %-5s (%3d,%3d) FB-%c  %04x -> %04x %04x  %s  near", buf, x, y, 'A' + chip,
        want, got, got2, bad ? (count ? "WRONG" : "no   ") : "ok   ");
    for (i = 0; i < 4; i++) {
        if (bx + i == x) out(" ****");
        else out(" %04x", lfb16(bx + i, y));
    }
    out("\n");
    if (!count) return 0;
    if (d) {
        bits16(b, d);
        out("          wrong bits %s (%s)\n", b,
            (got & d) == d ? "read 1 instead of 0" : (got & d) == 0 ? "read 0 instead of 1" : "mixed");
        *bad_or |= d;
        *chips |= 1 << chip;
        return 1;
    }
    if (got != got2) { out("          second read differs: unstable read\n"); return 1; }
    return 0;
}

/* Repeat the pixel checks of 3dfx fbiMemSize() (2 MB and 1 MB paths) and
   show what was actually read, so a 0 MB result can be explained. */
static void sizing_detail(int saw4)
{
    FxU32 i0 = IGET(sst->fbiInit0), i1 = IGET(sst->fbiInit1), i2 = IGET(sst->fbiInit2);
    FxU16 r[4], r2[4], bor = 0, z1, z2, z1b, z2b;
    int nbad = 0, chips = 0, l, ok4;
    ISET(sst->fbiInit0, i0 & ~SST_MEM_FIFO_EN);
    ISET(sst->fbiInit2, i2 | SST_EN_DRAM_REFRESH);
    sst1InitIdleFBI(sstbase);
    ISET(sst->fbzColorPath, SST_CC_MONE);
    ISET(sst->fogMode, 0x0);
    ISET(sst->fbzMode, SST_RGBWRMASK | SST_ZAWRMASK | SST_DRAWBUFFER_FRONT);
    sst1InitIdleFBI(sstbase);
    /* 4 MB check: Z buffer of an 800x600 layout lies in the upper 2 MB */
    out("  3dfx sizing pixels  (wrote -> read twice; 'near' = pixels next to it)\n");
    sst1InitSetResolution(sstbase, &SST_VREZ_800X600_60, 1);
    px_layout(&SST_VREZ_800X600_60);
    sst1InitIdleFBI(sstbase);
    ISET(sst->lfbMode, SST_LFB_ZZ | SST_LFB_WRITEFRONTBUFFER | SST_LFB_READDEPTHABUFFER);
    sst1InitIdleFBI(sstbase);
    lfb16w(128, 100, 0xdead); lfb16w(0, 0, 0x0); lfb16w(798, 599, 0xffff);
    lfb16w(200, 200, 0x55aa); lfb16w(20, 20, 0xffff); lfb16w(400, 400, 0x0);
    sst1InitIdleFBI(sstbase);
    z1 = lfb16(128, 100); z1b = lfb16(128, 100);
    z2 = lfb16(200, 200); z2b = lfb16(200, 200);
    ok4 = z1 == 0xdead && z2 == 0x55aa;
    out("   4 MB check (Z buffer, upper 2 MB):\n");
    nbad += sd_line("Z", px_chip(2, 128, 100), 128, 100, 0xdead, z1, z1b, &bor, &chips, saw4);
    nbad += sd_line("Z", px_chip(2, 200, 200), 200, 200, 0x55aa, z2, z2b, &bor, &chips, saw4);
    if (!saw4)
        out("     %s\n", ok4 ? "passes now although 3dfx said less: intermittent?"
                           : "'no' = normal for a 2 MB frame buffer (no upper 2 MB)");
    out("   2 MB check, then 1 MB check:\n");
    sst1InitSetResolution(sstbase, &SST_VREZ_640X480_60, 0);
    px_layout(&SST_VREZ_640X480_60);
    ISET(sst->lfbMode, SST_LFB_565 | SST_LFB_WRITEFRONTBUFFER | SST_LFB_READFRONTBUFFER);
    sst1InitIdleFBI(sstbase);
    lfb16w(50, 100, 0xdead); lfb16w(0, 0, 0x0); lfb16w(638, 479, 0xffff);
    ISET(sst->lfbMode, SST_LFB_565 | SST_LFB_WRITEBACKBUFFER | SST_LFB_READFRONTBUFFER);
    sst1InitIdleFBI(sstbase);
    lfb16w(178, 436, 0xaa55); lfb16w(20, 20, 0x0); lfb16w(400, 400, 0xffff);
    sst1InitIdleFBI(sstbase);
    r[0] = lfb16(50, 100); r2[0] = lfb16(50, 100);
    nbad += sd_line("front", px_chip(0, 50, 100), 50, 100, 0xdead, r[0], r2[0], &bor, &chips, 1);
    ISET(sst->lfbMode, SST_LFB_565 | SST_LFB_READBACKBUFFER);
    sst1InitIdleFBI(sstbase);
    r[1] = lfb16(178, 436); r2[1] = lfb16(178, 436);
    nbad += sd_line("back", px_chip(1, 178, 436), 178, 436, 0xaa55, r[1], r2[1], &bor, &chips, 1);
    ISET(sst->lfbMode, SST_LFB_565 | SST_LFB_WRITEFRONTBUFFER | SST_LFB_READFRONTBUFFER);
    sst1InitIdleFBI(sstbase);
    lfb16w(10, 10, 0xdead); lfb16w(8, 8, 0x0); lfb16w(340, 340, 0xffff);
    lfb16w(100, 200, 0x5a5a); lfb16w(66, 0, 0x0); lfb16w(360, 360, 0xffff);
    sst1InitIdleFBI(sstbase);
    r[2] = lfb16(10, 10); r2[2] = lfb16(10, 10);
    nbad += sd_line("front", px_chip(0, 10, 10), 10, 10, 0xdead, r[2], r2[2], &bor, &chips, 1);
    r[3] = lfb16(100, 200); r2[3] = lfb16(100, 200);
    nbad += sd_line("front", px_chip(0, 100, 200), 100, 200, 0x5a5a, r[3], r2[3], &bor, &chips, 1);
    ISET(sst->lfbMode, SST_LFB_565 | SST_LFB_READBACKBUFFER);
    ISET(sst->fbiInit0, i0);
    ISET(sst->fbiInit1, i1);
    ISET(sst->fbiInit2, i2);
    sst1InitIdleFBI(sstbase);
    if (!nbad) {
        if (R.fb_mb_3dfx == 0)
            warnl("all sizing pixels correct now, but 3dfx sizing failed before:\n"
                  "         the fault comes and goes (marginal joint / leak, heat, pressure)\n");
        return;
    }
    if (r[0] == 0xFFFF && r[1] == 0xFFFF && r[2] == 0xFFFF && r[3] == 0xFFFF)
        out("    every read is FFFF: the DRAMs do not drive the bus at all\n"
            "    -> RAS/CAS/OE/WE from the FBI, DRAM power, or FBI memory clock\n");
    else if (!(r[0] | r[1] | r[2] | r[3]))
        out("    every read is 0000: nothing written arrives / DRAMs not driving\n");
    else {
        char b[20];
        out("    chips with wrong bits:");
        for (l = 0; l < 4; l++) if (chips & (1 << l)) out("  %s", fb_name(l));
        bits16(b, bor);
        out("\n    bits wrong anywhere: %s\n", b);
        if ((bor & ~0x0080) == 0)
            out("    only bit 7 -> the same I/O7 fault the memory test found\n");
        else
            out("    other bits than bit 7 fail here: the fault has spread or moved.\n"
                "    Run test 2 now to see the full pattern while it is in this state.\n");
    }
}

static void sst_env_report(void);

void t_init_info(void)
{
    int ok;
    FxU32 f3;
    hr("2  Init (3dfx sst1InitRegisters, TMU auto-detect skipped)");
    R.init.ran = 1;
    if (pci_bus < 0) { warnl("skipped (no Voodoo on the PCI bus)\n"); R.init.ran = 0; return; }
    ok = hw_open();
    if (!sstbase) { res(0, "could not map the board\n"); return; }
    out("  fbiInit0..4 = %08lx %08lx %08lx %08lx %08lx\n",
        (unsigned long)IGET(sst->fbiInit0), (unsigned long)IGET(sst->fbiInit1),
        (unsigned long)IGET(sst->fbiInit2), (unsigned long)IGET(sst->fbiInit3),
        (unsigned long)IGET(sst->fbiInit4));
    out("  "); print_status(rdstat());
    out("  before init (left by the last program / power-on): status %08lx\n"
        "    fbiInit0..4 = %08lx %08lx %08lx %08lx %08lx\n", (unsigned long)g_pre[5],
        (unsigned long)g_pre[0], (unsigned long)g_pre[1], (unsigned long)g_pre[2],
        (unsigned long)g_pre[3], (unsigned long)g_pre[4]);
    out("    (%s, DRAM refresh %s)\n",
        (g_pre[1] & SST_VIDEO_RESET) ? "video unit in reset = 3dfx shutdown state"
                                     : "video unit not in reset",
        (g_pre[2] & SST_EN_DRAM_REFRESH) ? "on" : "off");
    R.dac_type = (int)sst1CurrentBoard->fbiDacType;
    R.fbi_rev = (int)sst1CurrentBoard->fbiRevision;
    f3 = IGET(sst->fbiInit3);
    R.fbi_cfg = (f3 & SST_FBI_MEM_TYPE) >> SST_FBI_MEM_TYPE_SHIFT;
    if (*cfg_badcard()) warnl("MOJO2.CFG: CARD=%s is not a card MOJO2 knows\n", cfg_badcard());
    if (card_known())
        out("  chip names and pins: %s%s\n", card_name(),
            card_traced() == 2 ? " (wiring traced on a real card)" :
            card_traced() ? " (chips measured on a real card)" : " (assumed, marked '?')");
    else out("  chip names and pins: card not chosen (menu C, then W), so chips are named\n"
             "    by lane / bank\n");
    if (g_replaced)
        infol("MOJO2.CFG says these parts were replaced: %s\n", replaced_text());
    if (g_reworked || g_cold)
        infol("MOJO2.CFG: reworked %s;\n         %s\n", reworked_nice(), cold_nice());
    out("  FBI revision %d (%s)   FBI strap/config %lu   DAC: %s\n", R.fbi_rev,
        R.fbi_rev == 2 ? ".5 micron" : R.fbi_rev == 1 ? ".6 micron" : "?",
        (unsigned long)R.fbi_cfg, dacname(R.dac_type));
    out("  VGA pass-through power-on bit %s, regulator flag %lu\n",
        (f3 & SST_FBI_VGA_PASS_POWERON) ? "set" : "clear",
        (unsigned long)sst1CurrentBoard->fbiRegulatorPresent);
    if (sst1HangCount) {
        res(0, "%lu idle loop(s) timed out inside 3dfx init, last status %08lx\n",
            (unsigned long)sst1HangCount, (unsigned long)sst1HangStatus);
        out("         FBI did not go idle: FBI clock, FBI power, frame buffer DRAM.\n");
    }
    if (!ok) {
        res(0, "sst1InitRegisters failed (details in M2INIT.LOG)\n");
        if (R.dac_type > 2)
            out("         The DAC was not detected: DAC data lines D0-D7 / DAC power.\n");
        return;
    }
    res(1, "board initialised (graphics clock 16 MHz, as during detection)\n");
    R.init.pass = 1;
    g_guard = 1;                        /* from here on a hang leaves for main() */
    gclk_report();
    /* 3dfx's own frame buffer sizing (same as mojo's 'FBI Memory').
       mojo runs it up to 5 times (retry loop in sst1InitFillDeviceInfo)
       and shows the last result; we do the same and count. */
    sst_env_report();
    if (getenv("SST_FBIMEM_SIZE"))
        warnl("SST_FBIMEM_SIZE=%s is set: 3dfx sizing just returns that value\n",
              getenv("SST_FBIMEM_SIZE"));
    {
        int t, cnt[5] = {0, 0, 0, 0, 0}, mb = 0;
        for (t = 0; t < 5; t++) {
            sst1InitGetFbiInfo(sstbase, sst1CurrentBoard);
            mb = (int)sst1CurrentBoard->fbiMemSize;
            if (mb >= 0 && mb <= 4) cnt[mb]++;
            if (t == 0) R.fb_mb_3dfx = mb;
        }
        out("  3dfx FBI memory sizing: %d MB   SLI detect: %lu\n", R.fb_mb_3dfx,
            (unsigned long)sst1CurrentBoard->sstSliDetect);
        out("  5 tries: 4 MB x%d  2 MB x%d  1 MB x%d  0 MB x%d\n",
            cnt[4], cnt[2], cnt[1], cnt[0]);
        if (cnt[0] && cnt[0] < 5)
            warnl("sizing result changes between tries: intermittent fault\n");
        if (R.fb_mb_3dfx == 0) R.fb_mb_3dfx = cnt[4] ? 4 : cnt[2] ? 2 : cnt[1] ? 1 : 0;
        g_saw4 = cnt[4] > 0;
        /* SST_FBIMEM_SIZE can force any number: only 0-4 have a counter */
        g_sizing_mixed = R.fb_mb_3dfx >= 0 && R.fb_mb_3dfx <= 4 && cnt[R.fb_mb_3dfx] < 5;
        R.fb_sizing_mixed = g_sizing_mixed || R.fb_mb_3dfx == 0;
    }
    sizing_detail(g_saw4);
    if (R.fb_mb_3dfx == 0) res(0, "3dfx frame buffer sizing found no working memory\n");
    else res(1, "3dfx frame buffer sizing found %d MB%s\n", R.fb_mb_3dfx,
             g_sizing_mixed ? " (not every try)" : "");
    g_fb_banked = R.fb_mb_3dfx == 4 && !opt.nobank;
    if (R.fb_mb_3dfx == 4)
        out("  4 MB frame buffer = two DRAM banks: tests run with DRAM banking %s\n"
            "  (%s)\n", g_fb_banked ? "ON" : "OFF",
            g_fb_banked ? "like 3dfx's video init and every game; /NOBANK turns it off"
                        : "/NOBANK - a mode games never use: errors here may be harmless");
    hw_reinit();
    {   /* 2.9b: 3dfx's texture sizing right away (what mojo shows as "TMU 0
           RAM"), for the menu header. Reads back through the frame buffer,
           so after hw_reinit (banked layout on 4 MB). Section 7 repeats it. */
        FxU32 tsz = 0;
        R.tex_mb_start = 0;
        if (sst1InitGetTmuMemory(sstbase, sst1CurrentBoard, 0, &tsz) && tsz >= 1 && tsz <= 4)
            R.tex_mb_start = (int)tsz;
        recover();
        r_reset_state();
        if (R.tex_mb_start)
            out("  3dfx texture memory sizing: %d MB%s (section 7 tests every texel)\n", R.tex_mb_start,
                getenv("SST_TMUMEM_SIZE") ? " - forced by SST_TMUMEM_SIZE" : "");
        else
            out("  3dfx texture memory sizing: no answer (section 6 / 7 will tell why)\n");
    }
    g_guard = 0;
}

/* ===================================================================== */
/* walk patterns through one DAC register: write, read back once.
   WMA is written first every time: it resets the AT&T "backdoor" state
   machine, so a read of RMR never counts towards its 4-read sequence. */
typedef struct { FxU8 s0, s1; int constant; FxU32 first; } DacWalk;

static void dac_walk(FxU32 reg, const FxU8 *pats, int n, DacWalk *w)
{
    int i;
    w->s0 = w->s1 = 0; w->constant = 1; w->first = 0xFFFF;
    for (i = 0; i < n; i++) {
        FxU32 r;
        if (reg != SST_DACREG_WMA) sst1InitDacWr(sstbase, SST_DACREG_WMA, 0);
        sst1InitDacWr(sstbase, reg, pats[i]);
        r = sst1InitDacRd(sstbase, reg) & 0xFF;
        if (w->first == 0xFFFF) w->first = r; else if (r != w->first) w->constant = 0;
        w->s0 |= (FxU8)(pats[i] & ~r);
        w->s1 |= (FxU8)(~pats[i] & r);
        if (opt.verbose) out("    reg %lu wrote %02x read %02lx\n", (unsigned long)reg, pats[i], (unsigned long)r);
    }
}

static FxU32 dac_i1, dac_i2;
static void dac_open(void)
{
    sst1InitIdleFBINoNOP(sstbase);
    dac_i1 = IGET(sst->fbiInit1); dac_i2 = IGET(sst->fbiInit2);
    ISET(sst->fbiInit1, dac_i1 | SST_VIDEO_RESET);
    ISET(sst->fbiInit2, dac_i2 & ~SST_EN_DRAM_REFRESH);
    sst1InitIdleFBINoNOP(sstbase);
    pci_wr(pci_bus, pci_dev, 0, 0x40, SST_INITWR_EN | SST_FBIINIT23_REMAP);
    sst1InitIdleFBINoNOP(sstbase);
}
static void dac_close(void)
{
    sst1InitDacWr(sstbase, SST_DACREG_WMA, 0);
    pci_wr(pci_bus, pci_dev, 0, 0x40, SST_INITWR_EN | SST_PCI_FIFOWR_EN);
    sst1InitIdleFBINoNOP(sstbase);
    ISET(sst->fbiInit1, dac_i1);
    ISET(sst->fbiInit2, dac_i2);
    sst1InitIdleFBINoNOP(sstbase);
}

/* Three witnesses for D0-D7, so one odd DAC register cannot fail the bus:
   1. walking 1/0 through the address register (WMA), as before
   2. the same through the pixel read mask (RMR), restored afterwards
   3. ICS5342 only: its PLL registers read their power-on defaults
   A real D0-D7 fault shows the same bits in 1 and 2. Seen on the Monster
   3D: WMA read back fe for every pattern while the PLL defaults read fine
   in the same test, and the next run passed - DAC state, not the bus. */
void t_dacbus(void)
{
    FxU8 pats[20], rmr0;
    int n = 0, i, retried = 0;
    DacWalk wma, rmr;
    char a[10], b[10];
    hr("3  DAC data bus (FBI <-> RAMDAC, D0-D7)");
    R.dacbus.ran = 1;
    R.dac_wma_odd = 0; R.dac_pll_ok = -1;
    if (skipped()) { R.dacbus.ran = 0; return; }
    for (i = 0; i < 8; i++) pats[n++] = (FxU8)(1u << i);
    for (i = 0; i < 8; i++) pats[n++] = (FxU8)~(1u << i);
    pats[n++] = 0x00; pats[n++] = 0xFF; pats[n++] = 0x55; pats[n++] = 0xAA;
    dac_open();
    sst1InitDacWr(sstbase, SST_DACREG_WMA, 0);      /* reset backdoor fsm */
    dac_walk(SST_DACREG_WMA, pats, n, &wma);
    if (wma.s0 | wma.s1) {
        /* 3dfx: "Sometimes the DACs seem to go into never-never land":
           let 3dfx's own detection wake it up, then walk once more */
        dac_close();
        sst1InitDacDetect(sstbase);
        dac_open();
        sst1InitDacWr(sstbase, SST_DACREG_WMA, 0);
        dac_walk(SST_DACREG_WMA, pats, n, &wma);
        retried = 1;
    }
    sst1InitDacWr(sstbase, SST_DACREG_WMA, 0);
    rmr0 = (FxU8)sst1InitDacRd(sstbase, SST_DACREG_RMR);
    dac_walk(SST_DACREG_RMR, pats, n, &rmr);
    sst1InitDacWr(sstbase, SST_DACREG_WMA, 0);
    sst1InitDacWr(sstbase, SST_DACREG_RMR, rmr0);
    sst1InitDacWr(sstbase, SST_DACREG_WMA, 0);
    if (R.dac_type == SST_FBI_DACTYPE_ICS) {
        FxU32 g1, v1, v7;
        sst1InitDacWr(sstbase, SST_DACREG_ICS_PLLADDR_RD, SST_DACREG_ICS_PLLADDR_GCLK1);
        g1 = sst1InitDacRd(sstbase, SST_DACREG_ICS_PLLADDR_DATA);
        sst1InitDacRd(sstbase, SST_DACREG_ICS_PLLADDR_DATA);
        sst1InitDacWr(sstbase, SST_DACREG_ICS_PLLADDR_RD, SST_DACREG_ICS_PLLADDR_VCLK1);
        v1 = sst1InitDacRd(sstbase, SST_DACREG_ICS_PLLADDR_DATA);
        sst1InitDacRd(sstbase, SST_DACREG_ICS_PLLADDR_DATA);
        sst1InitDacWr(sstbase, SST_DACREG_ICS_PLLADDR_RD, SST_DACREG_ICS_PLLADDR_VCLK7);
        v7 = sst1InitDacRd(sstbase, SST_DACREG_ICS_PLLADDR_DATA);
        sst1InitDacRd(sstbase, SST_DACREG_ICS_PLLADDR_DATA);
        R.dac_pll_ok = (g1 & 0xFF) == SST_DACREG_ICS_PLLADDR_GCLK1_DEFAULT &&
                       (v1 & 0xFF) == SST_DACREG_ICS_PLLADDR_VCLK1_DEFAULT &&
                       (v7 & 0xFF) == SST_DACREG_ICS_PLLADDR_VCLK7_DEFAULT;
        out("  ICS5342 PLL registers: GCLK1 %02lx  VCLK1 %02lx  VCLK7 %02lx  (%s)\n",
            (unsigned long)g1, (unsigned long)v1, (unsigned long)v7,
            R.dac_pll_ok ? "defaults: reads work" : "NOT 79/55/71");
    }
    dac_close();
    bits8(a, wma.s0); bits8(b, wma.s1);
    out("  walking 1/0 via DAC address register:  reads 0: %s  reads 1: %s%s\n", a, b,
        retried ? "  (after 3dfx DAC re-detect)" : "");
    bits8(a, rmr.s0); bits8(b, rmr.s1);
    out("  walking 1/0 via DAC pixel read mask:    reads 0: %s  reads 1: %s\n", a, b);

    if (!(wma.s0 | wma.s1) && !(rmr.s0 | rmr.s1)) {
        R.dac_stuck0 = R.dac_stuck1 = 0;
        R.dacbus.pass = 1;
        res(1, "DAC data bus D0-D7 OK in both directions%s\n",
            retried ? " (the address register needed a DAC re-detect first)" : "");
        if (retried) R.dac_wma_odd = 1;
        return;
    }
    if (!(rmr.s0 | rmr.s1) || !(wma.s0 | wma.s1)) {
        /* one register reads back every pattern: then all eight lines carry
           0 and 1 both ways, and the other register is the odd one out
           (a constant value = this DAC does not return that register) */
        int wok = !(wma.s0 | wma.s1);
        DacWalk *bad = wok ? &rmr : &wma;
        R.dac_stuck0 = R.dac_stuck1 = 0;
        R.dacbus.pass = 1;
        R.dac_wma_odd = !wok;
        res(1, "DAC data bus D0-D7 OK both ways (%s%s)\n",
            wok ? "address register" : "pixel read mask",
            R.dac_pll_ok == 1 ? ", PLL defaults" : "");
        if (wok && bad->constant)
            /* the ICS5342 on the Monster 3D returns ff for the pixel read
               mask whatever is written: not readable there, no fault */
            infol("pixel read mask always reads %02lx on this DAC (not readable), ignored\n",
                  (unsigned long)bad->first);
        else
            warnl("the %s read back wrong (%s), the other\n"
                  "         register is fine: DAC register state, not the D0-D7 lines.\n",
                  wok ? "pixel read mask" : "address register",
                  bad->constant ? "same value every time" : "some bits");
        return;
    }
    /* both registers wrong: count only bits wrong in both (the lines) */
    R.dac_stuck0 = (FxU8)(wma.s0 & rmr.s0);
    R.dac_stuck1 = (FxU8)(wma.s1 & rmr.s1);
    R.dacbus.pass = 0;
    if (wma.constant && rmr.constant)
        res(0, "DAC always returns %02lx / %02lx: DAC not answering (DAC power, RD/WR strobes, D0-D7)\n",
            (unsigned long)wma.first, (unsigned long)rmr.first);
    else if (R.dac_stuck0 | R.dac_stuck1) {
        bits8(a, R.dac_stuck0); bits8(b, R.dac_stuck1);
        res(0, "the same DAC data bits fail in both registers: reads 0: %s  reads 1: %s\n"
               "         check those D0-D7 lines FBI<->DAC\n", a, b);
    } else {
        R.dac_stuck0 = (FxU8)(wma.s0 | rmr.s0);
        R.dac_stuck1 = (FxU8)(wma.s1 | rmr.s1);
        res(0, "DAC registers read back wrong, but on different bits: DAC itself or its\n"
               "         strobes rather than one D0-D7 line\n");
    }
}

/* ===================================================================== */
/* PCI edge-connector pin of each AD line (PCI 2.x 32-bit pinout)         */
const char *pci_pin(int ad)
{
    static const char *p[32] = {
        "A58", "B58", "A57", "B56", "A55", "B55", "A54", "B53",     /* AD0-7   */
        "B52", "A49", "B48", "A47", "B47", "A46", "B45", "A44",     /* AD8-15  */
        "A32", "B32", "A31", "B30", "A29", "B29", "A28", "B27",     /* AD16-23 */
        "A25", "B24", "A23", "B23", "A22", "B21", "A20", "B20" };   /* AD24-31 */
    return (ad >= 0 && ad < 32) ? p[ad] : "?";
}

/* FBI (500-0003) pin of PCI ADn, from NETLIST.TXT */
int pci_fbi_pin(int ad)
{
    static const short p[32] = {
         25,  24,  22,  20,  19,  18,  17,  16,     /* AD0-7   */
         14,  13,   9,   8,   7,   6,   5,   3,     /* AD8-15  */
        234, 233, 232, 231, 230, 228, 226, 225,     /* AD16-23 */
        221, 220, 219, 218, 217, 216, 215, 213 };   /* AD24-31 */
    return (ad >= 0 && ad < 32) ? p[ad] : -1;
}

static FxU32 lcg = 12345;
static FxU32 rnd32(void)
{
    lcg = lcg * 1664525UL + 1013904223UL;
    return lcg ^ (lcg >> 16) ^ ((lcg * 69069UL) << 8);
}

/* AD2..AD27 through fbiInit4: with the memory FIFO off its row base / row
   roll / low-water fields are unused, so any value is harmless. No DRAM, no
   TMU, no pipeline: only PCI write + PCI read of one FBI register. */
void t_pcibus(void)
{
    FxU32 i0, f4, keep, mask = 0x0FFFFFFCUL, v, r1, r2;
    int i, n = 3000, ka = -1, jb = -1;
    char b1[40], b2[40];
    hr("3b PCI data lines AD2-AD27 (FBI register, no memory involved)");
    R.pcibus.ran = 1;
    R.pci_s0 = R.pci_s1 = 0; R.pci_err = 0; R.pci_rdflip = 0; R.pci_ka = R.pci_jb = -1;
    if (skipped()) { R.pcibus.ran = 0; return; }
    sst1InitIdle(sstbase);
    i0 = IGET(sst->fbiInit0);
    f4 = IGET(sst->fbiInit4);
    keep = f4 & 3;
    ISET(sst->fbiInit0, i0 & ~SST_MEM_FIFO_EN);
    sst1InitIdleFBI(sstbase);
    bridge_clear();
    for (i = 0; i < n + 52; i++) {
        if (i < 26) v = (1UL << (i + 2));                     /* walking 1 */
        else if (i < 52) v = mask & ~(1UL << (i - 26 + 2));   /* walking 0 */
        else v = rnd32() & mask;
        v = (v & mask) | keep;
        ISET(sst->fbiInit4, sim_wr(v, WP_INIT));
        sst1InitIdleFBINoNOP(sstbase);
        r1 = IGET(sst->fbiInit4);
        r2 = IGET(sst->fbiInit4);
        if ((r1 ^ r2) & mask) R.pci_rdflip++;
        if ((r1 ^ v) & mask) {
            R.pci_err++;
            R.pci_s0 |= v & ~r1 & mask;
            R.pci_s1 |= ~v & r1 & mask;
            bridge_add(v & mask, r1 & mask);
        }
    }
    ISET(sst->fbiInit4, f4);
    ISET(sst->fbiInit0, i0);
    sst1InitIdleFBI(sstbase);
    for (i = 0; i < 32; i++) { b1[31 - i] = (char)((R.pci_s0 >> i) & 1 ? '1' : '.'); b2[31 - i] = (char)((R.pci_s1 >> i) & 1 ? '1' : '.'); }
    b1[32] = b2[32] = 0;
    out("  %d writes + 2 reads each.   AD31 ................................ AD0\n", n + 52);
    out("  reads 0 when 1 was written:      %s\n", b1);
    out("  reads 1 when 0 was written:      %s\n", b2);
    out("  (AD0, AD1 and AD28-31 cannot be tested through this register)\n");
    R.pcibus.pass = (R.pci_err == 0 && R.pci_rdflip == 0);
    if (R.pcibus.pass) {
        res(1, "PCI data lines AD2-AD27 OK for single register writes and reads\n");
        return;
    }
    res(0, "%lu of %d register writes read back wrong, %lu read pairs disagreed\n",
        R.pci_err, n + 52, R.pci_rdflip);
    if (bridge_report("AD", &ka, &jb)) { R.pci_ka = ka; R.pci_jb = jb; }
    if (R.pci_rdflip)
        out("    two reads of the same value differ -> the READ direction is unstable\n");
    else
        out("    repeated reads always agree -> the value arrived wrong: WRITE direction\n"
            "    (chipset -> FBI), or the FBI input of that line\n");
    for (i = 0; i < 32; i++)
        if ((((R.pci_s0 | R.pci_s1) >> i) & 1) || i == R.pci_jb)
            out("    AD%-2d = edge finger %s\n", i, pci_pin(i));
}

/* ===================================================================== */
static FxU16 fbhash(int x, int y, int buf, int inv)
{
    FxU16 h = hash16(((FxU32)buf << 20) ^ ((FxU32)y << 10) ^ (FxU32)x ^ 0x5A000000UL);
    return inv ? (FxU16)~h : h;
}

#define FB_W 800
#define FB_H 600

static FxU32 fb_read32(int x, int y)
{
    if (opt.sim == SIM_FBADDR) y &= ~(1 << opt.simA);
    if (opt.sim == SIM_FBSEL && opt.simB == 3) {    /* rows y and y | 2 of these chips are one cell */
        int c = px_chip(g_lfb_rbuf, x, y);
        FxU32 m = ((opt.simA >> c) & 1 ? 0xFFFFUL : 0) | ((opt.simA >> (c + 1)) & 1 ? 0xFFFF0000UL : 0);
        if (m) return (lfb_rd32(x, y) & ~m) | (lfb_rd32(x, y | 2) & m);
    }
    return lfb_rd32(x, y);
}

static void fb_write_pair(int x, int y, FxU16 a, FxU16 b);

/* parts the owner already replaced (MOJO2.CFG: REPLACED=fbdram,txdram,
   fbi,tmu,dac). The health estimate and the ranking then stop blaming
   them, and the remaining suspects move up. */
int g_replaced = 0;
static const struct { const char *n; int bit; } rp_names[] = {
    { "fbdram", RP_FBDRAM }, { "txdram", RP_TXDRAM }, { "fbi", RP_FBI }, { "tmu", RP_TMU }, { "dac", RP_DAC } };

/* 2.6: parts already reworked (reflowed / resoldered, not replaced) and
   bench observations the owner made, MOJO2.CFG REWORKED= / COLD= */
int g_reworked = 0;
int g_cold = COLD_UNKNOWN;
static const struct { const char *n; int bit; } rw_names[] = {
    { "fbipins", RW_FBIPINS }, { "fbdrampins", RW_FBDRAMPINS }, { "tmupins", RW_TMUPINS },
    { "txdrampins", RW_TXDRAMPINS } };
#define RW_N ((int)(sizeof(rw_names) / sizeof(rw_names[0])))

const char *reworked_text(void)
{
    static char b[80];
    int i;
    b[0] = 0;
    for (i = 0; i < RW_N; i++)
        if (g_reworked & rw_names[i].bit) sprintf(b + strlen(b), "%s%s", b[0] ? "," : "", rw_names[i].n);
    return b;
}

const char *reworked_nice(void)
{
    static const char *nm[4] = { "FBI pins reflowed", "FB DRAM pins resoldered", "TMU pins reflowed",
                                 "TEX DRAM pins resoldered" };
    static char b[120];
    int i;
    b[0] = 0;
    for (i = 0; i < RW_N; i++)
        if (g_reworked & rw_names[i].bit) sprintf(b + strlen(b), "%s%s", b[0] ? ", " : "", nm[i]);
    if (!b[0]) strcpy(b, "none");
    return b;
}

const char *cold_nice(void)
{
    return g_cold == COLD_NOCHANGE ? "freeze spray: errors unchanged" :
           g_cold == COLD_CHANGES  ? "freeze spray: errors change" : "freeze spray: not tried";
}

const char *replaced_text(void)
{
    static char b[80];
    int i;
    b[0] = 0;
    for (i = 0; i < (int)(sizeof(rp_names) / sizeof(rp_names[0])); i++)
        if (g_replaced & rp_names[i].bit) sprintf(b + strlen(b), "%s%s", b[0] ? "," : "", rp_names[i].n);
    return b;
}

/* the same list in words, for the menu and the log */
const char *replaced_nice(void)
{
    static const char *nm[5] = { "FB DRAM", "TEX DRAM", "FBI", "TMU", "RAMDAC" };
    static char b[80];
    int i;
    b[0] = 0;
    for (i = 0; i < 5; i++)
        if (g_replaced & rp_names[i].bit) sprintf(b + strlen(b), "%s%s", b[0] ? ", " : "", nm[i]);
    if (!b[0]) strcpy(b, "none");
    return b;
}

/* menu C: tick the parts already replaced or reworked on this card, and
   what freeze spray did (MOJO2.CFG). Screen only; the log gets one line
   when the selection changed. */
void replaced_menu(void)
{
    static const char *txt[5] = {
        "FBI memory   (frame buffer DRAMs, 4 chips)",
        "TMU memory   (texture DRAMs, 4 chips)",
        "FBI chip     (500-0003)",
        "TMU chip     (500-0004)",
        "RAMDAC       (ICS5342 / ATT20C409 / TVP3409)" };
    static const char *rtxt[4] = {
        "FBI pins reflowed",
        "Frame buffer DRAM pins resoldered / reflowed",
        "TMU pins reflowed",
        "Texture DRAM pins resoldered / reflowed" };
    int before = g_replaced, rbefore = g_reworked, cbefore = g_cold, wbefore = g_card;
    for (;;) {
        int i, k, y = 2;
        char b[90];
        con_cls(A_NORM);
        con_fill(0, 0, 80, A_HEAD, ' ');
        con_text(1, 0, A_HEAD, "MOJO2 " MOJO2_VERSION "  -  this card: which one, and what was done to it");
        con_text(2, y++, A_MENU, "Tick what you have done. MOJO2 then stops blaming those parts and");
        con_text(2, y++, A_MENU, "the other suspects move up: a fault that stays the same after new");
        con_text(2, y++, A_MENU, "DRAMs or a reflow is evidence too.");
        con_text(2, y++, A_TITLE, "Replaced with new / donor parts:");
        for (i = 0; i < 5; i++, y++) {
            int on = (g_replaced & rp_names[i].bit) != 0;
            sprintf(b, "%d", i + 1);
            con_text(2, y, A_KEY, b);
            sprintf(b, "[%c]  %s", on ? 'x' : ' ', txt[i]);
            con_text(6, y, on ? A_PASS : A_MENU, b);
        }
        con_text(2, y++, A_TITLE, "Reworked (same parts, joints redone):");
        for (i = 0; i < RW_N; i++, y++) {
            int on = (g_reworked & rw_names[i].bit) != 0;
            sprintf(b, "%d", i + 6);
            con_text(2, y, A_KEY, b);
            sprintf(b, "[%c]  %s", on ? 'x' : ' ', rtxt[i]);
            con_text(6, y, on ? A_PASS : A_MENU, b);
        }
        con_text(2, y++, A_TITLE, "Bench observation (errors running, card cooled with freeze spray):");
        con_text(2, y, A_KEY, "F");
        sprintf(b, "%s", g_cold == COLD_NOCHANGE ? "[no change]  the error rates stay the same" :
                         g_cold == COLD_CHANGES  ? "[changes]    errors come, go or change rate" :
                                                    "[not tried]");
        con_text(6, y++, g_cold ? A_PASS : A_MENU, b);
        con_text(2, y, A_KEY, "W");
        sprintf(b, "Card wiring (chip names in the reports): %s%s", card_name(),
                card_known() && !card_traced() ? " (assumed)" : "");
        con_text(6, y++, card_known() ? A_PASS : A_WARN, b);
        con_text(2, y, A_KEY, "0"); con_text(6, y++, A_MENU, "Reset: nothing done (normal), the card stays");
        con_text(2, y, A_KEY, "ESC"); con_text(6, y++, A_MENU, "Back to the menu");
        con_text(2, y++, A_DIM, "Saved to MOJO2.CFG at once. Tests already run: press R in the menu");
        con_text(2, y++, A_DIM, "for the summary with the new selection.");
        con_fill(0, con_rows() - 1, 80, A_BAR, ' ');
        con_text(1, con_rows() - 1, A_BAR, "1-9 toggle   F freeze spray   W card wiring   0 reset   ESC back");
        con_goto(0, con_rows() - 1);
        k = wait_key();
        if (k == 27 || k == 13) break;
        if (k >= '1' && k <= '5') g_replaced ^= rp_names[k - '1'].bit;
        else if (k >= '6' && k < '6' + RW_N) g_reworked ^= rw_names[k - '6'].bit;
        else if (k == 'f' || k == 'F') g_cold = (g_cold + 1) % 3;
        else if (k == 'w' || k == 'W') g_card = (g_card + 1) % card_count();
        else if (k == '0') { g_replaced = 0; g_reworked = 0; g_cold = COLD_UNKNOWN; }
        else continue;
        cfg_save();
    }
    if (g_replaced != before || g_reworked != rbefore || g_cold != cbefore || g_card != wbefore) {
        quiet_console = 1;
        infol("MOJO2.CFG: card wiring %s\n", card_name());
        infol("MOJO2.CFG: replaced %s;\n         reworked %s;\n         %s\n", replaced_nice(), reworked_nice(), cold_nice());
        quiet_console = 0;
    }
}

/* "U9,U10,,3" -> four short names, empty = not known */
static void cfg_names(const char *p, char o[4][8])
{
    int k = 0;
    while (k < 4 && *p && *p != '\n' && *p != '\r') {
        int n = 0;
        while (*p == ' ') p++;
        while (*p && *p != ',' && *p != '\n' && *p != '\r' && *p != ' ' && n < 7) o[k][n++] = *p++;
        o[k][n] = 0;
        while (*p && *p != ',' && *p != '\n') p++;
        if (*p == ',') p++;
        k++;
    }
}

static char g_badcard[20];                       /* CARD= word MOJO2 does not know */
const char *cfg_badcard(void) { return g_badcard; }

void cfg_load(void)
{
    FILE *f = fopen("MOJO2.CFG", "r");
    char line[100];
    int i;
    if (!f) return;
    while (fgets(line, sizeof(line), f)) {
        if (!strnicmp(line, "CARD=", 5)) {
            char key[20];
            if (sscanf(line + 5, "%19s", key) == 1 && !card_set(key)) strcpy(g_badcard, key);
        }
        if (!strnicmp(line, "FBCHIP=", 7)) {
            cfg_names(line + 7, g_fbname);
            for (i = 0; i < 4; i++) if (!strcmp(g_fbname[i], "0")) g_fbname[i][0] = 0;   /* 0 = unknown */
        }
        if (!strnicmp(line, "TEXCHIP=", 8)) cfg_names(line + 8, g_txname);
        if (!strnicmp(line, "REPLACED=", 9))
            for (i = 0; i < (int)(sizeof(rp_names) / sizeof(rp_names[0])); i++)
                if (strstr(strlwr(line + 9), rp_names[i].n)) g_replaced |= rp_names[i].bit;
        if (!strnicmp(line, "REWORKED=", 9))
            for (i = 0; i < RW_N; i++)
                if (strstr(strlwr(line + 9), rw_names[i].n)) g_reworked |= rw_names[i].bit;
        if (!strnicmp(line, "COLD=", 5)) {
            strlwr(line + 5);
            if (strstr(line + 5, "nochange")) g_cold = COLD_NOCHANGE;
            else if (strstr(line + 5, "changes")) g_cold = COLD_CHANGES;
        }
    }
    fclose(f);
}

void cfg_save(void)
{
    FILE *f = fopen("MOJO2.CFG", "w");
    int i;
    if (!f) return;
    fprintf(f, "; MOJO2 settings\n; CARD = whose chip names and wiring to use:");
    for (i = 0; i < card_count(); i++) fprintf(f, "%s %s", i ? "," : "", card_key(i));
    fprintf(f, "\nCARD=%s\n", card_key(g_card));
    fprintf(f, "; For a card MOJO2 does not know: names found with the scope menu (S).\n");
    fprintf(f, "; FBCHIP = frame buffer DRAM FB-A,B,C,D: a name (U9) or a position (1-9)\n");
    fprintf(f, "FBCHIP=%s,%s,%s,%s\n", g_fbname[0], g_fbname[1], g_fbname[2], g_fbname[3]);
    fprintf(f, "; TEXCHIP = texture DRAM of bank 0,1,2,3 (bank = s odd + 2 * t odd)\n");
    fprintf(f, "TEXCHIP=%s,%s,%s,%s\n", g_txname[0], g_txname[1], g_txname[2], g_txname[3]);
    fprintf(f, "; REPLACED = parts already replaced (fbdram,txdram,fbi,tmu,dac)\n");
    fprintf(f, "REPLACED=%s\n", replaced_text());
    fprintf(f, "; REWORKED = joints redone (fbipins,fbdrampins,tmupins,txdrampins)\n");
    fprintf(f, "REWORKED=%s\n", reworked_text());
    fprintf(f, "; COLD = freeze spray on the running card: nochange / changes (empty: not tried)\n");
    fprintf(f, "COLD=%s\n", g_cold == COLD_NOCHANGE ? "nochange" : g_cold == COLD_CHANGES ? "changes" : "");
    fclose(f);
}

/* ===================================================================== */
/* 4d (2.8, backlog B6): EVERY cell of the frame buffer. Section 4 tests an
   800x600 front + back buffer = 1.83 MB, all below 2 MB in address. Here
   the buffer offset is set so that front, back and the Z/aux buffer each
   take a third of the memory (in whole tile rows), and all three are
   written with a unique value per pixel BEFORE anything is read back, so
   a part that does not hold its own data (aliasing, missing bank) shows. */
#define FM_W 832                                /* 13 tiles of 64 pixels */
#define FM_PPR 13                               /* 4 KB pages per 32 rows: 2 tiles each */

static FxU16 fmhash(int buf, int x, int y, int inv)
{
    FxU16 h = hash16(((FxU32)buf << 21) ^ ((FxU32)y << 10) ^ (FxU32)x ^ 0x3C000000UL);
    return inv ? (FxU16)~h : h;
}

static void fm_mode(int buf)
{
    if (buf < 2) lfb_mode_rw(buf, buf);
    else {
        g_lfb_rbuf = 2;
        ISET(sst->lfbMode, SST_LFB_ZZ | SST_LFB_WRITEFRONTBUFFER | SST_LFB_READDEPTHABUFFER);
        wait_render("lfbMode ZZ");
    }
}

int fm_aliasing(void)
{
    int b;
    if (R.fm_alias_buf > 64) return 1;
    for (b = 0; b < 10; b++) if (R.fm_alias_x[b] > 64 || R.fm_alias_y[b] > 64) return 1;
    return 0;
}

void t_fbfull(void)
{
    static const char *bn[3] = { "front", "back ", "Z/aux" };
    int mb, total, pages, rows, pass, buf, x, y, nshow = 0, k, b;
    FxU32 i0;
    char t[24];
    hr("4d Frame buffer: every cell of ALL the memory (front, back, Z/aux)");
    R.fbfull.ran = 1; R.fbfull.pass = 0;
    R.fm_err = R.fm_n = 0; R.fm_alias_buf = 0;
    memset(R.fm_reg_e, 0, sizeof(R.fm_reg_e)); memset(R.fm_reg_n, 0, sizeof(R.fm_reg_n));
    memset(R.fm_buf_e, 0, sizeof(R.fm_buf_e)); memset(R.fm_xor, 0, sizeof(R.fm_xor));
    memset(R.fm_reg_x, 0, sizeof(R.fm_reg_x));
    memset(R.fm_alias_x, 0, sizeof(R.fm_alias_x)); memset(R.fm_alias_y, 0, sizeof(R.fm_alias_y));
    if (skipped()) { R.fbfull.ran = 0; return; }
    mb = R.fb_mb_3dfx >= 1 && R.fb_mb_3dfx <= 4 ? R.fb_mb_3dfx : 2;
    if (mb == 3) mb = 2;
    total = mb * 256;                           /* 4 KB pages */
    pages = total / 3 / FM_PPR * FM_PPR;        /* whole tile rows per buffer */
    rows = pages / FM_PPR * 32;
    R.fm_mb = mb; R.fm_pages = pages; R.fm_rows = rows;
    R.fm_nreg = (total + 127) / 128;            /* 512 KB regions */
    if (R.fm_nreg > 8) R.fm_nreg = 8;
    R.fm_cov = 3.0 * pages / total;
    out("  3dfx sizing: %d MB. 3 buffers of %d KB (832 x %d) = %d of %d KB\n"
        "  (%.1f%%), written completely before anything is read back.%s\n",
        mb, pages * 4, rows, 3 * pages * 4, total * 4, R.fm_cov * 100,
        g_fb_banked ? "\n  DRAM banking on: both banks are interleaved through all three buffers." : "");
    sst1InitIdle(sstbase);
    i0 = IGET(sst->fbiInit0);
    ISET(sst->fbiInit0, i0 & ~SST_MEM_FIFO_EN);     /* the memory FIFO lives in this DRAM */
    sst1InitIdleFBI(sstbase);
    layout_full(pages);
    ISET(sst->fbzMode, SST_RGBWRMASK | SST_ZAWRMASK | SST_DRAWBUFFER_FRONT);
    sst1InitIdleFBI(sstbase);
    for (pass = 0; pass < (opt.longmode ? 4 : 2); pass++) {
        int inv = pass & 1;
        for (buf = 0; buf < 3; buf++) {
            fm_mode(buf);
            for (y = 0; y < rows; y++) {
                for (x = 0; x < FM_W; x += 2)
                    lfb_wr32(x, y, sim_wr((FxU32)fmhash(buf, x, y, inv) |
                                          ((FxU32)fmhash(buf, x + 1, y, inv) << 16), WP_LFB16));
                if ((y & 63) == 0 && key_abort()) { warnl("aborted by ESC\n"); pass = 9; buf = 3; break; }
            }
        }
        if (pass == 9) break;
        sst1InitIdleFBI(sstbase);
        for (buf = 0; buf < 3; buf++) {
            fm_mode(buf);
            for (y = 0; y < rows; y++) {
                for (x = 0; x < FM_W; x += 2) {
                    FxU32 d = lfb_rd32(x, y);
                    for (k = 0; k < 2; k++) {
                        int xx = x + k, c = px_chip(buf, xx, y);
                        int pg = buf * pages + ((y >> 4) * FM_PPR + (xx >> 6)) / 2, rg = pg / 128;
                        FxU16 e = fmhash(buf, xx, y, inv), g = (FxU16)(k ? d >> 16 : d);
                        if (rg > 7) rg = 7;
                        R.fm_reg_n[rg]++;
                        R.fm_n++;
                        if (g == e) continue;
                        R.fm_err++;
                        R.fm_reg_e[rg]++;
                        R.fm_buf_e[buf]++;
                        R.fm_xor[c] |= (FxU16)(g ^ e);
                        R.fm_reg_x[rg][c] |= (FxU16)(g ^ e);
                        if (R.fm_err < 50000) {
                            int ob;
                            for (ob = 0; ob < 3; ob++)
                                if (ob != buf && g == fmhash(ob, xx, y, inv)) { R.fm_alias_buf++; break; }
                            for (b = 0; b < 10; b++) {
                                int ax = xx ^ (1 << b), ay = y ^ (1 << b);
                                if (ax < FM_W && g == fmhash(buf, ax, y, inv)) R.fm_alias_x[b]++;
                                if (ay < rows && g == fmhash(buf, xx, ay, inv)) R.fm_alias_y[b]++;
                            }
                        }
                        if (nshow < 8) {
                            out("    %s x=%3d y=%3d (FB-%c, ~%4lu KB) expect %04x got %04x (xor %04x)\n",
                                bn[buf], xx, y, 'A' + c, (unsigned long)pg * 4UL, e, g, (FxU16)(e ^ g));
                            nshow++;
                        }
                    }
                }
                if ((y & 63) == 0 && key_abort()) { warnl("aborted by ESC\n"); pass = 9; buf = 3; break; }
            }
        }
        if (pass < 9) out("    pass %d (%s) done, errors so far %lu\n", pass + 1, inv ? "inverted" : "normal", R.fm_err);
    }
    lfb_mode_rw(0, 0);
    sst1InitIdleFBI(sstbase);
    ISET(sst->fbiInit0, i0);
    sst1InitIdleFBI(sstbase);
    layout_800();
    r_reset_state();
    R.fbfull.pass = R.fm_err == 0 && pass < 9;
    if (pass >= 9 && !R.fm_err) { not_run(&R.fbfull); return; }
    if (R.fbfull.pass) {
        res(1, "all %d MB: every cell holds a unique value (%.1f%% of the memory)\n", mb, R.fm_cov * 100);
        return;
    }
    res(0, "%lu cell errors in %lu tested pixels\n", R.fm_err, R.fm_n);
    out("    wrong bits per chip FB-A..D (xor):  %04x %04x %04x %04x\n",
        R.fm_xor[0], R.fm_xor[1], R.fm_xor[2], R.fm_xor[3]);
    out("    per buffer: front %lu  back %lu  Z/aux %lu\n", R.fm_buf_e[0], R.fm_buf_e[1], R.fm_buf_e[2]);
    out("    per 512 KB of address (. none  o few  # many):\n");
    for (k = 0; k < R.fm_nreg; k++) {
        double r = R.fm_reg_n[k] ? (double)R.fm_reg_e[k] / R.fm_reg_n[k] : 0;
        if (!R.fm_reg_n[k]) continue;
        out("      %4d-%4d KB  %c  %7lu/%-7lu", k * 512, k * 512 + 511,
            !R.fm_reg_e[k] ? '.' : r < 0.01 ? 'o' : '#', R.fm_reg_e[k], R.fm_reg_n[k]);
        if (R.fm_reg_e[k])
            out("  bits %04x %04x %04x %04x", R.fm_reg_x[k][0], R.fm_reg_x[k][1], R.fm_reg_x[k][2], R.fm_reg_x[k][3]);
        out("\n");
    }
    if (R.fm_alias_buf > 64)
        out("    %lu cells hold ANOTHER buffer's value: that memory is not there on its own\n"
            "    (a bank that is not selected, or an address line that does not reach it)\n", R.fm_alias_buf);
    for (b = 0; b < 10; b++) {
        if (R.fm_alias_x[b] > 64) { sprintf(t, "x bit %d", b); out("    aliasing on %s (%lu hits)\n", t, R.fm_alias_x[b]); }
        if (R.fm_alias_y[b] > 64) { sprintf(t, "y bit %d", b); out("    aliasing on %s (%lu hits)\n", t, R.fm_alias_y[b]); }
    }
    if (R.fbaddr.ran && R.fbaddr.pass && R.fbdata.ran && R.fbdata.pass)
        out("    -> section 4 (the normal 800x600 layout, lower 1.83 MB) is clean: the fault\n"
            "       sits in memory only this test reaches%s\n",
            mb == 4 ? ". On a 4 MB board that points at the\n"
                      "       second bank (upper chips, add-on board) or its select lines." : ".");
}

/* the pixels x..x+3 (x multiple of 4): two 32-bit words in the same two chips */
static void fb_read64(int x, int y, FxU32 *d0, FxU32 *d1)
{
    *d0 = fb_read32(x, y);
    *d1 = fb_read32(x + 2, y);
}

/* ---- line interaction: does a failing bit follow another data line? ----
   The bits that are on the memory lines together: the 32 bits of one word,
   16 in each of its two chips. They are numbered like the PCI AD lines of a
   565 write: 0-15 = even pixel (FB-A or FB-C), 16-31 = odd pixel (FB-B or
   FB-D). Up to 2.16 this ran over x mod 4 and mixed two pairs of chips. */
typedef struct {
    int nv, vb[4];                                /* failing bits, chip*16+bit */
    unsigned long nd[4][32], ed[4][32], ns[4][32], es[4][32];
    unsigned long n0[4], e0[4], n1[4], e1[4];
    unsigned long c[4][32][2][2], ce[4][32][2][2];   /* [own][other] counts / errors */
} Inter;

static void ia_init(Inter *ia, FxU16 *chipmask)
{
    int l, b;
    memset(ia, 0, sizeof(*ia));
    for (l = 0; l < 4; l++)
        for (b = 15; b >= 0; b--)
            if ((chipmask[l] >> b) & 1 && ia->nv < 4) ia->vb[ia->nv++] = l * 16 + b;
}

/* one 32-bit word: c0 = chip of its even pixel (0 or 2), w written, g read */
static void ia_word(Inter *ia, int c0, FxU32 w, FxU32 g)
{
    int v, j;
    FxU32 x = w ^ g;
    for (v = 0; v < ia->nv; v++) {
        int k = ia->vb[v] & 31;
        int own, e;
        if ((ia->vb[v] >> 5) != (c0 >> 1)) continue;
        own = (int)((w >> k) & 1); e = (int)((x >> k) & 1);
        if (own) { ia->n1[v]++; ia->e1[v] += e; } else { ia->n0[v]++; ia->e0[v] += e; }
        for (j = 0; j < 32; j++) {
            int wj;
            if (j == k) continue;
            wj = (int)((w >> j) & 1);
            if (wj != own) { ia->nd[v][j]++; ia->ed[v][j] += e; }
            else { ia->ns[v][j]++; ia->es[v][j] += e; }
            ia->c[v][j][own][wj]++;
            ia->ce[v][j][own][wj] += e;
        }
    }
}

static double rate(unsigned long e, unsigned long n) { return n ? (double)e / (double)n : 0.0; }

/* store the findings in R.ia_*; print them if wanted */
static void ia_report(Inter *ia, int print)
{
    int v, j;
    R.ia_n = 0;
    for (v = 0; v < ia->nv; v++) {
        int best = -1;
        double bs = 0;
        int l = ia->vb[v] >> 4, b = ia->vb[v] & 15;
        double r0 = rate(ia->e0[v], ia->n0[v]), r1 = rate(ia->e1[v], ia->n1[v]);
        if (ia->e0[v] + ia->e1[v] < 32) continue;
        for (j = 0; j < 32; j++) {
            int o;
            if (j == (ia->vb[v] & 31)) continue;
            for (o = 0; o < 2; o++) {
                unsigned long nd = ia->c[v][j][o][!o], ns = ia->c[v][j][o][o];
                double rd = rate(ia->ce[v][j][o][!o], nd), rs = rate(ia->ce[v][j][o][o], ns);
                if (nd > 300 && ns > 300 && rd >= 0.15 && rs <= rd * 0.25 && rd - rs > bs) {
                    bs = rd - rs; best = j;
                }
            }
        }
        /* 2.18: does the written value matter at all? Reads 1 as often after a
           written 0 as after a written 1: the line carries no data. Then a
           "partner" is only what a floating line picks up from its neighbours,
           unless the bit copies it completely (two lines shorted). */
        R.ia_line[R.ia_n] = LINE_DATA;
        if (ia->n0[v] > 1000 && ia->n1[v] > 1000 && r0 + r1 > 0.96 && r0 + r1 < 1.04 &&
            !(best >= 0 && rate(ia->ed[v][best], ia->nd[v][best]) >= 0.97)) {
            R.ia_line[R.ia_n] = r1 >= 0.98 ? LINE_LOW : r0 >= 0.98 ? LINE_HIGH : LINE_OPEN;
            best = -1;
        }
        R.ia_v[R.ia_n] = ia->vb[v];
        R.ia_r0[R.ia_n] = r0; R.ia_r1[R.ia_n] = r1;
        R.ia_p[R.ia_n] = -1;
        if (best >= 0) {
            R.ia_p[R.ia_n] = (ia->vb[v] & 32) + best;           /* chip*16+bit */
            R.ia_rd[R.ia_n] = rate(ia->ed[v][best], ia->nd[v][best]);
            R.ia_rs[R.ia_n] = rate(ia->es[v][best], ia->ns[v][best]);
            R.ia_m[R.ia_n][0][0] = rate(ia->ce[v][best][0][0], ia->c[v][best][0][0]);
            R.ia_m[R.ia_n][0][1] = rate(ia->ce[v][best][0][1], ia->c[v][best][0][1]);
            R.ia_m[R.ia_n][1][0] = rate(ia->ce[v][best][1][0], ia->c[v][best][1][0]);
            R.ia_m[R.ia_n][1][1] = rate(ia->ce[v][best][1][1], ia->c[v][best][1][1]);
        }
        if (print) {
            out("    %s bit %2d = I/O%d: wrong in %4.1f%% of 0s, %4.1f%% of 1s\n",
                fb_name(l), b, fb_io(l, b), r0 * 100, r1 * 100);
            if (R.ia_p[R.ia_n] >= 0) {
                int pl = R.ia_p[R.ia_n] >> 4, pb = R.ia_p[R.ia_n] & 15;
                double (*mm)[2] = R.ia_m[R.ia_n];
                out("      error rate vs FB-%c bit %2d:   other=0   other=1\n", 'A' + pl, pb);
                out("                    wrote 0:       %5.1f%%    %5.1f%%\n", mm[0][0] * 100, mm[0][1] * 100);
                out("                    wrote 1:       %5.1f%%    %5.1f%%\n", mm[1][0] * 100, mm[1][1] * 100);
                out("      -> FB-%c bit %d and FB-%c bit %d INTERFERE\n"
                    "         (%s I/O%d and %s I/O%d; also PCI AD%d and AD%d of one write)\n",
                    'A' + l, b, 'A' + pl, pb, fbchip(l), fb_io(l, b), fbchip(pl), fb_io(pl, pb),
                    (l & 1) * 16 + b, (pl & 1) * 16 + pb);
                if (mm[1][0] > 0.15 && mm[0][1] < mm[1][0] * 0.25)
                    out("         a 1 only fails next to a 0: lines shorted together, 0 wins\n");
                else if (mm[0][1] > 0.15 && mm[1][0] < mm[0][1] * 0.25)
                    out("         a 0 only fails next to a 1: lines shorted together, 1 wins\n");
                else
                    out("         errors only where the two differ: the two lines leak / fight\n");
            } else if (R.ia_line[R.ia_n] == LINE_OPEN)
                outa(A_WARN, "      -> reads 1 in %.0f%% of the cases, whatever was written: NO DATA gets\n"
                             "         through. An open line or a dead pin, not a leak to another line\n", r0 * 100);
            else if (R.ia_line[R.ia_n] == LINE_LOW || R.ia_line[R.ia_n] == LINE_HIGH)
                outa(A_WARN, "      -> always reads %d, whatever was written: NO DATA gets through. A short\n"
                             "         to %s, an open line or a dead pin\n",
                     R.ia_line[R.ia_n] == LINE_HIGH, R.ia_line[R.ia_n] == LINE_HIGH ? "+5 V" : "GND");
            else if (r0 > 0.02 && r1 < r0 * 0.3)
                out("      -> mostly 0 read as 1: line slow to fall / pulled high / floating\n");
            else if (r1 > 0.02 && r0 < r1 * 0.3)
                out("      -> mostly 1 read as 0: line slow to rise / pulled low (leak to GND)\n");
            else
                out("      -> no partner bit found: noise, open line or a weak cell\n");
        }
        R.ia_n++;
    }
}

int fb_line_open(int *v)
{
    int i;
    for (i = 0; i < R.ia_n; i++)
        if (R.ia_line[i] == LINE_OPEN) { if (v) *v = i; return 1; }
    return 0;
}

/* one random sweep over both buffers, feeding the interaction analysis */
static unsigned long ia_sweep(Inter *ia, FxU32 seed)
{
    int buf, x, y;
    unsigned long errs = 0;
    for (buf = 0; buf < 2; buf++) {
        FxU32 sd = mix32(seed * 2 + buf + 0x77);
        lfb_mode_rw(buf, buf);
        for (y = 0; y < FB_H; y++)
            for (x = 0; x < FB_W; x += 2)
                fb_write_pair(x, y, hash16(sd ^ ((FxU32)y << 10) ^ (FxU32)x),
                              hash16(sd ^ ((FxU32)y << 10) ^ (FxU32)(x + 1)));
        sst1InitIdleFBI(sstbase);
        for (y = 0; y < FB_H; y++)
            for (x = 0; x < FB_W; x += 2) {
                FxU32 g = fb_read32(x, y);
                FxU32 w = (FxU32)hash16(sd ^ ((FxU32)y << 10) ^ (FxU32)x) |
                          ((FxU32)hash16(sd ^ ((FxU32)y << 10) ^ (FxU32)(x + 1)) << 16);
                if ((w ^ g) & 0xFFFF) errs++;
                if ((w ^ g) >> 16) errs++;
                ia_word(ia, px_chip(buf, x, y), w, g);
            }
    }
    return errs;
}

/* ---- gate analysis: WHEN does a failing bit fail? ----
   For each failing bit (victim) we look only at the writes where it can
   fail (it differs from its partner bit, or - without a partner - it holds
   the value that gets lost) and ask which other condition makes the error
   rate jump: another data bit of the same 32-bit word (one word = two chips),
   a bit of the word NEXT to it in the same two chips, a bit of the PREVIOUS
   CPU write (charge left on a bus line), or an address bit (x, y, buffer =
   DRAM column / row). This is generic: it works for any
   data or address fault and points at the line that is really involved. */
#define G_DATA 0          /* 32 bits of the same word (AD numbers)         */
#define G_NEXT 32         /* 32 bits of the word at x ^ 2: same two chips  */
#define G_PREV 64         /* 32 bits of the previous CPU write (AD0-31)    */
#define G_X    96         /* 10 bits of the pixel x coordinate             */
#define G_Y    106        /* 10 bits of y                                  */
#define G_BUF  116        /* front / back buffer                           */
#define G_N    117

typedef struct {
    int nv, vb[4], pv[4], want[4];
    unsigned long n[4][G_N][2], e[4][G_N][2], nb[4], eb[4];
} Gate;

static FxU16 sweep_px(FxU32 sd, int x, int y) { return hash16(sd ^ ((FxU32)y << 10) ^ (FxU32)x); }

/* 32-bit word the CPU wrote just before the pair (x & ~1), x even */
static int prev_word(FxU32 sd, int x, int y, FxU32 *w)
{
    int px = x - 2, py = y;
    if (px < 0) { px = FB_W - 2; py = y - 1; }
    if (py < 0) return 0;
    *w = (FxU32)sweep_px(sd, px, py) | ((FxU32)sweep_px(sd, px + 1, py) << 16);
    return 1;
}

static FxU32 sweep_word(FxU32 sd, int x, int y)
{
    return (FxU32)sweep_px(sd, x, y) | ((FxU32)sweep_px(sd, x + 1, y) << 16);
}

static void gate_sweep(Gate *gt, FxU32 seed)
{
    int buf, x, y, v, j;
    for (buf = 0; buf < 2; buf++) {
        FxU32 sd = mix32(seed * 2 + buf + 0x77);
        lfb_mode_rw(buf, buf);
        for (y = 0; y < FB_H; y++)
            for (x = 0; x < FB_W; x += 2)
                fb_write_pair(x, y, sweep_px(sd, x, y), sweep_px(sd, x + 1, y));
        sst1InitIdleFBI(sstbase);
        for (y = 0; y < FB_H; y++) {
            for (x = 0; x < FB_W; x += 2) {
                FxU32 g, w, nx, pr;
                int hp, c0 = px_chip(buf, x, y), hit = 0;
                for (v = 0; v < gt->nv; v++) if ((gt->vb[v] >> 5) == (c0 >> 1)) hit = 1;
                if (!hit) continue;                 /* no failing bit in these two chips */
                g = fb_read32(x, y);
                w = sweep_word(sd, x, y);
                nx = sweep_word(sd, x ^ 2, y);
                hp = prev_word(sd, x, y, &pr);
                for (v = 0; v < gt->nv; v++) {
                    int k = gt->vb[v] & 31, p = gt->pv[v], own, err, px = x + (k >> 4);
                    if ((gt->vb[v] >> 5) != (c0 >> 1)) continue;
                    own = (int)((w >> k) & 1); err = (int)(((w ^ g) >> k) & 1);
                    if (p >= 0) { if ((int)((w >> (p & 31)) & 1) == own) continue; }
                    else if (own != gt->want[v]) continue;
                    gt->nb[v]++; gt->eb[v] += err;
                    for (j = 0; j < 32; j++) {
                        int b = (int)((w >> j) & 1), q = (int)((nx >> j) & 1);
                        gt->n[v][G_DATA + j][b]++; gt->e[v][G_DATA + j][b] += err;
                        gt->n[v][G_NEXT + j][q]++; gt->e[v][G_NEXT + j][q] += err;
                    }
                    if (hp)
                        for (j = 0; j < 32; j++) {
                            int b = (int)((pr >> j) & 1);
                            gt->n[v][G_PREV + j][b]++; gt->e[v][G_PREV + j][b] += err;
                        }
                    for (j = 0; j < 10; j++) {
                        int bx = (px >> j) & 1, by = (y >> j) & 1;
                        gt->n[v][G_X + j][bx]++; gt->e[v][G_X + j][bx] += err;
                        gt->n[v][G_Y + j][by]++; gt->e[v][G_Y + j][by] += err;
                    }
                    gt->n[v][G_BUF][buf]++; gt->e[v][G_BUF][buf] += err;
                }
            }
            if ((y & 63) == 0 && key_abort()) { y = FB_H; buf = 2; }
        }
    }
}

/* vl = the failing bit's chip */
static void gate_name(char *o, int j, int vl)
{
    if (j < G_PREV) {
        int l = (vl & 2) + ((j >> 4) & 1), b = j & 15;
        if (j < G_NEXT) sprintf(o, "FB-%c bit %d (AD%d, same 32-bit word)", 'A' + l, b, j);
        else sprintf(o, "FB-%c bit %d of the word next to it", 'A' + l, b);
    } else if (j < G_X) sprintf(o, "AD%d of the PREVIOUS CPU write", j - G_PREV);
    else if (j < G_Y) sprintf(o, "pixel x bit %d", j - G_X);
    else if (j < G_BUF) sprintf(o, "pixel y bit %d", j - G_Y);
    else strcpy(o, "front/back buffer");
}

static void gate_test(void)
{
    static Gate gt;
    int v, i, any = 0;
    memset(&gt, 0, sizeof(gt));
    for (i = 0; i < R.ia_n && gt.nv < 4; i++) {
        R.ia_gate[i] = -1; R.ia_g0[i] = R.ia_g1[i] = R.ia_base[i] = 0;
        gt.vb[gt.nv] = R.ia_v[i];
        gt.pv[gt.nv] = R.ia_p[i];
        gt.want[gt.nv] = R.ia_r1[i] >= R.ia_r0[i];
        gt.nv++;
    }
    if (!gt.nv) return;
    sub("gate: under which condition does a failing bit fail?");
    out("    (only writes where the bit CAN fail; the condition that changes the\n"
        "     error rate most is the line or address that is really involved)\n");
    gate_sweep(&gt, 0x6A7E);
    for (v = 0; v < gt.nv; v++) {
        int vl = gt.vb[v] >> 4, vb = gt.vb[v] & 15, j, best = -1, second = -1;
        double base = rate(gt.eb[v], gt.nb[v]), bd = 0, sd2 = 0;
        char nm[80];
        for (j = 0; j < G_N; j++) {
            double r0, r1, hi, lo, d;
            if (j == (gt.vb[v] & 31) || (gt.pv[v] >= 0 && j == (gt.pv[v] & 31))) continue;
            if (gt.n[v][j][0] < 150 || gt.n[v][j][1] < 150) continue;
            r0 = rate(gt.e[v][j][0], gt.n[v][j][0]); r1 = rate(gt.e[v][j][1], gt.n[v][j][1]);
            hi = r0 > r1 ? r0 : r1; lo = r0 > r1 ? r1 : r0; d = hi - lo;
            if (hi < 0.10 || lo > hi * 0.5) continue;
            if (d > bd) { sd2 = bd; second = best; bd = d; best = j; }
            else if (d > sd2) { sd2 = d; second = j; }
        }
        out("    %s bit %d (AD%d)%s:\n      wrong in %.1f%% of %lu such writes\n", fb_name(vl), vb,
            (vl & 1) * 16 + vb,
            gt.pv[v] >= 0 ? " where it differs from its partner" : " holding the failing value",
            base * 100, gt.nb[v]);
        R.ia_base[v] = base;
        if (best < 0) {
            out("      no single other condition changes the rate: not a third line, not an\n"
                "      address. At random, or many lines together (value map in 4c)\n");
            continue;
        }
        any = 1;
        R.ia_gate[v] = best;
        R.ia_g0[v] = rate(gt.e[v][best][0], gt.n[v][best][0]);
        R.ia_g1[v] = rate(gt.e[v][best][1], gt.n[v][best][1]);
        gate_name(nm, best, vl);
        outa(A_WARN, "      depends on %s: %.1f%% when it is 1, %.1f%% when 0\n", nm,
             R.ia_g1[v] * 100, R.ia_g0[v] * 100);
        if (second >= 0) {
            gate_name(nm, second, vl);
            out("      (next: %s: %.1f%% / %.1f%%)\n", nm,
                rate(gt.e[v][second][1], gt.n[v][second][1]) * 100,
                rate(gt.e[v][second][0], gt.n[v][second][0]) * 100);
        }
        if (best < G_NEXT)
            out("      -> a THIRD line of the same 32-bit word takes part: the fault sits\n"
                "         where these lines meet (the FBI, on the way in or at its memory\n"
                "         pins), or the three traces run together on the board\n");
        else if (best < G_PREV)
            out("      -> depends on the word before or after it on the same memory lines:\n"
                "         charge left on the DQ line (FBI memory pins, trace, DRAM pin)\n");
        else if (best < G_X)
            out("      -> depends on the PREVIOUS write: charge or coupling left on a bus\n"
                "         line from one PCI cycle to the next (PCI lines, FBI input)\n");
        else if (best < G_BUF)
            out("      -> depends on the address: a DRAM address line (MA), RAS/CAS or\n"
                "         one page/row region; check the address lines and arrays\n");
        else
            out("      -> only one buffer: a part of that DRAM (address), not its data line\n");
    }
    if (!any) out("    no gate found for any failing bit\n");
}

/* ---- memory or PCI write path? ----
   Same rows written by the CPU with 0 and 1 PCI write wait states, with
   constant data, and drawn by the FBI itself (no CPU data at all). */
#define PT_H 64
/* mode 0 random, 1 constant FFFF, 2 random but one write at a time (a PCI
   read after every write flushes the host bridge: no back-to-back writes) */
static unsigned long pt_cpu(int ws, int mode, FxU32 seed, FxU16 *xm)
{
    int konst = mode == 1;
    FxU32 i1 = IGET(sst->fbiInit1);
    unsigned long e = 0;
    int x, y, l;
    sst1InitIdleFBI(sstbase);
    ISET(sst->fbiInit1, ws ? (i1 | SST_PCI_WRWS_1) : (i1 & ~SST_PCI_WRWS_1));
    sst1InitIdleFBI(sstbase);
    g_wrws = ws;
    lfb_mode_rw(0, 0);
    for (y = 0; y < PT_H; y++)
        for (x = 0; x < FB_W; x += 2)
        {
            fb_write_pair(x, y, konst ? 0xFFFF : hash16(seed ^ ((FxU32)y << 10) ^ (FxU32)x),
                          konst ? 0xFFFF : hash16(seed ^ ((FxU32)y << 10) ^ (FxU32)(x + 1)));
            if (mode == 2) (void)IGET(sst->status);
        }
    sst1InitIdleFBI(sstbase);
    ISET(sst->fbiInit1, i1);
    g_wrws = (i1 & SST_PCI_WRWS_1) != 0;
    sst1InitIdleFBI(sstbase);
    for (y = 0; y < PT_H; y++)
        for (x = 0; x < FB_W; x += 4) {
            FxU32 d0, d1;
            FxU16 g[4];
            fb_read64(x, y, &d0, &d1);
            g[0] = (FxU16)d0; g[1] = (FxU16)(d0 >> 16); g[2] = (FxU16)d1; g[3] = (FxU16)(d1 >> 16);
            for (l = 0; l < 4; l++) {
                FxU16 w = konst ? 0xFFFF : hash16(seed ^ ((FxU32)y << 10) ^ (FxU32)(x + l));
                if (g[l] != w) { e++; xm[px_chip(0, x + l, y)] |= (FxU16)(g[l] ^ w); }
            }
        }
    return e;
}

static unsigned long pt_fbi(FxU16 *xm)
{
    int x, y, l, inv;
    unsigned long e = 0;
    /* columns in pairs: white white black black ... so every 32-bit read
       flips all data lines against the previous one. Drawn twice, the second
       time inverted, so every pixel holds 1s once and 0s once. */
    for (inv = 0; inv < 2; inv++) {
        r_reset_state();
        for (x = 0; x < 256; x++)
            r_fill(x, 0, 1, PT_H, (((x >> 1) & 1) ^ inv) ? 0x000000 : 0xFFFFFF, 0);
        wait_render("stripes");
        lfb_mode_rw(0, 0);
        for (y = 0; y < PT_H; y++)
            for (x = 0; x < 256; x += 4) {
                FxU32 d0, d1;
                FxU16 g[4];
                fb_read64(x, y, &d0, &d1);
                g[0] = (FxU16)d0; g[1] = (FxU16)(d0 >> 16); g[2] = (FxU16)d1; g[3] = (FxU16)(d1 >> 16);
                for (l = 0; l < 4; l++) {
                    FxU16 w = ((((x + l) >> 1) & 1) ^ inv) ? 0x0000 : 0xFFFF;
                    if (g[l] != w) { e++; xm[px_chip(0, x + l, y)] |= (FxU16)(g[l] ^ w); }
                }
            }
    }
    return e;
}


/* FBI draws Gouraud ramps (no dithering, no CPU pixel data). Unlike fills
   and stripes, the two chips of one memory word get DIFFERENT values.
   Rows of a band are identical, so each column is checked against the
   majority of its band. *mixed counts column pairs whose two chips differ
   in bit 7 (to show that combination was really drawn). */
static unsigned long pt_ramp(FxU16 *xm, unsigned long *tested, unsigned long *mixed)
{
    static FxU16 px[16][64];
    int band, x, y;
    unsigned long e = 0;
    *tested = 0; *mixed = 0;
    for (band = 0; band < 4; band++) {
        int y0 = band * 16;
        r_reset_state();
        fifo_wait(30);
        ISET(sst->fbzColorPath, SST_RGBSEL_RGBA | SST_CC_PASS);
        r_clip(0, y0, 65, y0 + 16);
        ISET(sst->fbzMode, SST_DRAWBUFFER_FRONT | SST_RGBWRMASK | SST_ENRECTCLIP);
        ISET(sst->r, (FxU32)(band * 40) << 12);
        ISET(sst->g, (FxU32)(band * 4 + 2) << 12);
        ISET(sst->b, (FxU32)(band * 24) << 12);
        ISET(sst->a, 0);
        ISET(sst->drdx, 3L << 12); ISET(sst->dgdx, 4L << 12); ISET(sst->dbdx, 2L << 12);
        ISET(sst->drdy, 0); ISET(sst->dgdy, 0); ISET(sst->dbdy, 0);
        ISET(sst->vA.x, 0); ISET(sst->vA.y, y0 * XY_ONE);
        ISET(sst->vB.x, 400 * XY_ONE); ISET(sst->vB.y, y0 * XY_ONE);
        ISET(sst->vC.x, 0); ISET(sst->vC.y, (y0 + 400) * XY_ONE);
        ISET(sst->triangleCMD, 0);
        wait_render("ramp");
        r_noclip();
        lfb_mode_rw(0, 0);
        for (y = 0; y < 16; y++)
            for (x = 0; x < 64; x += 4) {
                FxU32 d0, d1;
                fb_read64(x, y0 + y, &d0, &d1);
                px[y][x] = (FxU16)d0; px[y][x + 1] = (FxU16)(d0 >> 16);
                px[y][x + 2] = (FxU16)d1; px[y][x + 3] = (FxU16)(d1 >> 16);
            }
        for (x = 0; x < 64; x++) {
            /* majority value of the column */
            int i, j, best = 0, bc = 0;
            for (i = 0; i < 16; i++) {
                int c = 0;
                for (j = 0; j < 16; j++) if (px[j][x] == px[i][x]) c++;
                if (c > bc) { bc = c; best = i; }
            }
            for (y = 0; y < 16; y++) {
                (*tested)++;
                if (px[y][x] != px[best][x]) { e++; xm[px_chip(0, x, y0 + y)] |= (FxU16)(px[y][x] ^ px[best][x]); }
            }
            if ((x & 1) && ((px[best][x] ^ px[best][x - 1]) & 0x80)) (*mixed)++;
        }
    }
    return e;
}

/* ramp error rate vs CPU error rate: the ramps only count as "failing"
   when their rate is at least a quarter of the CPU-written rate */
unsigned long pt_ratio(void)
{
    double rc = R.pt_n ? (double)R.pt_e0 / R.pt_n : 0, rr = R.pt_nramp ? (double)R.pt_eramp / R.pt_nramp : 0;
    return rr > 0 ? (unsigned long)(rc / rr + 0.5) : 0;
}
int pt_ramp_major(void)
{
    return R.pt_eramp && R.pt_nramp && R.pt_n &&
           (double)R.pt_eramp / R.pt_nramp * 4.0 >= (double)R.pt_e0 / R.pt_n;
}

static void pt_line(const char *what, unsigned long e, unsigned long n, FxU16 *xm)
{
    out("    %-36s %6lu/%-6lu", what, e, n);
    if (e) out("  %04x %04x %04x %04x", xm[0], xm[1], xm[2], xm[3]);
    out("\n");
}

static void pt_test(void)
{
    FxU16 x0[4] = {0,0,0,0}, x1[4] = {0,0,0,0}, xf[4] = {0,0,0,0}, xr[4] = {0,0,0,0};
    FxU16 xi[4] = {0,0,0,0}, xg[4] = {0,0,0,0};
    unsigned long ntest = 0, nmix = 0;
    unsigned long n = (unsigned long)FB_W * PT_H;
    int s;
    sub("memory or PCI write path?  (wrong/tested pixels, wrong bits FB-A..D)");
    R.pt_e0 = R.pt_e1 = 0;
    for (s = 0; s < 3; s++) {
        R.pt_e0 += pt_cpu(0, 0, 0x5150 + s, x0);
        R.pt_e1 += pt_cpu(1, 0, 0x5150 + s, x1);
    }
    R.pt_eff = pt_cpu(0, 1, 0, xf);
    R.pt_eiso = pt_cpu(0, 2, 0x5150, xi);
    R.pt_erd = pt_fbi(xr);
    R.pt_eramp = pt_ramp(xg, &ntest, &nmix);
    R.pt_nramp = ntest;
    R.pt_n = n * 3;
    R.pt_ran = 1;
    pt_line("CPU random data, 0 write wait states", R.pt_e0, n * 3, x0);
    pt_line("CPU random data, 1 write wait state", R.pt_e1, n * 3, x1);
    pt_line("CPU writes FFFF, 0 write wait states", R.pt_eff, n, xf);
    pt_line("CPU random, one write at a time", R.pt_eiso, n, xi);
    pt_line("FBI draws stripes (no CPU data)", R.pt_erd, 512UL * PT_H, xr);
    pt_line("FBI draws ramps, chips differ (2.0)", R.pt_eramp, ntest, xg);
    out("    (ramps: each column vs. its band - finds errors that come and go;\n"
        "     in %lu column pairs the two chips of a word differed in bit 7)\n", nmix);
    out("    (0 write wait states = 3dfx default, 1 = SET SST_SLOWPCIWR=1)\n");
    if (fb_alias_fault() && !(R.pt_e0 > 100 && R.pt_e1 * 5 < R.pt_e0)) {
        out("    -> the cells alias (see above): that alone makes CPU-written random data\n"
            "       fail, while fills, stripes and ramps (the same in every row) read\n"
            "       back clean. This table says nothing about the write path then.\n");
        return;
    }
    if (R.pt_e0 > 100 && R.pt_e1 * 5 < R.pt_e0) {
        outa(A_WARN, "    -> one extra PCI clock per write makes the errors (mostly) go away:\n");
        out("       the data arrives late on the CPU->card write path. The DRAM stores\n"
            "       and returns the bits fine. Look at the PCI AD line(s) of those bits.\n");
    } else if (R.pt_e0 > 100 && R.pt_eramp && !pt_ramp_major()) {
        out("    -> FBI-drawn ramps: only a few errors, about %lu times rarer than in\n"
            "       CPU-written data. That HINTS at the way CPU data arrives, but the\n"
            "       ramps are only compared with themselves and the stripes keep bit\n"
            "       pairs equal, so both can miss a memory-side fault. Section 4b\n"
            "       checks FBI-drawn data against exact values and has the final word.\n",
            pt_ratio());
    } else if (R.pt_e0 > 100 && R.pt_eramp) {
        out("    -> the FBI's OWN writes fail too when the two chips of a memory word\n"
            "       differ (ramps), but not when they are equal (fills, stripes):\n"
            "       not the PCI bus. The FBI -> DRAM data lines of those bits are\n"
            "       disturbed during writes (DRAM pin, trace, via, FBI pin).\n");
    } else if (R.pt_e0 > 100 && !R.pt_erd) {
        out("    -> FBI-drawn stripes and ramps read back clean, CPU-written data does\n"
            "       not. Careful: the stripes keep every bit pair equal and the ramps\n"
            "       are only compared with themselves - section 4b checks FBI-drawn\n"
            "       data against exact values and has the final word.\n");
        if (R.pt_eiso * 3 * 5 < R.pt_e0)
            out("       Single, separated writes are clean: it only happens when writes\n"
                "       follow each other at full PCI speed.\n");
        else
            out("       Even single, separated writes fail.\n");
    }
    else if (R.pt_erd)
        out("    -> even FBI-drawn data reads back wrong: DRAM or the read path.\n");
}

static void fb_write_pair(int x, int y, FxU16 a, FxU16 b)
{
    if (opt.sim == SIM_FBADDR) y &= ~(1 << opt.simA);
    lfb_wr32(x, y, sim_wr((FxU32)a | ((FxU32)b << 16), WP_LFB16));
}

void t_fb(void)
{
    FxU16 pats[40];
    int np, i, g, l, buf, x, y, pass, nshow = 0;
    FxU32 i0;
    unsigned long errs = 0;
    hr("4  Frame buffer memory (FBI DRAM, 4 chips x 16 bit)");
    R.fbdata.ran = R.fbaddr.ran = 1;
    if (skipped()) { R.fbdata.ran = R.fbaddr.ran = 0; return; }
    memset(R.fb_s0, 0, sizeof(R.fb_s0)); memset(R.fb_s1, 0, sizeof(R.fb_s1));
    memset(R.fb_alias_x, 0, sizeof(R.fb_alias_x)); memset(R.fb_alias_y, 0, sizeof(R.fb_alias_y));
    memset(R.fb_xor, 0, sizeof(R.fb_xor));
    R.fb_alias_buf = 0; R.fb_cells = 0;
    memset(R.fb_al_chip, 0, sizeof(R.fb_al_chip));
    /* the "memory or PCI write path?" table only runs when there are errors:
       without this a second, clean run kept the findings of the first one */
    R.pt_ran = 0;
    R.pt_e0 = R.pt_e1 = R.pt_eff = R.pt_erd = R.pt_eiso = R.pt_eramp = R.pt_nramp = R.pt_n = 0;
    if (g_fb_banked)
        out("  4 MB board, DRAM banking on: banking interleaves both banks, so the buffers\n"
            "  below touch both, but only 1.83 of 4 MB are tested (all of it: section 4d).\n");
    out("  Layout 800x600, front + back buffer = 1.83 of 2 MB tested through the LFB.\n"
        "  Every pixel is counted for the DRAM chip that holds it: FB-A .. FB-D carry\n"
        "  FB_DATA 0-15, 16-31, 32-47, 48-63. Scope menu S -> C finds them on a board.\n");
    sst1InitIdle(sstbase);
    i0 = IGET(sst->fbiInit0);
    ISET(sst->fbiInit0, i0 & ~SST_MEM_FIFO_EN);
    sst1InitIdleFBI(sstbase);
    layout_800();
    ISET(sst->fbzMode, SST_RGBWRMASK | SST_ZAWRMASK | SST_DRAWBUFFER_FRONT);
    wait_render("fbzMode");

    /* ---- data bits ---- */
    sub("data lines: walking 1 / walking 0 per chip, neighbours carry different bits");
    np = npat16(pats);
    for (buf = 0; buf < 2; buf++) {
        lfb_mode_rw(buf, buf);
        for (i = 0; i < np; i++) {
            for (g = 0; g < 16; g++) {
                int gx = (g * 48) & ~3, gy = g * 37 + buf, c;
                FxU16 v[4], got[4];
                FxU32 d0, d1;
                /* spots in turn in the tiles of FB-A/B and of FB-C/D */
                if ((px_chip(buf, gx, gy) >> 1) != (g & 1)) gx ^= 64;
                c = px_chip(buf, gx, gy);
                for (l = 0; l < 4; l++) {
                    v[l] = rotl16(pats[i], 4 * l);
                    if ((i & 1) && (l & 1)) v[l] = (FxU16)~v[l];
                }
                fb_write_pair(gx, gy, v[0], v[1]);
                fb_write_pair(gx + 2, gy, v[2], v[3]);
                sst1InitIdleFBI(sstbase);
                fb_read64(gx, gy, &d0, &d1);
                got[0] = (FxU16)d0; got[1] = (FxU16)(d0 >> 16);
                got[2] = (FxU16)d1; got[3] = (FxU16)(d1 >> 16);
                for (l = 0; l < 4; l++) {
                    R.fb_s0[c + (l & 1)] |= (FxU16)(v[l] & ~got[l]);
                    R.fb_s1[c + (l & 1)] |= (FxU16)(~v[l] & got[l]);
                }
            }
        }
    }
    chip_table("front+back buffer", R.fb_s0, R.fb_s1);
    {
        FxU16 m[4];
        int bad = 0;
        for (l = 0; l < 4; l++) { m[l] = (FxU16)(R.fb_s0[l] | R.fb_s1[l]); bad |= m[l]; }
        R.fbdata.pass = !bad;
        if (bad) { res(0, "frame buffer data bits wrong:\n"); chip_classify(m); }
        else res(1, "all 64 frame buffer data lines OK\n");
    }

    /* ---- address / cell test ---- */
    sub("address lines + every cell: unique value per pixel, then inverted");
    bridge_clear();
    R.fb_ka = R.fb_jb = -1;
    memset(R.fb_map, 0, sizeof(R.fb_map));
    memset(R.fb_bufmask, 0, sizeof(R.fb_bufmask));
    for (pass = 0; pass < (opt.longmode ? 4 : 2); pass++) {
        int inv = pass & 1;
        for (buf = 0; buf < 2; buf++) {
            lfb_mode_rw(buf, buf);
            for (y = 0; y < FB_H; y++)
                for (x = 0; x < FB_W; x += 2)
                    fb_write_pair(x, y, fbhash(x, y, buf, inv), fbhash(x + 1, y, buf, inv));
            sst1InitIdleFBI(sstbase);
        }
        for (buf = 0; buf < 2; buf++) {
            lfb_mode_rw(buf, buf);
            for (y = 0; y < FB_H; y++) {
                for (x = 0; x < FB_W; x += 2) {
                    static FxU32 dd0, dd1;
                    FxU32 d;
                    int k;
                    if ((x & 3) == 0) fb_read64(x, y, &dd0, &dd1);
                    d = (x & 3) ? dd1 : dd0;
                    if (d != (((FxU32)fbhash(x + 1, y, buf, inv) << 16) | fbhash(x, y, buf, inv)))
                        bridge_add(((FxU32)fbhash(x + 1, y, buf, inv) << 16) | fbhash(x, y, buf, inv), d);
                    for (k = 0; k < 2; k++) {
                        FxU16 got = (FxU16)(k ? d >> 16 : d), exp = fbhash(x + k, y, buf, inv);
                        int xx = x + k, b, c = px_chip(buf, xx, y);
                        if (got == exp) continue;
                        errs++;
                        R.fb_xor[c] |= (FxU16)(got ^ exp);
                        R.fb_map[buf][c][y / 40]++;
                        R.fb_bufmask[buf][c] |= (FxU16)(got ^ exp);
                        if (errs < 100000) {
                            int al = 0;
                            for (b = 0; b < 10; b++) {
                                int ax = xx ^ (1 << b), ay = y ^ (1 << b);
                                if (ax < FB_W && got == fbhash(ax, y, buf, inv)) { R.fb_alias_x[b]++; al = 1; }
                                if (ay < FB_H && got == fbhash(xx, ay, buf, inv)) { R.fb_alias_y[b]++; al = 1; }
                            }
                            if (got == fbhash(xx, y, !buf, inv)) { R.fb_alias_buf++; al = 1; }
                            R.fb_al_chip[c] += al;
                        }
                        if (nshow < 8) {
                            out("    %s x=%3d y=%3d (FB-%c) expect %04x got %04x (xor %04x)\n",
                                buf ? "back " : "front", xx, y, 'A' + c, exp, got, got ^ exp);
                            nshow++;
                        }
                    }
                }
                if ((y & 63) == 0 && key_abort()) { warnl("aborted by ESC\n"); y = FB_H; buf = 2; pass = 9; }
            }
        }
        if (pass < 9) {
            out("    pass %d (%s) done, errors so far %lu\n", pass + 1, inv ? "inverted" : "normal", errs);
            R.fb_cells += 2UL * FB_W * FB_H / 4;       /* both buffers, one chip's share */
        }
    }
    R.fb_err = errs;
    R.fbaddr.pass = (errs == 0 && pass < 9);
    if (!errs && pass >= 9) not_run(&R.fbaddr);
    else if (!errs) res(1, "every cell holds a unique value: no address or cell faults\n");
    else {
        int b, any = 0;
        res(0, "%lu pixel errors.\n", errs);
        out("    wrong bits per chip FB-A..D (xor):  %04x %04x %04x %04x\n",
            R.fb_xor[0], R.fb_xor[1], R.fb_xor[2], R.fb_xor[3]);
        {
            int bb, pp, band;
            out("    error map, 40-row bands top->bottom (. none  o few  # many):\n");
            for (bb = 0; bb < 2; bb++)
                for (pp = 0; pp < 4; pp++) {
                    char line[20];
                    unsigned long tot = 0;
                    for (band = 0; band < 15; band++) {
                        unsigned long c = R.fb_map[bb][pp][band];
                        tot += c;
                        line[band] = (char)(c == 0 ? '.' : c < 200 ? 'o' : '#');
                    }
                    line[15] = 0;
                    if (!tot) continue;
                    out("      %s buffer FB-%c: %s  %7lu errors  bits %04x\n",
                        bb ? "back " : "front", 'A' + pp, line, tot, R.fb_bufmask[bb][pp]);
                }
        }
        for (b = 0; b < 10; b++) {
            if (R.fb_alias_x[b] > 16) { out("    aliasing: pixels differing in x bit %d share a cell (%d hits)\n", b, R.fb_alias_x[b]); any = 1; }
            if (R.fb_alias_y[b] > 16) { out("    aliasing: pixels differing in y bit %d share a cell (%d hits)\n", b, R.fb_alias_y[b]); any = 1; }
        }
        if (R.fb_alias_buf > 16) { out("    aliasing: front and back buffer share cells (%d hits)\n", R.fb_alias_buf); any = 1; }
        if (any) out("    -> a DRAM address line (MA0-MA8), RAS or CAS is open/shorted:\n"
                     "       check the RAS/CAS series arrays and the FBI address pins.\n");
        else if (!R.fbdata.pass) out("    -> errors follow the data-line faults above\n");
        else out("    -> scattered cell errors: weak DRAM, refresh, or power noise\n");
        bridge_report("bit ", &R.fb_ka, &R.fb_jb);
    }
    /* ---- which other line does a failing bit follow? (32-bit word) ---- */
    R.ia_n = 0;
    if (errs || !R.fbdata.pass) {
        static Inter ia;
        FxU16 lm[4];
        int s;
        for (l = 0; l < 4; l++) lm[l] = (FxU16)(R.fb_xor[l] | R.fb_s0[l] | R.fb_s1[l]);
        sub("line interaction: does a failing bit depend on another data line?");
        ia_init(&ia, lm);
        for (s = 0; s < 3; s++) ia_sweep(&ia, (FxU32)s + 1);
        ia_report(&ia, 1);
        gate_test();
    }
    if (errs || !R.fbdata.pass) pt_test();
    /* restore */
    layout_640();
    ISET(sst->fbiInit0, i0);
    sst1InitIdleFBI(sstbase);
    lfb_mode_rw(0, 0);
}

/* ===================================================================== */
/* 4b  Write path map: WHERE does CPU data get corrupted?
   The same kind of random data is written in three LFB pixel formats. In
   each format a given PCI AD line lands on a different bit in memory:
     565: 2 pixels per write, AD n -> bit n of the even (n<16) / odd pixel
     555: 2 pixels per write, but red/green sit ONE bit higher in memory
     888: 1 pixel per write, AD23-19 -> red, AD15-10 -> green, AD7-3 -> blue
   A fault that follows the AD line in every format is lost on the way IN
   (PCI pins, FBI input latch, PCI FIFO). One that stays on the same memory
   bit whatever AD line carries it is on the memory side. One that is only
   in the 16-bit formats is in the FBI's pixel-pair path. Two FBI-only
   tests complete the picture: single-pixel fills whose colour comes
   through the PCI FIFO (colour register c1), and Gouraud bands drawn by the
   FBI with no CPU pixel data at all, checked against exact values. */
#define WM_ROWS 32
static const char *wm_name[3] = { "CPU 565, 2 pixels per write", "CPU 555, 2 pixels per write",
                                  "CPU 888, 1 pixel per write" };

static FxU32 wm_word(FxU32 seed, int x, int y)
{
    return mix32(seed ^ ((FxU32)y << 12) ^ ((FxU32)x * 0x9E3779B1UL) ^ 0x3C00000UL);
}

/* expected 565 pixel for slot s of a word w written in format f */
static FxU16 wm_exp(int f, FxU32 w, int s)
{
    FxU32 d, g5;
    if (f == 0) return (FxU16)(s ? w >> 16 : w);
    if (f == 1) {
        d = s ? (w >> 16) & 0xFFFF : w & 0xFFFF;
        g5 = (d >> 5) & 31;
        return (FxU16)((((d >> 10) & 31) << 11) | (((g5 << 1) | (g5 >> 4)) << 5) | (d & 31));
    }
    return (FxU16)((((w >> 19) & 31) << 11) | (((w >> 10) & 63) << 5) | ((w >> 3) & 31));
}

/* PCI AD line that carries memory bit b of slot s in format f (-1: none) */
static int wm_ad(int f, int s, int b)
{
    if (f == 0) return s * 16 + b;
    if (f == 1) { if (b >= 6) return s * 16 + b - 1; if (b == 5) return -1; return s * 16 + b; }
    if (b >= 11) return b + 8;
    if (b >= 5) return b + 5;
    return b + 3;
}

static FxU32 wm_lfbfmt(int f) { return f == 0 ? SST_LFB_565 : f == 1 ? SST_LFB_555 : SST_LFB_888; }

static void wm_run(int f, FxU32 seed)
{
    int x, y, l, b;
    sst1InitIdleFBI(sstbase);
    g_lfb_rbuf = 0;
    ISET(sst->lfbMode, wm_lfbfmt(f) | SST_LFB_WRITEFRONTBUFFER | SST_LFB_READFRONTBUFFER);
    wait_render("lfbMode");
    for (y = 0; y < WM_ROWS; y++) {
        if (f < 2)
            for (x = 0; x < FB_W; x += 2) lfb_wr32(x, y, sim_wr(wm_word(seed, x, y), WP_LFB16));
        else
            for (x = 0; x < FB_W; x++)
                *(volatile FxU32 *)((char *)sstbase + SST_LFB_ADDR + ((FxU32)y << 12) + ((FxU32)x << 2)) =
                    sim_wr(wm_word(seed, x, y), WP_LFB32);
    }
    sst1InitIdleFBI(sstbase);
    lfb_mode_rw(0, 0);
    for (y = 0; y < WM_ROWS; y++)
        for (x = 0; x < FB_W; x += 4) {
            FxU32 d0, d1, w[4], obs[4];
            FxU16 g[4];
            fb_read64(x, y, &d0, &d1);
            g[0] = (FxU16)d0; g[1] = (FxU16)(d0 >> 16); g[2] = (FxU16)d1; g[3] = (FxU16)(d1 >> 16);
            for (l = 0; l < 4; l++) {
                int px = x + l, slot = f < 2 ? (px & 1) : 0;
                FxU16 e, xr;
                w[l] = wm_word(seed, f < 2 ? (px & ~1) : px, y);
                if (f < 2 && slot) obs[l] = obs[l - 1]; else obs[l] = w[l];
                e = wm_exp(f, w[l], slot);
                xr = (FxU16)(g[l] ^ e);
                R.wp_n[f]++;
                if (xr) { R.wp_e[f]++; R.wp_pos[f][px_chip(0, px, y)] |= xr; }
                for (b = 0; b < 16; b++) {
                    int a = wm_ad(f, slot, b);
                    if (a < 0) continue;
                    R.wp_adn[f][a]++;
                    if ((xr >> b) & 1) {
                        R.wp_ade[f][a]++;
                        obs[l] ^= 1UL << a;
                        R.wp_ad[f] |= 1UL << a;
                    }
                }
                /* one CPU word complete: feed the bridge analysis */
                if (f == 2 || slot) {
                    FxU32 o = obs[l];
                    if (f < 2) { obs[l - 1] = o; }
                    if (o != w[l]) bridge_add(w[l], o);
                }
            }
        }
}

/* FIFO register path: one fast-filled pixel per colour written to c1 */
#define FF_W 128
#define FF_H 32
#define FF_Y 100
static void ff_run(FxU32 seed, unsigned long *misplaced, unsigned long *missing)
{
    static FxU16 px[2 * FF_W * FF_H];
    FxU16 pre = rgb565(PRE_RGB);
    int x, y, n = 0;
    r_reset_state();
    r_fill(0, FF_Y, 2 * FF_W, FF_H, PRE_RGB, 0);
    fifo_wait(8);
    ISET(sst->fbzMode, SST_DRAWBUFFER_FRONT | SST_RGBWRMASK);
    for (y = 0; y < FF_H; y++)
        for (x = 0; x < FF_W; x++) {
            FxU32 c = wm_word(seed, x, y);
            if ((n++ & 7) == 0 && !fifo_wait(40)) { recover(); return; }
            ISET(sst->clipLeftRight, ((FxU32)x << 16) | (FxU32)(x + 1));
            ISET(sst->clipBottomTop, ((FxU32)(FF_Y + y) << 16) | (FxU32)(FF_Y + y + 1));
            ISET(sst->c1, sim_wr(c, WP_FIFOREG));
            ISET(sst->fastfillCMD, 0);
        }
    wait_render("FIFO fills");
    read_block(0, FF_Y, 2 * FF_W, FF_H, px);
    for (y = 0; y < FF_H; y++)
        for (x = 0; x < 2 * FF_W; x++) {
            FxU16 g = px[y * 2 * FF_W + x];
            /* real hardware may fill the clip edge inclusive (x+1, y+1): later
               fills overwrite that, except right of the area -> skip 2 columns */
            if (x >= FF_W) { if (x >= FF_W + 2 && g != pre) (*misplaced)++; continue; }
            {
                FxU32 c = wm_word(seed, x, y);
                FxU16 e = rgb565(c), xr = (FxU16)(g ^ e);
                int b;
                R.ff_n++;
                if (g == pre && e != pre) { (*missing)++; R.ff_e++; continue; }
                if (xr) { R.ff_e++; R.ff_chip[px_chip(0, x, FF_Y + y)] |= xr; }
                for (b = 0; b < 16; b++) {
                    int a = wm_ad(2, 0, b);
                    R.ff_adn[a]++;
                    if ((xr >> b) & 1) { R.ff_ade[a]++; R.ff_ad |= 1UL << a; }
                }
            }
        }
}

/* FBI-drawn Gouraud bands: 32 bands of 64 x 2 pixels, each with its own
   start colour and step per channel, so the two chips of a memory word
   always differ. The exact value of every pixel is known once the pixel
   centre convention is found (the offset that matches most pixels). */
#define GB_N 32
#define GB_Y 160
typedef struct { int r0, g0, b0, dr, dg, db; } Band;

static int gb_chan(int s, int d, int k, int off)
{
    long v = ((long)s << 12) + (long)d * 4096L * k + ((long)d * 4096L * off) / 2;
    v >>= 12;
    return v < 0 ? 0 : v > 255 ? 255 : (int)v;
}

static FxU16 gb_exp(Band *bd, int k, int off)
{
    int r = gb_chan(bd->r0, bd->dr, k, off), g = gb_chan(bd->g0, bd->dg, k, off),
        b = gb_chan(bd->b0, bd->db, k, off);
    return (FxU16)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}

static void gb_run(FxU32 seed)
{
    static Band bands[GB_N];
    static FxU16 px[16][512];
    unsigned long match[3] = { 0, 0, 0 };
    int i, x, y, o, best = 0;
    for (i = 0; i < GB_N; i++) {
        FxU32 h = mix32(seed + (FxU32)i * 77UL);
        Band *bd = &bands[i];
        int x0 = (i & 7) * 64, y0 = GB_Y + 2 * (i >> 3);
        bd->dr = 1 + (int)(h % 3); bd->dg = 1 + (int)((h >> 4) % 3); bd->db = 1 + (int)((h >> 8) % 3);
        bd->r0 = (int)((h >> 12) % (unsigned)(256 - 66 * bd->dr));
        bd->g0 = (int)((h >> 18) % (unsigned)(256 - 66 * bd->dg));
        bd->b0 = (int)((h >> 24) % (unsigned)(256 - 66 * bd->db));
        r_reset_state();
        fifo_wait(30);
        ISET(sst->fbzColorPath, SST_RGBSEL_RGBA | SST_CC_PASS);
        /* one column more than needed: emulator and hardware treat the right
           clip edge differently; the next band overwrites the extra column */
        r_clip(x0, y0, x0 + 65, y0 + 2);
        ISET(sst->fbzMode, SST_DRAWBUFFER_FRONT | SST_RGBWRMASK | SST_ENRECTCLIP);
        ISET(sst->r, (FxU32)bd->r0 << 12); ISET(sst->g, (FxU32)bd->g0 << 12);
        ISET(sst->b, (FxU32)bd->b0 << 12); ISET(sst->a, 0);
        ISET(sst->drdx, (FxU32)bd->dr << 12); ISET(sst->dgdx, (FxU32)bd->dg << 12);
        ISET(sst->dbdx, (FxU32)bd->db << 12);
        ISET(sst->drdy, 0); ISET(sst->dgdy, 0); ISET(sst->dbdy, 0);
        ISET(sst->vA.x, x0 * XY_ONE); ISET(sst->vA.y, y0 * XY_ONE);
        ISET(sst->vB.x, (x0 + 400) * XY_ONE); ISET(sst->vB.y, y0 * XY_ONE);
        ISET(sst->vC.x, x0 * XY_ONE); ISET(sst->vC.y, (y0 + 400) * XY_ONE);
        ISET(sst->triangleCMD, 0);
        wait_render("band");
    }
    r_noclip();
    lfb_mode_rw(0, 0);
    for (y = 0; y < 8; y++)
        for (x = 0; x < 512; x += 4) {
            FxU32 d0, d1;
            fb_read64(x, GB_Y + y, &d0, &d1);
            px[y][x] = (FxU16)d0; px[y][x + 1] = (FxU16)(d0 >> 16);
            px[y][x + 2] = (FxU16)d1; px[y][x + 3] = (FxU16)(d1 >> 16);
        }
    for (o = 0; o < 3; o++)
        for (i = 0; i < GB_N; i++)
            for (y = 0; y < 2; y++)
                for (x = 0; x < 64; x++)
                    if (px[2 * (i >> 3) + y][(i & 7) * 64 + x] == gb_exp(&bands[i], x, o)) match[o]++;
    for (o = 1; o < 3; o++) if (match[o] > match[best]) best = o;
    R.gb_off = best;
    for (i = 0; i < GB_N; i++) {
        unsigned long be = 0;
        for (y = 0; y < 2; y++)
            for (x = 0; x < 64; x++) {
                int sx = (i & 7) * 64 + x;
                FxU16 g = px[2 * (i >> 3) + y][sx], xr = (FxU16)(g ^ gb_exp(&bands[i], x, best));
                R.gb_n++;
                if (xr) { R.gb_e++; be++; R.gb_chip[px_chip(0, sx, GB_Y + 2 * (i >> 3) + y)] |= xr; }
            }
        if (be > 64) R.gb_bands_bad++;
    }
}

/* which of the four chips hold errors on stored bit b */
static int chips_with(FxU16 *m, int b)
{
    int l, s = 0;
    for (l = 0; l < 4; l++) if ((m[l] >> b) & 1) s |= 1 << l;
    return s;
}

static const char *wpl_text[] = { "", "follows the AD line", "16-bit formats only",
                                  "stays on the same memory bit", "PCI line (register test too)", "unclear" };

/* one-line description of how a failing AD line behaved (for verdict) */
int wp_line_text(int a, char *buf)
{
    sprintf(buf, "AD%d (finger %s): %s", a, pci_pin(a), wpl_text[R.wp_cls[a] < 6 ? R.wp_cls[a] : 5]);
    return R.wp_cls[a];
}

static double wp_rate(int f, int a) { return rate(R.wp_ade[f][a], R.wp_adn[f][a]); }

/* 4b's exact FBI-drawn checks (1-pixel fills, Gouraud bands) fail on
   particular chips: the FBI's own writes are corrupted too. This overrules
   section 4's stripes (bit pairs always equal) and ramps (compared only
   with themselves), which cannot see such a fault. */
int fbi_drawn_fails_4b(void)
{
    return R.wpath.ran && ((R.gb_e && R.gb_chipspec) || (R.ff_e && R.ff_chipspec));
}

/* 2.7: when (nearly) every bit of every chip fails, every AD line "follows"
   its errors in every format simply because every memory bit is wrong:
   the per-line classification means nothing then. */
static int popc16(FxU16 v) { int n = 0; while (v) { n += v & 1; v >>= 1; } return n; }
int fb_wholebus(void)
{
    int l, n = 0;
    for (l = 0; l < 4; l++)
        n += popc16((FxU16)(R.wp_pos[0][l] | R.fb_xor[l] | R.fb_s0[l] | R.fb_s1[l]));
    return n >= 48;
}

/* Section 4 found cells that hold the value of another cell (an address or
   select line that has no effect). Every bit then looks wrong, in every pixel
   format and for every AD line, simply because the cell holds other data:
   neither the per-line classification of 4b nor the whole-bus rule nor "CPU
   data fails, FBI-drawn data is clean" (stripes are the same in every row)
   says anything then. A simulated address fault (/SIM:fbaddr:4) was reported
   as a marginal PCI write path plus a failing memory bus. */
int fb_alias_fault(void)
{
    int b;
    for (b = 0; b < 10; b++) if (R.fb_alias_x[b] > 16 || R.fb_alias_y[b] > 16) return 1;
    return R.fb_alias_buf > 16;
}

/* 2.18: which select or address line? Told by WHICH chips fail completely:
   FB-A + FB-B share RAS and the address lines, FB-C + FB-D the other set, each
   chip has a CAS of its own for both its bytes, WE and OE go to all four.
   Other pairs (A+C, B+D) are the halves of a CPU word: not a select line. */
int fb_select_fault(int *chips)
{
    int l, dead = 0, lo = 0, hi = 0, clean = 0, al = 0, na = 0;
    *chips = 0;
    if (!R.fbdata.ran || !R.fbaddr.ran || !R.fb_cells) return SEL_NONE;
    if (fb_alias_fault()) {
        for (l = 0; l < 4; l++) if (R.fb_al_chip[l] > 16) { al |= 1 << l; na++; }
        *chips = al;
        return na == 1 || al == 0x3 || al == 0xC ? SEL_ADDR : SEL_NONE;
    }
    for (l = 0; l < 4; l++) {
        FxU16 m = (FxU16)(R.fb_s0[l] | R.fb_s1[l] | R.fb_xor[l]);
        unsigned long e = 0;
        int b;
        for (b = 0; b < 16; b++) e += R.fb_map[0][l][b] + R.fb_map[1][l][b];
        if (!m) clean++;
        else if (e < R.fb_cells / 10 * 9) return SEL_NONE;       /* some cells work */
        else if (m == 0xFFFF) dead |= 1 << l;
        else if (m == 0x00FF) lo |= 1 << l;
        else if (m == 0xFF00) hi |= 1 << l;
        else return SEL_NONE;
    }
    *chips = dead | lo | hi;
    if (clean == 3) return dead ? SEL_DEAD : lo ? SEL_LOW : SEL_HIGH;
    if (clean == 2 && (dead == 0x3 || dead == 0xC)) return SEL_DEAD;
    return SEL_NONE;
}

static void wp_classify(void)
{
    int a, nad = 0, npack = 0, nstored = 0, npci = 0, nunc = 0;
    for (a = 0; a < 32; a++) {
        double r565 = wp_rate(0, a), r555, r888;
        int p = a & 15, slot = a >> 4, inf555, obs888, ad555 = 0, ad888 = 0, pos555 = 0, pos888 = 0;
        R.wp_cls[a] = WPL_NONE;
        if (R.wp_ade[0][a] < 16 || r565 < 0.003) continue;
        if (R.pcibus.ran && !R.pcibus.pass && (((R.pci_s0 | R.pci_s1) >> a) & 1)) {
            R.wp_cls[a] = WPL_PCI; npci++; continue;
        }
        inf555 = p >= 5 && p <= 14;
        obs888 = R.wp_adn[2][a] > 500;
        r555 = wp_rate(1, a); r888 = wp_rate(2, a);
        if (inf555) {
            ad555 = r555 >= 0.3 * r565;
            /* memory bit p in this slot's chips, now carrying AD a-1 */
            pos555 = p != 5 && (chips_with(R.wp_pos[1], p) & (slot ? 0xA : 0x5)) &&
                     wp_rate(1, slot * 16 + p - 1) >= 0.3 * r565;
        }
        if (obs888) ad888 = r888 >= 0.3 * r565;
        {
            int a2 = wm_ad(2, 0, p);
            pos888 = a2 != a && (chips_with(R.wp_pos[2], p) & (slot ? 0xA : 0x5)) &&
                     !(chips_with(R.wp_pos[2], p) & (slot ? 0x5 : 0xA)) &&
                     wp_rate(2, a2) >= 0.15 * r565;
        }
        if ((pos555 || pos888) && !ad555 && !ad888) { R.wp_cls[a] = WPL_STORED; nstored++; }
        else if (ad555 && ad888) { R.wp_cls[a] = WPL_AD; nad++; }
        else if (ad555 && !obs888) { R.wp_cls[a] = WPL_AD; nad++; }
        else if (!inf555 && obs888 && ad888) { R.wp_cls[a] = WPL_AD; nad++; }
        else if ((ad555 || !inf555) && obs888 && !ad888 && !pos888) { R.wp_cls[a] = WPL_PACK16; npack++; }
        else { R.wp_cls[a] = WPL_UNCLEAR; nunc++; }
    }
    /* FIFO fills: errors that follow chips (DRAM side) or c1 bits (FIFO) */
    {
        int b, spec = 0, allspread = 0;
        for (b = 0; b < 16; b++) {
            int s = chips_with(R.ff_chip, b);
            if (!s) continue;
            if (s == 0xF) allspread = 1; else spec = 1;
        }
        R.ff_chipspec = spec && !allspread;
    }
    {
        int b, spec = 0, allspread = 0;
        for (b = 0; b < 16; b++) {
            int s = chips_with(R.gb_chip, b);
            if (!s) continue;
            if (s == 0xF) allspread = 1; else spec = 1;
        }
        R.gb_chipspec = spec && !allspread && R.gb_bands_bad < 4;
    }
    R.wp_class = WPC_NONE;
    if (npci) R.wp_class = WPC_PCI;
    else if (fb_alias_fault()) R.wp_class = WPC_ALIAS;
    else if (fb_wholebus()) R.wp_class = WPC_WHOLEBUS;
    else if (nad && nad >= npack && nad >= nstored) {
        int fifo = 0, testable = 0;
        for (a = 0; a < 32; a++)
            if (R.wp_cls[a] == WPL_AD && R.ff_adn[a] > 500) {
                testable = 1;
                if (rate(R.ff_ade[a], R.ff_adn[a]) >= 0.3 * wp_rate(0, a) && !R.ff_chipspec) fifo = 1;
            }
        R.wp_class = fifo ? WPC_FIFO : WPC_LFBPATH;
        (void)testable;
    } else if (npack && npack >= nstored) R.wp_class = WPC_PACK16;
    else if (nstored) R.wp_class = (R.gb_e && R.gb_chipspec) || (R.ff_e && R.ff_chipspec)
                                   ? WPC_MEMSIDE_DRAM : WPC_MEMSIDE_FBI;
    else if (nunc) R.wp_class = WPC_UNCLEAR;
    else if ((R.gb_e && R.gb_chipspec) || (R.ff_e && R.ff_chipspec)) R.wp_class = WPC_MEMSIDE_DRAM;
}

static void wm_line(const char *what, unsigned long e, unsigned long n, FxU16 *m, const char *extra)
{
    out("    %-38s %6lu/%-6lu", what, e, n);
    if (e && m) out("  %04x %04x %04x %04x", m[0], m[1], m[2], m[3]);
    out("%s\n", extra ? extra : "");
}

void t_wpath(void)
{
    FxU32 i0;
    int f, a;
    unsigned long misplaced = 0, missing = 0;
    char ex[60];
    hr("4b Write path map: where does CPU-written data go wrong?");
    R.wpath.ran = 1;
    if (skipped()) { R.wpath.ran = 0; return; }
    memset(R.wp_n, 0, sizeof(R.wp_n)); memset(R.wp_e, 0, sizeof(R.wp_e));
    memset(R.wp_adn, 0, sizeof(R.wp_adn)); memset(R.wp_ade, 0, sizeof(R.wp_ade));
    memset(R.wp_pos, 0, sizeof(R.wp_pos)); memset(R.wp_ad, 0, sizeof(R.wp_ad));
    memset(R.ff_adn, 0, sizeof(R.ff_adn)); memset(R.ff_ade, 0, sizeof(R.ff_ade));
    memset(R.ff_chip, 0, sizeof(R.ff_chip)); memset(R.gb_chip, 0, sizeof(R.gb_chip));
    R.ff_n = R.ff_e = R.ff_ad = 0; R.gb_n = R.gb_e = 0; R.gb_bands_bad = 0;
    R.wp_ka = R.wp_jb = -1;
    out("  The same random data in three pixel formats: each format puts a PCI AD\n"
        "  line on a different memory bit. Errors that follow the AD line = lost on\n"
        "  the way IN; errors that stay on one memory bit = memory side.\n");
    sst1InitIdle(sstbase);
    i0 = IGET(sst->fbiInit0);
    ISET(sst->fbiInit0, i0 & ~SST_MEM_FIFO_EN);
    sst1InitIdleFBI(sstbase);
    layout_800();
    ISET(sst->fbzMode, SST_RGBWRMASK | SST_DRAWBUFFER_FRONT);
    wait_render("fbzMode");
    bridge_clear();
    for (f = 0; f < 3; f++) {
        wm_run(f, 0xA0 + (FxU32)f);
        wm_run(f, 0xB0 + (FxU32)f);
    }
    ff_run(0xC1, &misplaced, &missing);
    ff_run(0xC2, &misplaced, &missing);
    gb_run(0xD1);
    gb_run(0xD2);
    layout_640();
    ISET(sst->fbiInit0, i0);
    sst1InitIdleFBI(sstbase);
    r_reset_state();
    lfb_mode_rw(0, 0);
    wp_classify();

    out("    %-38s %13s  wrong bits, FB-A..D\n", "path", "wrong/tested");
    for (f = 0; f < 3; f++) wm_line(wm_name[f], R.wp_e[f], R.wp_n[f], R.wp_pos[f], NULL);
    ex[0] = 0;
    if (misplaced || missing) sprintf(ex, "\n      (%lu misplaced, %lu missing)", misplaced, missing);
    wm_line("FIFO register c1 -> 1-pixel fills", R.ff_e, R.ff_n, R.ff_chip, ex);
    sprintf(ex, " c%s", R.gb_off == 0 ? "0" : R.gb_off == 1 ? "+0.5" : "+1");
    wm_line("FBI-drawn bands, chips differ", R.gb_e, R.gb_n, R.gb_chip, ex);

    if (R.wp_e[0] | R.wp_e[1] | R.wp_e[2]) {
        out("  -- per AD line (rate = wrong / tested writes of that line):\n");
        for (a = 31; a >= 0; a--) {
            int any = (int)(((R.wp_ad[0] | R.wp_ad[1] | R.wp_ad[2]) >> a) & 1);
            if (!any || R.wp_ade[0][a] + R.wp_ade[1][a] + R.wp_ade[2][a] < 8) continue;
            out("    AD%-2d %-4s %-12s 565 %5.1f%%  555 ", a, pci_pin(a),
                a >= 16 ? "(odd pixel)" : "(even pixel)", wp_rate(0, a) * 100);
            if (R.wp_adn[1][a]) out("%5.1f%%", wp_rate(1, a) * 100); else out("  -- ");
            out("  888 ");
            if (R.wp_adn[2][a]) out("%5.1f%%", wp_rate(2, a) * 100); else out("  -- ");
            out("  FIFO ");
            if (R.ff_adn[a]) out("%5.1f%%", rate(R.ff_ade[a], R.ff_adn[a]) * 100); else out("  -- ");
            out("\n");
            if (R.wp_cls[a]) outa(R.wp_cls[a] == WPL_UNCLEAR ? A_NORM : A_WARN, "          -> %s\n",
                                  wpl_text[R.wp_cls[a]]);
        }
        out("    ('--' = this format cannot carry that line to a memory bit)\n");
        g_bridge_neutral = 1;
        bridge_report("AD", &R.wp_ka, &R.wp_jb);
        g_bridge_neutral = 0;
    }
    {
        int bad = R.wp_e[0] || R.wp_e[1] || R.wp_e[2] || R.ff_e || R.gb_e || misplaced;
        R.wpath.pass = !bad;
        if (!bad) { res(1, "every write path delivers the data unchanged\n"); return; }
    }
    switch (R.wp_class) {
    case WPC_PCI:
        res(0, "the failing AD line fails the register test too: the PCI line itself\n"
               "         (edge finger, trace, via, FBI pin) or the slot\n");
        break;
    case WPC_FIFO:
        res(0, "the error follows the AD line in every pixel format AND in colour\n"
               "         registers sent through the PCI FIFO, but not in the init-register\n"
               "         test (3b, which bypasses the FIFO): the FBI's PCI FIFO / input\n"
               "         data path inside the chip%s\n",
            R.pcibus.ran && R.pcibus.pass ? "" : " (or the PCI line: 3b did not pass)");
        break;
    case WPC_LFBPATH:
        res(0, "the error follows the AD line in every pixel format, colour registers\n"
               "         arrive fine: lost on the way IN for pixel/texel data, before the\n"
               "         FBI splits words into pixels.\n         %s\n",
            R.pcibus.ran && R.pcibus.pass
                ? "Register writes pass (3b), so the pins and traces carry it: the\n         FBI's LFB/texture write path inside the chip."
                : "Check that AD line and the FBI.");
        break;
    case WPC_PACK16:
        res(0, "the error appears only when the FBI unpacks 16-bit pixel pairs\n"
               "         (565/555), not with one 32-bit pixel per write: inside the FBI\n"
               "         (pixel-pair path)\n");
        break;
    case WPC_MEMSIDE_DRAM:
        res(0, "the error stays on the same memory bit whatever AD line carries it,\n"
               "         and FBI-drawn data fails in the same chip(s): the DRAM data bus side\n"
               "         (DRAM pins, DQ traces/vias, FBI memory pins, the DRAM itself)\n");
        if (R.pt_ran && R.pt_e0 > 100 && !pt_ramp_major())
            out("         This overrules section 4's hint at the CPU write path: the exact\n"
                "         FBI-drawn check here fails, section 4's stripes and ramps could\n"
                "         not see it.\n");
        break;
    case WPC_WHOLEBUS:
        res(0, "nearly every bit of every chip fails, in every format and for FBI-drawn\n"
               "         data too: not one line, the whole memory bus. Memory configuration\n"
               "         (%s), a second DRAM bank or chip driving the\n"
               "         bus at the wrong time, DRAM supply / clock, or the FBI's memory\n"
               "         controller. The per-AD-line table above is no help here.\n",
            R.fb_mb_3dfx == 4 ? (g_fb_banked ? "4 MB, banking on" : "4 MB board tested with banking OFF")
                              : "banking, timing");
        break;
    case WPC_MEMSIDE_FBI:
        res(0, "the error stays on the same memory bit whatever AD line carries it,\n"
               "         but FBI-drawn data is clean: the FBI's LFB -> memory write stage\n");
        break;
    case WPC_ALIAS:
        res(0, "section 4 found cells that hold the data of other cells (aliasing): an\n"
               "         address or select line of the memory. Every bit then looks wrong in\n"
               "         every format, so the per-AD-line table above says nothing about\n"
               "         the write path.\n");
        break;
    default:
        if (R.gb_e && !R.gb_chipspec)
            res(0, "FBI-drawn bands are wrong as a whole (not per chip): the FBI's iterators\n"
                   "         or the register values it received\n");
        else
            res(0, "errors found, but the pattern fits no single path (see the table)\n");
        break;
    }
}

/* ===================================================================== */
/* 4c Read path: is the data stored wrong, or read back wrong?
   Every other test reads back the same way: 32-bit LFB reads in 565, so
   bit b of the odd pixel (FB-B, FB-D) ALWAYS returns on PCI AD(16+b) and bit
   b of the even pixel on AD b. Section 4b varies the way IN (pixel formats),
   this test varies the way OUT. One random frame is written ONCE, then
   - read 4 times the normal way (2x forward, 2x backward): a wrong bit that
     changes between reads is made on the read; one that is the same every
     time was stored wrong (or the cell is bad);
   - read with the FBI's own read word swap / byte swizzle (lfbMode bits
     15 and 16): the same memory bit now comes back on another AD line.
     An error that stays on the memory bit is on the memory side; one that
     stays on the AD line is in the FBI's read path (or the PCI output). */
#define RP_ROWS 64
#define RP_READS 4
static FxU16 rp_or[RP_ROWS][FB_W], rp_and[RP_ROWS][FB_W];
static const FxU32 rp_bits[3] = { SST_LFB_READ_SWAP16, SST_LFB_READ_BYTESWAP,
                                  SST_LFB_READ_SWAP16 | SST_LFB_READ_BYTESWAP };
static const char *rp_mname[3] = { "word swap", "byte swizzle", "swap + swizzle" };
static const char *rp_xname[4] = { "none", "words swapped", "bytes reversed", "bytes swapped in each word" };

static FxU16 rp_px(int x, int y) { return hash16(0x4C0000UL ^ ((FxU32)y << 10) ^ (FxU32)x); }
static FxU32 rp_exp(int x, int y) { return (FxU32)rp_px(x, y) | ((FxU32)rp_px(x + 1, y) << 16); }

/* the four ways the FBI can hand a 32-bit word out; each is its own inverse */
static FxU32 rp_xf(int k, FxU32 v)
{
    switch (k) {
    case 1: return (v << 16) | (v >> 16);
    case 2: return (v >> 24) | ((v >> 8) & 0xFF00UL) | ((v << 8) & 0xFF0000UL) | (v << 24);
    case 3: return ((v >> 8) & 0x00FF00FFUL) | ((v << 8) & 0xFF00FF00UL);
    }
    return v;
}

/* AD line that carries word bit i under transform k */
static int rp_pos(int k, int i)
{
    FxU32 v = rp_xf(k, 1UL << i);
    int a = 0;
    while (a < 31 && !((v >> a) & 1)) a++;
    return a;
}

static void rp_mode(FxU32 bits)
{
    g_lfb_rbuf = 0;
    ISET(sst->lfbMode, SST_LFB_565 | SST_LFB_WRITEFRONTBUFFER | SST_LFB_READFRONTBUFFER | bits);
    wait_render("lfbMode");
}

/* one read as the PCI bus sees it. Simulated faults are applied where
   they would sit: memory side before the FBI's swap, read path after. */
static FxU32 rp_read(int x, int y, int k)
{
    FxU32 r, m;
    if (opt.sim == SIM_FBADDR) y &= ~(1 << opt.simA);
    r = lfb_rd32_raw(x, y);
    m = rp_xf(k, r);
    r = rp_xf(k, sim_dram(0, x, y, m));
    return sim_rd(r);
}

/* which transform did the FBI apply? (most matching words win) */
static int rp_calibrate(void)
{
    unsigned long hit[4] = { 0, 0, 0, 0 }, n = 0;
    int x, y, k, best = 0;
    for (y = 0; y < 4; y++)
        for (x = 0; x < FB_W; x += 2) {
            FxU32 r = lfb_rd32_raw(x, y), e = rp_exp(x, y);
            n++;
            for (k = 0; k < 4; k++) if (rp_xf(k, e) == r) hit[k]++;
        }
    for (k = 1; k < 4; k++) if (hit[k] > hit[best]) best = k;
    return hit[best] * 2 > n ? best : -1;
}

int rp_readpath(void) { return R.rpath.ran && R.rp_class == RPC_READPATH; }

/* ---- value map: every 16-bit value once in a failing chip ----
   Pass A: value v in the chip, the other pixel of the word 0000; read twice.
   Pass B: the same, the other pixel random.  Pass C: pass A written again.
   Pass D: like A, but every value in another place (2.17).
   Same failing values in A and its re-read -> nothing random on the read;
   A and C equal -> nothing random on the write; A and B equal -> the other
   chip does not matter; A and D fail for the same VALUES -> the data decides,
   at the same PLACES -> the cells / the address decide. Then: which bits of
   the value decide it?
   Only pixels of the failing chip are used, and the values are shuffled over
   them. Up to 2.16 the value was tied to the pixel's position (v -> x, y) and
   half of the values landed in another chip: the position of the good chip
   looked like bits 4, 9 and 12 "deciding" the failure. */
static unsigned char rv_a[8192], rv_a2[8192], rv_b[8192], rv_c[8192], rv_d[8192];
#define RVSET(m, v) ((m)[(v) >> 3] |= (unsigned char)(1 << ((v) & 7)))
#define RVGET(m, v) (((m)[(v) >> 3] >> ((v) & 7)) & 1)

/* the value in place s (0 .. 65535); order 0 or 1. Every step can be undone,
   so each value comes exactly once. */
static unsigned rv_val(unsigned s, int order)
{
    unsigned v = (s * 0x9E35u + (order ? 0x4D2Bu : 0x1B56u)) & 0xFFFFu;
    v ^= v >> 7;
    v = (v * (order ? 0x6255u : 0x2C1Bu)) & 0xFFFFu;
    return v ^ (v >> 9);
}

/* place s: the word (x even) of one of the 128 tiles x 512 words that hold
   this chip, 6 tiles per tile row, 352 pixel rows */
static void rv_place(int chip, unsigned s, int *x, int *y)
{
    int tile = (int)(s >> 9), row = tile / 6 * 16, col = tile % 6 * 128;
    if (((px_chip(0, col, row) ^ chip) & 2) != 0) col += 64;
    *x = col + (int)(s & 31) * 2;
    *y = row + (int)((s >> 5) & 15);
}

static void rv_write(int chip, int ctx, int order)
{
    unsigned s;
    int x, y;
    for (s = 0; s < 65536u; s++) {
        FxU16 v = (FxU16)rv_val(s, order), o = ctx ? hash16(0x7700000UL ^ s) : 0;
        rv_place(chip, s, &x, &y);
        if (chip & 1) fb_write_pair(x, y, o, v); else fb_write_pair(x, y, v, o);
    }
    sst1InitIdleFBI(sstbase);
}

/* read back: mark the values whose bit b came back wrong */
static void rv_read(int chip, int b, int order, unsigned char *m)
{
    unsigned s;
    int x, y;
    memset(m, 0, 8192);
    for (s = 0; s < 65536u; s++) {
        unsigned v = rv_val(s, order);
        FxU32 d;
        rv_place(chip, s, &x, &y);
        d = rp_read(x, y, 0);
        if (((((chip & 1) ? d >> 16 : d) ^ v) >> b) & 1) RVSET(m, v);
    }
}

/* A and D: do the same places fail, whatever value they hold? */
static double rv_same_place(void)
{
    unsigned long both = 0, either = 0;
    unsigned s;
    for (s = 0; s < 65536u; s++) {
        unsigned a = rv_val(s, 0), d = rv_val(s, 1);
        int p = RVGET(rv_a, a), q = RVGET(rv_d, d);
        both += p & q; either += p | q;
    }
    return either ? (double)both / (double)either : 1.0;
}

static double rv_same(unsigned char *a, unsigned char *b)
{
    unsigned long both = 0, either = 0;
    int i, k;
    for (i = 0; i < 8192; i++)
        for (k = 0; k < 8; k++) {
            int x = (a[i] >> k) & 1, y = (b[i] >> k) & 1;
            both += x & y; either += x | y;
        }
    return either ? (double)both / (double)either : 1.0;
}

static void rv_map(void)
{
    int v, i, j;
    static const char *kind[] = { "", "DETERMINISTIC: the same values fail every time",
        "depends on what the OTHER pixels around it hold, not only on the value",
        "decided when WRITTEN (at random): stored wrong, reads agree",
        "decided at every READ (at random): re-reads of a value differ",
        "partly fixed, partly random",
        "decided by the PLACE, not by the value: cells or addresses of that DRAM" };
    R.rv_n = 0;
    if (!R.rp_nv) return;
    sub("value map: all 65536 values in the failing chip - which ones fail?");
    out("    (A = other chip of the word 0000, read twice; B = other chip random;\n"
        "     C = A again; D = every value in another place)\n");
    for (v = 0; v < R.rp_nv && R.rv_n < 2; v++) {
        int chip = R.rp_vb[v] >> 4, b = R.rp_vb[v] & 15, k = R.rv_n;
        unsigned long val, n = 0, f0 = 0, f1 = 0, inf[16];
        for (i = 0; i < k; i++) if ((R.rv_vb[i] >> 4) == chip) break;
        if (i < k) continue;                          /* one map per chip */
        rv_write(chip, 0, 0); rv_read(chip, b, 0, rv_a); rv_read(chip, b, 0, rv_a2);
        rv_write(chip, 1, 0); rv_read(chip, b, 0, rv_b);
        rv_write(chip, 0, 0); rv_read(chip, b, 0, rv_c);
        rv_write(chip, 0, 1); rv_read(chip, b, 1, rv_d);
        if (key_abort()) return;
        memset(inf, 0, sizeof(inf));
        for (val = 0; val < 65536UL; val++) {
            int f = RVGET(rv_a, val);
            if (f) { n++; if ((val >> b) & 1) f1++; else f0++; }
            for (j = 0; j < 16; j++)
                if (j != b && f != RVGET(rv_a, val ^ (1UL << j))) inf[j]++;
        }
        R.rv_vb[k] = R.rp_vb[v];
        R.rv_fail[k] = n; R.rv_f0[k] = f0; R.rv_f1[k] = f1;
        R.rv_rd[k] = rv_same(rv_a, rv_a2);
        R.rv_wr[k] = rv_same(rv_a, rv_c);
        R.rv_ctx[k] = rv_same(rv_a, rv_b);
        R.rv_mv[k] = rv_same(rv_a, rv_d);
        R.rv_pos[k] = rv_same_place();
        for (i = 0; i < 3; i++) {                      /* top 3 influences */
            int best = -1;
            for (j = 0; j < 16; j++) {
                int used = 0, q;
                for (q = 0; q < i; q++) if (R.rv_ib[k][q] == j) used = 1;
                if (j == b || used) continue;
                if (best < 0 || inf[j] > inf[best]) best = j;
            }
            R.rv_ib[k][i] = best;
            R.rv_inf[k][i] = (double)inf[best] / 65536.0;
        }
        {   /* the strongest bit as partner: does the bit fail only where they
               differ? And among those values: more failures with many 1s on
               the other lines (a level / supply effect) or with few? */
            int pb = R.rv_ib[k][0];
            unsigned long nd = 0, nh = 0, eh = 0, nl = 0, el = 0;
            for (val = 0; val < 65536UL; val++) {
                int f = RVGET(rv_a, val), ones = 0;
                unsigned long o = val & ~(1UL << b) & ~(1UL << pb);
                if (!(((val >> b) ^ (val >> pb)) & 1)) continue;
                nd += f;
                while (o) { ones += (int)(o & 1); o >>= 1; }
                if (ones >= 7) { nh++; eh += f; } else { nl++; el += f; }
            }
            R.rv_pdiff[k] = rate(nd, n);
            R.rv_pfrac[k] = rate(nd, 32768UL);
            R.rv_phi[k] = rate(eh, nh);
            R.rv_plo[k] = rate(el, nl);
            R.rv_spread[k] = 0;
            for (j = 0; j < 16; j++)
                if (j != b && j != pb && (double)inf[j] / 65536.0 >= 0.03) R.rv_spread[k]++;
        }
        if (!n) R.rv_kind[k] = RV_NONE;
        else if (R.rv_rd[k] < 0.6) R.rv_kind[k] = RV_READ;
        else if (R.rv_rd[k] >= 0.9 && R.rv_wr[k] < 0.6) R.rv_kind[k] = RV_WRITE;
        else if (R.rv_rd[k] >= 0.9 && R.rv_wr[k] >= 0.9)
            R.rv_kind[k] = R.rv_pos[k] >= 0.6 && R.rv_pos[k] > R.rv_mv[k] ? RV_PLACE :
                           R.rv_ctx[k] >= 0.9 && R.rv_mv[k] >= 0.9 ? RV_DET : RV_CTX;
        else R.rv_kind[k] = RV_MIXED;
        R.rv_n++;
        out("    %s bit %d: %lu of 65536 values fail\n"
            "      (%.1f%% of the 0s read 1, %.1f%% of the 1s read 0).\n"
            "      The same values fail: re-read %.0f%%, rewritten %.0f%%, other chip\n"
            "      random %.0f%%, moved to another place %.0f%%.\n"
            "      Same places fail with other values: %.0f%%\n",
            fb_name(chip), b, n, rate(f0, 32768UL) * 100, rate(f1, 32768UL) * 100,
            R.rv_rd[k] * 100, R.rv_wr[k] * 100, R.rv_ctx[k] * 100, R.rv_mv[k] * 100, R.rv_pos[k] * 100);
        if (R.rv_ctx[k] < 0.9 && ((rate(f1, 32768UL) >= 0.97 && rate(f0, 32768UL) <= 0.03) ||
                                  (rate(f0, 32768UL) >= 0.97 && rate(f1, 32768UL) <= 0.03)))
            outa(A_WARN, "      -> always reads %d while the other chip holds 0000, but not with random\n"
                         "         data there: the line picks up its neighbours\n", f0 > f1);
        else if (rate(f1, 32768UL) >= 0.97 && rate(f0, 32768UL) <= 0.03)
            outa(A_WARN, "      -> STUCK LOW: every 1 reads 0, whatever the other bits hold\n");
        else if (rate(f0, 32768UL) >= 0.97 && rate(f1, 32768UL) <= 0.03)
            outa(A_WARN, "      -> STUCK HIGH: every 0 reads 1, whatever the other bits hold\n");
        if (n && R.rv_pdiff[k] >= 0.95)
            out("      fails only where bit %d holds the other value (%.0f%% of the failing\n"
                "      values); of all values where the two differ, %.0f%% fail%s\n",
                R.rv_ib[k][0], R.rv_pdiff[k] * 100, R.rv_pfrac[k] * 100,
                R.rv_pfrac[k] >= 0.97 ? ": a hard short, that bit wins" : "");
        if (n && R.rv_inf[k][0] >= 0.03 &&
            (R.rv_kind[k] == RV_DET || R.rv_kind[k] == RV_CTX || R.rv_kind[k] == RV_MIXED)) {
            out("      decided by: bit %d (%.0f%%), bit %d (%.0f%%), bit %d (%.0f%%)\n"
                "      (share of values where flipping that bit changes the result)\n",
                R.rv_ib[k][0], R.rv_inf[k][0] * 100, R.rv_ib[k][1], R.rv_inf[k][1] * 100,
                R.rv_ib[k][2], R.rv_inf[k][2] * 100);
            if (R.rv_pdiff[k] >= 0.95 && R.rv_pfrac[k] < 0.97 && R.rv_spread[k] >= 5)
                out("      %d further bits have a say; where the two differ it fails in %.0f%%\n"
                    "      with 7+ other 1s, %.0f%% with fewer: %s\n", R.rv_spread[k],
                    R.rv_phi[k] * 100, R.rv_plo[k] * 100,
                    R.rv_phi[k] > R.rv_plo[k] * 1.5 ? "worse with many 1s" :
                    R.rv_plo[k] > R.rv_phi[k] * 1.5 ? "worse with many 0s" : "no clear direction");
        }
        if (n) outa(A_WARN, "      -> %s\n", kind[R.rv_kind[k]]);
    }
}

static void rp_restore(FxU32 i0)
{
    rp_mode(0);
    layout_640();
    ISET(sst->fbiInit0, i0);
    sst1InitIdleFBI(sstbase);
    r_reset_state();
    lfb_mode_rw(0, 0);
}

void t_rpath(void)
{
    int aborted = 0;
    FxU32 i0;
    int x, y, l, b, r, m, k, v;
    unsigned long anyc = 0, flipc = 0;
    int nshown = 0;
    hr("4c Read path: stored wrong, or read back wrong?");
    R.rpath.ran = 1;
    R.rpath.pass = 0;
    R.rp_class = RPC_NONE;
    if (skipped()) { R.rpath.ran = 0; return; }
    memset(R.rp_rd_e, 0, sizeof(R.rp_rd_e)); memset(R.rp_e0, 0, sizeof(R.rp_e0));
    memset(R.rp_any, 0, sizeof(R.rp_any)); memset(R.rp_stable, 0, sizeof(R.rp_stable));
    memset(R.rp_ade0, 0, sizeof(R.rp_ade0)); memset(R.rp_me, 0, sizeof(R.rp_me));
    memset(R.rp_ade, 0, sizeof(R.rp_ade));
    R.rp_follow = R.rp_stay = R.rp_both = 0; R.rp_nv = 0; R.rp_flip = 0;
    R.rv_n = 0;                                 /* value map: only made when a bit fails */
    R.rp_npix = (unsigned long)RP_ROWS * FB_W / 4;
    R.rp_ndw = (unsigned long)RP_ROWS * FB_W / 2;
    out("  Every other test reads back the same way (32-bit LFB reads, 565): bit b\n"
        "  of an odd pixel always returns on PCI AD(16+b). One random frame is written\n"
        "  ONCE, read 4 times, then read with the FBI's word swap / byte swizzle\n"
        "  (lfbMode bits 15/16), which bring each memory bit back on another AD line.\n");
    sst1InitIdle(sstbase);
    i0 = IGET(sst->fbiInit0);
    ISET(sst->fbiInit0, i0 & ~SST_MEM_FIFO_EN);
    sst1InitIdleFBI(sstbase);
    layout_800();
    ISET(sst->fbzMode, SST_RGBWRMASK | SST_DRAWBUFFER_FRONT);
    wait_render("fbzMode");
    rp_mode(0);
    for (y = 0; y < RP_ROWS; y++)
        for (x = 0; x < FB_W; x += 2) fb_write_pair(x, y, rp_px(x, y), rp_px(x + 1, y));
    sst1InitIdleFBI(sstbase);

    /* ---- 4 normal reads: forward, backward, forward, backward ---- */
    for (r = 0; r < RP_READS; r++) {
        for (y = 0; y < RP_ROWS; y++)
            for (k = 0; k < FB_W; k += 2) {
                FxU32 g, e, xr;
                x = (r & 1) ? FB_W - 2 - k : k;
                g = rp_read(x, y, 0);
                e = rp_exp(x, y);
                xr = g ^ e;
                for (m = 0; m < 2; m++) {
                    FxU16 px = (FxU16)(xr >> (16 * m));
                    if (px) R.rp_rd_e[r]++;
                    if (r == 0) { rp_or[y][x + m] = px; rp_and[y][x + m] = px; }
                    else { rp_or[y][x + m] |= px; rp_and[y][x + m] &= px; }
                }
                if (r == 0)
                    for (b = 0; b < 32; b++)
                        if ((xr >> b) & 1) {
                            R.rp_ade0[b]++;
                            R.rp_e0[px_chip(0, x, y) + (b >> 4)][b & 15]++;
                        }
            }
        if (key_abort()) { warnl("aborted by ESC\n"); aborted = 1; break; }
    }
    for (y = 0; y < RP_ROWS; y++)
        for (x = 0; x < FB_W; x++) {
            l = px_chip(0, x, y);
            for (b = 0; b < 16; b++) {
                if ((rp_or[y][x] >> b) & 1) R.rp_any[l][b]++;
                if ((rp_and[y][x] >> b) & 1) R.rp_stable[l][b]++;
            }
        }

    /* ---- the same frame through the FBI's read swap / swizzle ---- */
    for (m = 0; m < 3; m++) {
        rp_mode(rp_bits[m]);
        R.rp_map[m] = rp_calibrate();
        if (R.rp_map[m] <= 0) continue;            /* not supported / unclear */
        k = R.rp_map[m];
        for (y = 0; y < RP_ROWS; y++)
            for (x = 0; x < FB_W; x += 2) {
                FxU32 g = rp_read(x, y, k), e = rp_exp(x, y), xr = g ^ rp_xf(k, e);
                if (!xr) continue;
                for (b = 0; b < 32; b++) {
                    int a = rp_pos(k, b);
                    if ((xr >> a) & 1) {
                        R.rp_me[m][px_chip(0, x, y) + (b >> 4)][b & 15]++;
                        R.rp_ade[m][a]++;
                    }
                }
            }
    }
    rp_mode(0);

    /* ---- report: repeated reads ---- */
    sub("the same frame read 4 times (forward, backward, forward, backward)");
    out("    wrong pixels per read:");
    for (r = 0; r < RP_READS; r++) out("  %lu", R.rp_rd_e[r]);
    out("   (of %lu)\n", R.rp_npix * 4);
    for (l = 0; l < 4; l++)
        for (b = 15; b >= 0; b--) {
            unsigned long e0 = R.rp_e0[l][b];
            if (e0 < 16 || rate(e0, R.rp_npix) < 0.002) continue;
            anyc += R.rp_any[l][b];
            flipc += R.rp_any[l][b] - R.rp_stable[l][b];
            if (++nshown > 6) continue;              /* address faults: many bits */
            if (R.rp_nv < 4) R.rp_vb[R.rp_nv++] = l * 16 + b;
            out("    FB-%c bit %2d (AD%-2d): %5.1f%% wrong per read; of the %lu cells ever wrong,\n"
                "         %lu (%.0f%%) wrong in every read, %lu (%.0f%%) change from read to read\n",
                'A' + l, b, (l & 1) * 16 + b, rate(e0, R.rp_npix) * 100, R.rp_any[l][b],
                R.rp_stable[l][b], rate(R.rp_stable[l][b], R.rp_any[l][b]) * 100,
                R.rp_any[l][b] - R.rp_stable[l][b],
                rate(R.rp_any[l][b] - R.rp_stable[l][b], R.rp_any[l][b]) * 100);
        }
    if (nshown > 6) out("    (+%d more failing bits, counted in the share below)\n", nshown - 6);
    if (!R.rp_nv) {
        unsigned long ne = R.rp_rd_e[0] + R.rp_rd_e[1] + R.rp_rd_e[2] + R.rp_rd_e[3], sw = 0;
        int nsk = 0;
        for (m = 0; m < 3; m++) {
            for (b = 0; b < 32; b++) sw += R.rp_ade[m][b];
            if (R.rp_map[m] <= 0) nsk++;
        }
        if (aborted) { not_run(&R.rpath); rp_restore(i0); return; }
        R.rpath.pass = 1;
        if (ne + sw == 0)
            res(1, "the frame reads back exactly, 4 times%s\n",
                nsk == 3 ? "" : " and through the FBI's read swap");
        else if (!ne)
            warnl("normal reads are clean, the swapped reads had %lu wrong bits\n", sw);
        else
            warnl("%lu scattered read errors, no bit fails often enough to analyse\n", ne + sw);
        if (nsk) out("    (read swap: %d of 3 modes not available on this FBI / emulator)\n", nsk);
        rp_restore(i0);
        return;
    }
    R.rp_flip = rate(flipc, anyc);
    out("    (a coin flip at every read leaves ~7%% of those cells wrong in all 4 reads,\n"
        "     a value stored wrong ~100%%)\n");
    if (R.rp_flip >= 0.5)
        out("    -> the wrong value CHANGES between reads of the same cell: the error\n"
            "       is made while reading (on the way out), not stored in the DRAM\n");
    else if (R.rp_flip <= 0.15)
        out("    -> the same cells are wrong in every read: nothing random on the read.\n"
            "       Stored wrong, or misread the same way every time (data-dependent)\n");
    else
        out("    -> partly stored wrong, partly misread\n");

    /* ---- report: read swap ---- */
    sub("read swap: does the error stay on the memory bit or on the AD line?");
    for (m = 0; m < 3; m++)
        out("    %-15s FBI hands the word out with %s\n", rp_mname[m],
            R.rp_map[m] < 0 ? "an unknown order - mode skipped" :
            R.rp_map[m] == 0 ? "no change (bit ignored) - mode skipped" : rp_xname[R.rp_map[m]]);
    for (v = 0; v < R.rp_nv; v++) {
        int lv = R.rp_vb[v] >> 4, bv = R.rp_vb[v] & 15, i = (lv & 1) * 16 + bv;
        double rm0 = rate(R.rp_e0[lv][bv], R.rp_npix), ra0 = rate(R.rp_ade0[i], R.rp_ndw);
        out("    FB-%c bit %d: normal read on AD%d  wrong %.1f%%  (AD%d: %.1f%% of reads)\n",
            'A' + lv, bv, i, rm0 * 100, i, ra0 * 100);
        for (m = 0; m < 3; m++) {
            int kk = R.rp_map[m], a, q, ql, amb = 0;
            double rm, ra;
            const char *verd;
            if (kk <= 0) continue;
            a = rp_pos(kk, i);
            /* AD i now carries word bit q: if that bit fails by itself, this
               mode cannot tell the two apart */
            for (q = 0; q < 32 && rp_pos(kk, q) != i; q++) ;
            for (ql = (q >> 4); ql < 4; ql += 2)
                if (rate(R.rp_e0[ql][q & 15], R.rp_npix) >= 0.25 * rm0) amb = 1;
            rm = rate(R.rp_me[m][lv][bv], R.rp_npix);
            ra = rate(R.rp_ade[m][i], R.rp_ndw);
            if (amb) verd = "n/a (AD line carries another failing bit)";
            else if (rm >= 0.4 * rm0 && ra < 0.25 * ra0) { verd = "STAYS on the memory bit"; R.rp_stay++; }
            else if (ra >= 0.4 * ra0 && rm < 0.25 * rm0) { verd = "FOLLOWS the AD line"; R.rp_follow++; }
            else if (rm >= 0.4 * rm0 && ra >= 0.4 * ra0) { verd = "both (two faults?)"; R.rp_both++; }
            else verd = "unclear";
            out("      %-14s bit now on AD%-2d %5.1f%% wrong, AD%-2d now FB-%c bit %-2d %5.1f%%\n"
                "                      -> %s\n",
                rp_mname[m], a, rm * 100, i, 'A' + (lv & 2) + (q >> 4), q & 15, ra * 100, verd);
        }
    }

    if (nshown <= 6) rv_map();
    else { R.rv_n = 0; out("    (value map skipped: %d failing bits - an address fault or a whole chip)\n", nshown); }
    rp_restore(i0);

    /* ---- verdict ---- */
    if (R.rp_follow && !R.rp_stay) R.rp_class = RPC_READPATH;
    else if (R.rp_stay && !R.rp_follow)
        R.rp_class = R.rp_flip >= 0.5 ? RPC_MEM_READ : R.rp_flip <= 0.15 ? RPC_MEM_STORED : RPC_MEM_MIXED;
    else if (!R.rp_stay && !R.rp_follow && !R.rp_both)
        R.rp_class = R.rp_flip >= 0.5 ? RPC_FLIP : R.rp_flip <= 0.15 ? RPC_STABLE : RPC_UNCLEAR;
    else R.rp_class = RPC_UNCLEAR;
    switch (R.rp_class) {
    case RPC_READPATH:
        res(0, "the data in memory is RIGHT: the error follows the PCI AD line on the\n"
               "         READ, whatever memory bit it carries. %s\n",
            R.pcibus.ran && R.pcibus.pass
                ? "Register reads on that line pass\n         (3b): the FBI's LFB read path (memory data -> PCI output) inside\n         the chip."
                : "Check that AD line (3b did not\n         pass) and the FBI.");
        out("    Sections 4, 4b, 5 and 7 read back through this path: their 'memory\n"
            "    side' findings are this read fault.\n");
        break;
    case RPC_MEM_READ:
        res(0, "the error stays on the memory bit, but changes from read to read: the\n"
               "         stored value is right, it is misread on the DQ line (DRAM output,\n"
               "         DQ trace / joint / leak, FBI memory input of that bit)\n");
        break;
    case RPC_MEM_STORED:
        res(0, "the error stays on the memory bit and is the same in every read: not\n"
               "         the FBI's LFB read path. Stored wrong (write side, see 4b) or a\n"
               "         data-dependent misread on the DQ line; the value map tells more\n");
        break;
    case RPC_MEM_MIXED:
        res(0, "the error stays on the memory bit; partly stored wrong, partly misread:\n"
               "         the DQ line between FBI and DRAM in both directions (leak / joint)\n");
        break;
    case RPC_FLIP:
        res(0, "the wrong value changes between reads (made while reading); the read\n"
               "         swap gave no usable result (too many errors, or the FBI ignored\n"
               "         the swap bits) to tell memory side from read path\n");
        break;
    case RPC_STABLE:
        res(0, "the same cells are wrong in every read (stored wrong or a data-\n"
               "         dependent misread); the read swap gave no usable result (too many\n"
               "         errors, or the FBI ignored the swap bits)\n");
        break;
    default:
        res(0, "errors found, but the read swap gives no clear answer (see the table)\n");
        break;
    }
}

/* ===================================================================== */
void t_fbi_render(void)
{
    static const FxU32 cols[] = { 0x000000, 0xFFFFFF, 0xFF0000, 0x00FF00, 0x0000FF,
                                  0xAAAAAA, 0x555555, 0x808080, 0x7F7F7F };
    static FxU16 px[64 * 64];
    int i, j, bad = 0, nc = sizeof(cols) / sizeof(cols[0]);
    FxU32 pin, pout;
    hr("5  FBI rendering (TMU not involved)");
    R.fbirender.ran = 1;
    if (skipped()) { R.fbirender.ran = 0; return; }
    r_reset_state();
    R.fbi_wrong = 0;
    /* fast fill */
    for (i = 0; i < nc; i++) {
        FxU16 e = rgb565(cols[i]);
        int n = 0;
        r_fill(64, 64, 64, 64, cols[i], 0);
        read_block(64, 64, 64, 64, px);
        for (j = 0; j < 64 * 64; j++) if (px[j] != e) { n++; R.fbi_wrong |= (FxU16)(px[j] ^ e); }
        if (n) bad++;
        if (opt.verbose || n) out("    fastfill %06lx -> %04x : %d wrong\n", (unsigned long)cols[i], e, n);
    }
    res(!bad, "fast fill (FBI writes a rectangle by itself)\n");
    /* triangles */
    j = 0;
    for (i = 0; i < nc; i++) {
        FxU16 e = rgb565(cols[i]);
        int k, n = 0;
        r_tri_flat(200, 64, 64, cols[i], 0);
        read_block(200, 64, 16, 16, px);
        for (k = 0; k < 256; k++) if (px[k] != e) { n++; R.fbi_wrong |= (FxU16)(px[k] ^ e); }
        if (n) j++;
    }
    res(!j, "flat triangles (triangle setup + rasteriser)\n");
    bad += j;
    /* pixel counters (informational: some boards / emulators do not count) */
    {
        FxU32 o0 = IGET(sst->stats.fbiPixelsOut) & 0xFFFFFF;
        FxU32 i0 = IGET(sst->stats.fbiPixelsIn) & 0xFFFFFF;
        r_tri_flat(300, 64, 64, 0x123456, 0);
        pin = ((IGET(sst->stats.fbiPixelsIn) & 0xFFFFFF) - i0) & 0xFFFFFF;
        pout = ((IGET(sst->stats.fbiPixelsOut) & 0xFFFFFF) - o0) & 0xFFFFFF;
        infol("pixel counters, 64-pixel triangle (about 2080): in +%lu  out +%lu\n",
              (unsigned long)pin, (unsigned long)pout);
    }
    /* gouraud ramp */
    {
        int mono = 1, last = -1;
        r_fill(0, 96, 300, 12, 0x102030, 0);
        fifo_wait(30);
        ISET(sst->fbzColorPath, SST_RGBSEL_RGBA | SST_CC_PASS);
        r_clip(0, 100, 257, 105);
        ISET(sst->fbzMode, SST_DRAWBUFFER_FRONT | SST_RGBWRMASK | SST_ENRECTCLIP);
        ISET(sst->r, 0); ISET(sst->g, 0); ISET(sst->b, 0); ISET(sst->a, 0);
        ISET(sst->drdx, 1L << 12); ISET(sst->dgdx, 0); ISET(sst->dbdx, 1L << 12);
        ISET(sst->drdy, 0); ISET(sst->dgdy, 0); ISET(sst->dbdy, 0);
        ISET(sst->vA.x, 0); ISET(sst->vA.y, 100 * XY_ONE);
        ISET(sst->vB.x, 300 * XY_ONE); ISET(sst->vB.y, 100 * XY_ONE);
        ISET(sst->vC.x, 0); ISET(sst->vC.y, 400 * XY_ONE);
        ISET(sst->triangleCMD, 0);
        wait_render("gouraud");
        r_noclip();
        read_block(0, 101, 256, 1, px);
        if (opt.verbose) out("    ramp px: %04x %04x %04x %04x %04x\n", px[0], px[1], px[64], px[128], px[254]);
        for (i = 0; i < 255; i++) {
            int r5 = (px[i] >> 11) & 0x1F;
            if (r5 < last) mono = 0;
            last = r5;
        }
        j = mono && ((px[0] >> 11) & 0x1F) <= 1 && ((px[254] >> 11) & 0x1F) >= 30;
        res(j, "Gouraud ramp (colour iterators): first %04x last %04x\n", px[0], px[254]);
        if (!j) bad++;
    }
    /* dither tables (exactly what 3dfx/mojo build before reading the TMU) */
    R.dither_dup = build_sum_tables();
    R.dither_rb = g_dup_rb; R.dither_g = g_dup_g;
    res(R.dither_dup == 0, "dither table (needed to read the TMU): %d duplicates\n",
        R.dither_dup);
    if (R.dither_dup)
        out("         %d of them red != blue (grey drawn with a wrong red or blue: the\n"
            "         colour register / PCI FIFO, or a red/blue memory bit), %d green\n"
            "         collisions (a green memory bit, e.g. lane bit 5-10)\n",
            R.dither_rb, R.dither_g);
    if (R.dither_dup) {
        bad++;
        out("         Games stop here too: the TMU looks dead then, but it is not its fault\n");
    }
    R.fbirender.pass = !bad;
    if (R.fbi_wrong) {
        char b[24]; bits16(b, R.fbi_wrong);
        out("    wrong bits (RRRRR GGGGGG BBBBB): %s\n", b);
    }
}

/* ===================================================================== */
/* TMU config readback exactly like 3dfx getTmuConfigData() */
int read_tmu_config(FxU32 tmuInit1, FxU32 *cfg, FxU16 px[16], int sel)
{
    FxU16 pre = rgb565(PRE_RGB);
    int i, untouched = 1;
    r_fill(0, 0, 8, 8, PRE_RGB, 0);
    fifo_wait(30);
    ISET(SST_TREX(sst, 0)->trexInit1, tmuInit1 | SST_TEX_SEND_CONFIG |
         ((FxU32)sel << SST_TEX_SEND_CONFIG_SEL_SHIFT));
    ISET(sst->fbzColorPath, SST_RGBSEL_TREXOUT | SST_CC_PASS | SST_ENTEXTUREMAP);
    ISET(sst->fbzMode, SST_DRAWBUFFER_FRONT | SST_RGBWRMASK | SST_ENDITHER);
    ISET(sst->texBaseAddr, 0);
    ISET(sst->textureMode, SST_AI88 | SST_TC_PASS | SST_TCA_PASS);
    ISET(sst->tLOD, 0);
    if (opt.sim != SIM_TMUDEAD) r_tri_tex(0, 0, 36);
    else { g_timeouts++; R.tmu_timeouts++; }
    wait_render("TMU config triangle");
    ISET(SST_TREX(sst, 0)->trexInit1, tmuInit1);
    wait_render("restore trexInit1");
    if (read_color8(0, 0, cfg, px)) {
        for (i = 0; i < 16; i++) if (px[i] != pre) untouched = 0;
        return untouched ? -1 : 1;
    }
    for (i = 0; i < 16; i++) if (px[i] != pre) untouched = 0;
    return untouched ? -1 : 0;
}

void t_tmu_link(void)
{
    struct { const char *name; FxU32 mode; FxU16 exp; } m[2] = {
        { "TC_ZERO: TMU sends all 0", SST_TC_ZERO | SST_TCA_ZERO, 0x0000 },
        { "TC_ONE : TMU sends all 1", SST_TC_ONE | SST_TCA_ONE,   0xFFFF },
    };
    FxU16 pre = rgb565(PRE_RGB), px[64];
    int i, j, runs = 6;
    FxU32 cfg = 0, first = 0xFFFFFFFFUL;

    hr("6  TMU link: does the TMU answer, and what does it send?");
    R.tmuresp.ran = R.tmuconst.ran = R.tmucfg.ran = 1;
    if (skipped()) { R.tmuresp.ran = R.tmuconst.ran = R.tmucfg.ran = 0; return; }
    r_reset_state();
    R.tmu_timeouts = 0; R.tmu_untouched = 0; R.const_wrong = 0; R.const_other = 0;
    out("  The FBI pre-paints an area, then draws a triangle whose colour comes only\n"
        "  from the TMU (TF bus). No texture memory is involved here.\n");
    for (i = 0; i < 2; i++) {
        int nexp = 0, npre = 0, noth = 0;
        FxU32 pin;
        FxU16 diff = 0;
        r_fill(0, 0, 40, 40, PRE_RGB, 0);
        pin = IGET(sst->stats.fbiPixelsOut) & 0xFFFFFF;
        fifo_wait(30);
        ISET(sst->fbzColorPath, SST_RGBSEL_TREXOUT | SST_CC_PASS | SST_ENTEXTUREMAP);
        ISET(sst->fbzMode, SST_DRAWBUFFER_FRONT | SST_RGBWRMASK);
        ISET(SST_TREX(sst, 0)->textureMode, m[i].mode);
        ISET(sst->textureMode, m[i].mode);
        ISET(sst->texBaseAddr, 0);
        ISET(sst->tLOD, 0);
        if (opt.sim != SIM_TMUDEAD) r_tri_tex(0, 0, 32);
        else { g_timeouts++; R.tmu_timeouts++; }
        if (!wait_render("TMU constant triangle")) R.tmu_timeouts++;
        pin = ((IGET(sst->stats.fbiPixelsOut) & 0xFFFFFF) - pin) & 0xFFFFFF;
        R.tmu_stat = g_last_status;
        read_block(0, 0, 8, 8, px);
        for (j = 0; j < 64; j++) {
            FxU16 p = px[j];
            if (p != pre) p = sim_tmu_pixel(p);
            if (p == m[i].exp) nexp++;
            else if (p == pre) npre++;
            else { noth++; diff |= (FxU16)(p ^ m[i].exp); }
        }
        outa(nexp == 64 ? A_NORM : A_FAIL,
             "  %s: expect %04x  got %04x %04x %04x %04x\n"
             "      of 64 pixels: %d correct, %d untouched, %d other   (pixel counter +%lu)\n",
             m[i].name, m[i].exp, px[0], px[1], px[2], px[3], nexp, npre, noth, (unsigned long)pin);
        if (noth) {
            char b[24]; bits16(b, diff);
            out("      wrong bits (RRRRR GGGGGG BBBBB): %s\n", b);
        }
        R.const_wrong |= diff;
        R.const_other += noth;
        R.tmu_untouched += npre;
    }
    R.tmuresp.pass = (R.tmu_timeouts == 0 && R.tmu_untouched == 0);
    R.tmuconst.pass = R.tmuresp.pass && R.const_other == 0;
    if (!R.tmuresp.pass) {
        res(0, "TMU did not deliver pixels (%d timeouts, %d untouched pixels)\n",
            R.tmu_timeouts, R.tmu_untouched);
        if (R.tmu_stat & SST_TMU_BUSY) out("         TMU_BUSY stuck in the status register.\n");
    } else res(1, "TMU answers and delivers pixels\n");
    if (R.tmuresp.pass) res(R.tmuconst.pass, "TMU constant output all-0 / all-1 %s\n",
                            R.tmuconst.pass ? "correct" : "has wrong bits");

    /* ---- config readback (the step that gives mojo 0xdead) ---- */
    sub("TMU config readback, the way 3dfx's own code does it");
    R.dither_dup = ensure_sums();
    if (R.dither_dup) warnl("dither table not unique, decoding is unreliable\n");
    R.cfg_ok_runs = 0; R.cfg_stable = 1; R.cfg_runs = runs;
    for (i = 0; i < runs; i++) {
        int k, r = read_tmu_config(g_tmuInit1, &cfg, px, 0);
        if (i < 2 || opt.verbose || r <= 0) {
            out("    run %d pixels:", i);
            for (k = 0; k < 16; k++) out(k == 8 ? "\n                 %04x" : " %04x", px[k]);
            out("\n");
        }
        if (r == 1) {
            R.cfg_ok_runs++;
            if (first == 0xFFFFFFFFUL) first = cfg; else if (cfg != first) R.cfg_stable = 0;
            out("    run %d: config = 0x%06lx  (TMU revision %lu, 2nd TMU bit %lu)\n", i,
                (unsigned long)cfg, (unsigned long)(cfg & 7), (unsigned long)((cfg >> 6) & 1));
        } else if (r == -1)
            out("    run %d: area untouched -> the TMU wrote nothing\n", i);
        else
            out("    run %d: pixels do not decode: the answer of the TMU is garbled\n", i);
    }
    R.cfg_val = first;
    R.tmucfg.pass = (R.cfg_ok_runs == runs && R.cfg_stable);
    if (R.tmucfg.pass) res(1, "config reads back consistently: 0x%06lx\n", (unsigned long)first);
    else if (R.cfg_ok_runs) res(0, "config UNSTABLE: %d/%d decoded%s\n", R.cfg_ok_runs, runs,
                                R.cfg_stable ? "" : ", values differ");
    else res(0, "config never decoded\n");
    if (opt.verbose) {
        int s;
        for (s = 1; s < 8; s++) {
            int r = read_tmu_config(g_tmuInit1, &cfg, px, s);
            out("    SEND_CONFIG_SEL=%d: %s 0x%06lx\n", s, r == 1 ? "value" : "no decode",
                (unsigned long)(r == 1 ? cfg : 0));
        }
    }
}

/* ===================================================================== */
typedef struct { int kind; FxU16 a, b; int inv; } TexGen;

static FxU16 gen_calib(FxU32 addr, int s, int t, void *ctx)
{
    (void)addr; (void)ctx;
    return (FxU16)(((t & 0xFF) << 8) | (s & 0xFF));
}

/* 2.10: walking 1 / walking 0 per texture DRAM BANK (tex_bank()). Rows come
   in pairs (t even + t odd = the two bank rows), so every bank sees every
   pattern; the four banks of a 2x2 footprint carry different bits. */
#define TEX_PAT_ROWS 152                       /* 4 x 38 patterns */
static FxU16 gen_pat(FxU32 addr, int s, int t, void *ctx)
{
    FxU16 *pats = (FxU16 *)ctx;
    int np = 38, row = (t >> 1) % (2 * np), i = row % np, l = tex_bank(s, t);
    FxU16 v = rotl16(pats[i], 4 * l);
    if (row >= np && (l & 1)) v = (FxU16)~v;
    (void)addr;
    return v;
}

static int g_tinv = 0;
static FxU16 texhash(FxU32 addr)
{
    FxU16 h = hash16((addr >> 1) ^ 0x1D000000UL);
    return g_tinv ? (FxU16)~h : h;
}

static FxU16 gen_hash(FxU32 addr, int s, int t, void *ctx)
{
    (void)s; (void)t; (void)ctx;
    return texhash(addr);
}

static FxU16 g_const;
static FxU16 gen_const(FxU32 addr, int s, int t, void *ctx)
{
    (void)addr; (void)s; (void)t; (void)ctx;
    return g_const;
}

/* ===================================================================== */
/* 2.10: texture data lines per DRAM BANK, and shorted DRAM data pins.
   Up to 2.9c MOJO2 treated texel s mod 4 as the chip ("lane") and printed
   a bridge only between bits of the 32-bit CPU word - whose two texels are
   in two DIFFERENT chips. On a card with I/O12 and I/O13 of one texture
   DRAM shorted (a lifted pad under the chip) that read as "lanes 0+2, FT
   bus", and only a hand analysis found the chip. Now every wrong bit is
   compared with the other bits of its own texel (same chip: neighbouring
   pins, a solder bridge) and with the bits of the three other texels of its
   2x2 footprint (other chips: traces that touch), and a found pair is
   checked once more: what does the pair read when the two are written
   differently? */
static void bank_table(const char *what, FxU16 *s0, FxU16 *s1)
{
    int l;
    out("   bank                %-26s %-26s\n", "bits stuck/reading 0", "bits stuck/reading 1");
    out("                       RRRRR GGGGGG BBBBB           RRRRR GGGGGG BBBBB\n");
    for (l = 0; l < 4; l++) {
        char a[24], b[24];
        bits16(a, s0[l]); bits16(b, s1[l]);
        outa((s0[l] | s1[l]) ? A_FAIL : A_NORM, "   %d (s %s, t %s)  %s  (%04x)   %s  (%04x)\n",
             l, (l & 1) ? "odd " : "even", (l & 2) ? "odd " : "even", a, s0[l], b, s1[l]);
    }
    out("    (bit 15 left, '.' = good, '1' = wrong.  %s)\n", what);
}

static void bank_classify(FxU16 *m)
{
    FxU16 byset[16];
    char bl[64];
    int b, l, set;
    memset(byset, 0, sizeof(byset));
    for (b = 15; b >= 0; b--) {
        set = 0;
        for (l = 0; l < 4; l++) if (m[l] & (1u << b)) set |= 1 << l;
        if (set) byset[set] |= (FxU16)(1u << b);
    }
    for (set = 1; set < 16; set++) {
        FxU16 mm = byset[set];
        if (!mm) continue;
        bitlist(bl, mm);
        if (set == 1 || set == 2 || set == 4 || set == 8) {
            l = set == 1 ? 0 : set == 2 ? 1 : set == 4 ? 2 : 3;
            out("    %s only, bit(s) %s\n"
                "      -> that texture DRAM's I/O pin(s), its trace to the TMU, a via or a\n"
                "         series resistor (one chip: the other banks hold these bits fine)\n",
                tex_bank_name(l), bl);
        } else if (set == 0x5)
            out("    banks 0+2 (every texel with s even), bit(s) %s\n"
                "      -> the LOW half of the 32-bit CPU write: PCI AD %s or the FBI's\n"
                "         texture write path. Not the FT bus (16 bit, carries both halves)\n", bl, bl);
        else if (set == 0xA)
            out("    banks 1+3 (every texel with s odd), bit(s) %s\n"
                "      -> the HIGH half of the 32-bit CPU write: PCI AD (bit+16) or the FBI's\n"
                "         texture write path. Not the FT bus (16 bit, carries both halves)\n", bl);
        else if (set == 0xF)
            out("    every bank, bit(s) %s\n"
                "      -> common path, not one DRAM: FT bus line, TF bus or the TMU itself\n", bl);
        else
            out("    banks %s%s%s%s, bit(s) %s\n"
                "      -> more than one chip: a short between their traces, or the TMU\n",
                (set & 1) ? "0" : "", (set & 2) ? "1" : "", (set & 4) ? "2" : "", (set & 8) ? "3" : "", bl);
    }
}

/* per failing (bank, bit): partner = bank*16 + bit inside the 2x2 footprint */
static unsigned long tsh_e[4][16], tsh_f[4][16][64];
/* written 1s of each footprint bit over ALL wrong texels of a bank: a
   partner that never changes (an untested bit) would "explain" anything */
static unsigned long tsh_o[4][64], tsh_t[4];

static unsigned long tsh_calls;
static void tsh_clear(void)
{
    memset(tsh_e, 0, sizeof(tsh_e)); memset(tsh_f, 0, sizeof(tsh_f));
    memset(tsh_o, 0, sizeof(tsh_o)); memset(tsh_t, 0, sizeof(tsh_t));
    tsh_calls = 0;
}

/* one wrong texel k of a 256x256 block at base: e = written, g = read */
static void tsh_add(FxU32 base, int k, FxU16 e, FxU16 g, FxU16 *bl)
{
    int s = k & 255, t = k >> 8, bk = tex_bank(s, t), q, b, p;
    FxU16 we[4], x = (FxU16)(e ^ g);
    if (++tsh_calls > 300000UL) return;        /* plenty, and keeps a dead TMU fast */
    for (q = 0; q < 4; q++) {
        int s2 = (s & ~1) | (q & 1), t2 = (t & ~1) | (q >> 1);
        we[q] = texhash(base + ((FxU32)t2 << 9) + ((FxU32)s2 << 1));
    }
    (void)bl;
    tsh_t[bk]++;
    for (q = 0; q < 4; q++)
        for (p = 0; p < 16; p++) tsh_o[bk][q * 16 + p] += (we[q] >> p) & 1;
    for (b = 0; b < 16; b++) {
        int gb, eb;
        if (!((x >> b) & 1)) continue;
        gb = (g >> b) & 1; eb = (e >> b) & 1;
        tsh_e[bk][b]++;
        for (q = 0; q < 4; q++)
            for (p = 0; p < 16; p++) {
                int wp = (we[q] >> p) & 1;
                if (q == bk && p == b) continue;
                if (wp == gb && wp != eb) tsh_f[bk][b][q * 16 + p]++;
            }
    }
}

/* check a found pair on a fresh block: how do the two read when written
   differently? */
static void tsh_check(int i)
{
    static FxU16 cb[256 * 256];
    int bk = R.tsh_bank[i], b = R.tsh_bit[i], q = R.tsh_pbank[i], p = R.tsh_pbit[i], k;
    unsigned long n = 0, f = 0, o1 = 0, o0 = 0, ab = 0, ba = 0;
    g_tinv = 0;
    if (!tex_write_block(0, 0, 0, 256, 256, gen_hash, NULL)) { recover(); return; }
    tex_render_block(0, SST_RGB565 | SST_TC_REPLACE | SST_TCA_REPLACE, 0, 0, 256, 256);
    read_block(0, 0, 256, 256, cb);
    for (k = 0; k < 256 * 256; k++) {
        int s = k & 255, t = k >> 8, s2, t2, k2, wa, wp, ga, gp;
        if (tex_bank(s, t) != bk) continue;
        s2 = (s & ~1) | (q & 1); t2 = (t & ~1) | (q >> 1); k2 = t2 * 256 + s2;
        wa = (texhash(((FxU32)t << 9) + ((FxU32)s << 1)) >> b) & 1;
        wp = (texhash(((FxU32)t2 << 9) + ((FxU32)s2 << 1)) >> p) & 1;
        if (wa == wp) continue;
        n++;
        ga = (sim_tmu_pixel(cb[k]) >> b) & 1;
        gp = (sim_tmu_pixel(cb[k2]) >> p) & 1;
        if (ga == wa && gp == wp) continue;
        f++;
        if (ga && gp) o1++;
        if (!ga && !gp) o0++;
        if (ga == wp && gp == wp) ab++;   /* the victim took the partner's value */
        if (ga == wa && gp == wa) ba++;   /* the partner took the victim's value */
    }
    R.tsh_diff[i] = n; R.tsh_fail[i] = f;
    R.tsh_or[i] = o1; R.tsh_and[i] = o0; R.tsh_ab[i] = ab; R.tsh_ba[i] = ba;
    if (f && o1 * 100 >= f * 95) R.tsh_kind[i] = TSH_OR;
    else if (f && o0 * 100 >= f * 95) R.tsh_kind[i] = TSH_AND;
    else if (f && (ab * 100 >= f * 95 || ba * 100 >= f * 95)) R.tsh_kind[i] = TSH_FOLLOW;
    else R.tsh_kind[i] = TSH_MIXED;
}

/* after the cell test: find, check and print shorted data lines.
   Returns 1 when at least one was found. */
static int tsh_report(void)
{
    int bk, b, i;
    R.tsh_n = 0;
    for (bk = 0; bk < 4; bk++)
        for (b = 0; b < 16; b++) {
            unsigned long e = tsh_e[bk][b], bc = 0;
            int j, best = -1, dup = 0;
            if (e < 16) continue;
            for (j = 0; j < 64; j++)
                if (tsh_f[bk][b][j] > bc && tsh_o[bk][j] * 20 >= tsh_t[bk] && tsh_o[bk][j] * 20 <= tsh_t[bk] * 19) {
                    bc = tsh_f[bk][b][j]; best = j;
                }
            if (best < 0 || bc * 100 < e * 98) continue;
            /* the same pair seen from the other side: report it once */
            for (i = 0; i < R.tsh_n; i++)
                if (R.tsh_pbank[i] == bk && R.tsh_pbit[i] == b && R.tsh_bank[i] == best >> 4 && R.tsh_bit[i] == (best & 15))
                    dup = 1;
            if (dup || R.tsh_n >= 4) continue;
            i = R.tsh_n++;
            R.tsh_bank[i] = bk; R.tsh_bit[i] = b; R.tsh_pbank[i] = best >> 4; R.tsh_pbit[i] = best & 15;
            R.tsh_err[i] = e; R.tsh_fol[i] = bc;
        }
    if (!R.tsh_n) return 0;
    /* the same two bits in BOTH banks of one half of the CPU word (every texel
       with s even, or every one with s odd): one PCI line or the FBI's input.
       Two DRAMs do not get the same short. */
    for (i = 0; i < R.tsh_n; i++)
        for (b = 0; b < R.tsh_n; b++)
            if (R.tsh_bank[b] == (R.tsh_bank[i] ^ 2) && R.tsh_bit[b] == R.tsh_bit[i] &&
                R.tsh_pbank[b] == (R.tsh_pbank[i] ^ 2) && R.tsh_pbit[b] == R.tsh_pbit[i]) {
                out("    (the same pair of bits in two banks: not a short at the texture DRAMs,\n"
                    "     but the CPU data on its way in)\n");
                R.tsh_n = 0;
                return 0;
            }
    sub("shorted texture data lines (per DRAM bank, partner within the 2x2 footprint)");
    for (i = 0; i < R.tsh_n; i++) {
        out("    %s: I/O%d takes the value of\n"
            "      %s I/O%d in %lu of %lu errors\n",
            tex_bank_name(R.tsh_bank[i]), tex_io(R.tsh_bank[i], R.tsh_bit[i]),
            R.tsh_pbank[i] == R.tsh_bank[i] ? "its own" : tex_bank_name(R.tsh_pbank[i]),
            tex_io(R.tsh_pbank[i], R.tsh_pbit[i]), R.tsh_fol[i], R.tsh_err[i]);
        tsh_check(i);
        out("      check (block 0 rewritten): they differ in %lu texels, %lu read wrong:\n"
            "      both read 1: %lu   both read 0: %lu\n      I/O%d took the other's value: %lu,\n"
            "      I/O%d took the other's value: %lu\n",
            R.tsh_diff[i], R.tsh_fail[i], R.tsh_or[i], R.tsh_and[i],
            R.tsh_bit[i], R.tsh_ab[i], R.tsh_pbit[i], R.tsh_ba[i]);
    }
    for (i = 0; i < R.tsh_n; i++) {
        int same = R.tsh_pbank[i] == R.tsh_bank[i];
        int pa = tex_dq_pin(R.tsh_bank[i], R.tsh_bit[i]), pb = tex_dq_pin(R.tsh_pbank[i], R.tsh_pbit[i]);
        int ia = tex_io(R.tsh_bank[i], R.tsh_bit[i]), ib = tex_io(R.tsh_pbank[i], R.tsh_pbit[i]);
        double rate = R.tsh_diff[i] ? 100.0 * R.tsh_fail[i] / R.tsh_diff[i] : 0.0;
        const char *kind = R.tsh_kind[i] == TSH_OR ? "1 wins (wired-OR)" :
                           R.tsh_kind[i] == TSH_AND ? "0 wins (wired-AND)" :
                           R.tsh_kind[i] == TSH_FOLLOW ? "one copies the other" : "mixed results";
        if (same) {
            if (txchip_sure(R.tsh_bank[i]))
                res(0, "SHORT: %s, I/O%d and I/O%d shorted (texture DRAM, bank %d)\n",
                    txchip(R.tsh_bank[i]), ia, ib, R.tsh_bank[i]);
            else
                res(0, "SHORT in the texture DRAM of %s: I/O%d and I/O%d\n",
                    tex_bank_name(R.tsh_bank[i]), ia, ib);
            out("         %s, wrong in %.0f%% of the texels where the two differ%s\n", kind, rate,
                rate >= 99.0 ? "\n         (a hard short)" : rate >= 20.0 ? "" : "\n         (a leak, not a hard short)");
            out("    -> DRAM pins %d and %d of that chip%s\n", pa, pb,
                (pa - pb == 1 || pb - pa == 1) ? " - NEIGHBOURS: solder bridge, a lifted\n"
                "       pad or debris UNDER the chip, flux residue" : ": two traces that touch, a via");
            out("       TMU end of the two lines: pins %s\n",
                tex_tmu_pins(R.tsh_bank[i], R.tsh_bit[i], R.tsh_pbit[i]));
            if (txchip_sure(R.tsh_bank[i]) == 2)
                out("       Card OUT: ohms between pins %d and %d of %s. Low = confirmed (the\n"
                    "       same two pins on the other texture DRAMs: open or kOhm-MOhm).\n", pa, pb,
                    txchip(R.tsh_bank[i]));
            else
                out("       Card OUT: ohms between pins %d and %d on each texture DRAM. The one\n"
                    "       that reads low (others: open / kOhm-MOhm) is it.%s%s\n", pa, pb,
                    txchip_sure(R.tsh_bank[i]) ? "\n       Start with " : "",
                    txchip_sure(R.tsh_bank[i]) ? txchip(R.tsh_bank[i]) : "");
        } else {
            res(0, "SHORT between two texture DRAMs: %s I/O%d\n"
                   "         and %s I/O%d,\n"
                   "         %s, wrong in %.0f%% of the texels where they differ\n",
                tex_bank_name(R.tsh_bank[i]), ia, tex_bank_name(R.tsh_pbank[i]), ib, kind, rate);
            out("    -> pin %d of one chip and pin %d of the other: their traces or vias\n"
                "       touch (damage, debris, a scratch). Card OUT: ohms between the two\n"
                "       pins on every pair of texture DRAMs; the pair that reads low is it.\n", pa, pb);
        }
    }
    return 1;
}

static int tex_calibrate(void)
{
    static FxU16 px[64 * 8];
    int votes[5] = { 0, 0, 0, 0, 0 }, i, x, y, best = 2;
    if (!tex_write_block(0, 0, 0, 64, 8, gen_calib, NULL)) return 0;
    tex_render_block(0, SST_RGB565 | SST_TC_REPLACE | SST_TCA_REPLACE, 0, 0, 64, 8);
    read_block(0, 0, 64, 8, px);
    for (y = 1; y < 8; y += 2)
        for (x = 3; x < 64; x += 7) {
            FxU16 p = sim_tmu_pixel(px[y * 64 + x]);
            int ds = (p & 0xFF) - x, dt = (p >> 8) - y;
            if (ds == dt && ds >= -2 && ds <= 2) votes[ds + 2]++;
        }
    for (i = 0; i < 5; i++) if (votes[i] > votes[best]) best = i;
    if (votes[best] >= 12) {
        if (best != 2) {
            g_s_off -= (best - 2) * (int)ST_ONE;
            out("    texel alignment corrected by %d texel\n", -(best - 2));
        }
        return 1;
    }
    return 0;
}

/* Texture drawn at screen x = 0 and again at x = 1: every texel then goes
   through another frame buffer DRAM. If the wrong bits stay with the TEXELS when
   the picture moves, they were stored wrong (texture write path: CPU data,
   FT bus, texture DRAM). If they stay with the frame buffer DRAM, the texture is
   fine and the frame buffer it is drawn into (or read back from) is not. */
static int chipmask4(FxU16 *m)
{
    int l, s = 0;
    for (l = 0; l < 4; l++) if (m[l]) s |= 1 << l;
    return s;
}

static void tex_shift_test(void)
{
    static FxU16 px[256 * 16];
    FxU16 tm[2][4], sm[2][4];
    int sh, s, t;
    memset(tm, 0, sizeof(tm)); memset(sm, 0, sizeof(sm));
    R.ts_ran = 1; R.ts_side = TS_UNKNOWN; R.ts_e[0] = R.ts_e[1] = 0; R.ts_n = 0;
    sub("texture drawn at x=0 and x=1: texel side or frame buffer side?");
    g_tinv = 0;
    if (!tex_write_block(0x20000, 0, 0, 256, 16, gen_hash, NULL)) { warnl("texture writes stall\n"); recover(); return; }
    for (sh = 0; sh < 2; sh++) {
        tex_render_block(0x20000, SST_RGB565 | SST_TC_REPLACE | SST_TCA_REPLACE, sh, 0, 256, 16);
        read_block(sh, 0, 256, 16, px);
        for (t = 0; t < 16; t++)
            for (s = 0; s < 256; s++) {
                FxU32 a = 0x20000UL + ((FxU32)t << 9) + ((FxU32)s << 1);
                FxU16 xr = (FxU16)(sim_tmu_pixel(px[t * 256 + s]) ^ texhash(a));
                R.ts_n += sh == 0;
                if (!xr) continue;
                R.ts_e[sh]++;
                tm[sh][tex_bank(s, t)] |= xr;
                sm[sh][px_chip(0, s + sh, t)] |= xr;
            }
    }
    {
        int t0 = chipmask4(tm[0]), t1 = chipmask4(tm[1]), s0 = chipmask4(sm[0]), s1 = chipmask4(sm[1]);
        int l;
        for (l = 0; l < 4; l++) { R.ts_tex[l] = (FxU16)(tm[0][l] | tm[1][l]); R.ts_scr[l] = (FxU16)(sm[0][l] | sm[1][l]); }
        out("    errors at x=0: %lu, at x=1: %lu (of %lu texels each)\n", R.ts_e[0], R.ts_e[1], R.ts_n);
        if (!R.ts_e[0] && !R.ts_e[1]) { R.ts_side = TS_CLEAN; out("    clean in both positions\n"); return; }
        out("    with errors:  texture banks %X -> %X   frame buffer chips %X -> %X\n",
            t0, t1, s0, s1);
        if (t0 == t1 && s0 != s1) {
            R.ts_side = TS_TEXEL;
            out("    -> the errors move WITH the texture: the texels are stored wrong\n"
                "       (texture write path: CPU data, FT bus, texture DRAM, TMU)\n");
        } else if (s0 == s1 && t0 != t1) {
            R.ts_side = TS_SCREEN;
            out("    -> the errors stay in the same FRAME BUFFER chip: the texture is fine, the\n"
                "       frame buffer it is drawn into / read back from is not\n");
        } else {
            R.ts_side = TS_MIXED;
            out("    -> no clear side (errors in every chip, or both move): see section 4\n");
        }
    }
}

/* 2.7: SST_* variables (AUTOEXEC.BAT, Glide setups) change what 3dfx init
   and every Glide game does - SST_TMUMEM_SIZE=2 made a 4 MB TMU look like
   2 MB on an 8 MB card. List them all in section 2.
   2.11: not the three MOJO2 sets itself before 3dfx init (hw.c). */
static void sst_env_report(void)
{
    static const char *own[3] = { "SST_NODEVICEINFO=1", "SST_INITDEBUG=1",
                                  "SST_INITDEBUG_FILE=M2INIT.LOG" };
    char **e;
    int n = 0, i;
    for (e = environ; e && *e; e++) {
        if (strnicmp(*e, "SST_", 4)) continue;
        for (i = 0; i < 3 && stricmp(*e, own[i]); i++) ;
        if (i < 3) continue;
        if (!n++) warnl("3dfx environment variables are set (DOS SET, AUTOEXEC.BAT) - 3dfx init\n"
                        "         and every Glide game obey them:\n");
        out("           %s%s\n", *e,
            !strnicmp(*e, "SST_FBIMEM_SIZE=", 16) || !strnicmp(*e, "SST_TMUMEM_SIZE=", 16)
                ? "   <- forces the memory size, no detection" : "");
    }
}

/* 2.7: 3dfx sizing said 2 MB - does anything answer above 2 MB when the
   TMU is set up for 4 MB? Upper block written FIRST, then the lower one:
   if the upper half is not really there, its texels come back as the lower
   block's values (aliasing) or as garbage. Same idea as 3dfx's sense(). */
static int tex_probe_upper(unsigned long *nok, unsigned long *nal, unsigned long *nn)
{
    static FxU16 px[256 * 4];
    int k;
    *nok = *nal = 0; *nn = 256UL * 4;
    tex_cfg_mem(4);
    g_tinv = 0;
    if (!tex_write_block(0x200000, 0, 0, 256, 4, gen_hash, NULL) ||
        !tex_write_block(0x000000, 0, 0, 256, 4, gen_hash, NULL)) {
        recover(); tex_cfg_mem(2); return TXU_STALL;
    }
    tex_render_block(0x200000, SST_RGB565 | SST_TC_REPLACE | SST_TCA_REPLACE, 0, 0, 256, 4);
    read_block(0, 0, 256, 4, px);
    for (k = 0; k < 256 * 4; k++) {
        FxU32 a = 0x200000UL + ((FxU32)(k >> 8) << 9) + ((FxU32)(k & 255) << 1);
        FxU16 g = sim_tmu_pixel(px[k]);
        if (g == texhash(a)) (*nok)++;
        else if (g == texhash(a - 0x200000UL)) (*nal)++;
    }
    tex_cfg_mem(2);
    if (*nok == *nn) return TXU_WORKS;
    if (*nal * 10 >= *nn * 9) return TXU_ALIAS;
    if (*nok * 10 >= *nn * 9) return TXU_MOSTLY;
    return TXU_NONE;
}

void t_tex(void)
{
    FxU16 pats[40], fbbad[4];
    int tg_none, far64;
    static FxU16 px[256 * TEX_PAT_ROWS];
    int mb = 2, i, l, nb, blk, pass, nshow = 0, stalled = 0;
    FxU32 tsz = 0;
    unsigned long errs = 0;

    hr("7  Texture memory (TMU DRAM, 4 chips x 16 bit)");
    R.texsize.ran = R.texdata.ran = R.texaddr.ran = 1;
    R.texsize.pass = 0;                 /* only set again when the sizing works */
    if (skipped()) { R.texsize.ran = R.texdata.ran = R.texaddr.ran = 0; return; }
    if (R.tmuresp.ran && !R.tmuresp.pass)
        warnl("the TMU did not answer in the link test - expect failures below\n");
    r_reset_state();
    g_fifo_stuck = 0;
    memset(R.tx_s0, 0, sizeof(R.tx_s0)); memset(R.tx_s1, 0, sizeof(R.tx_s1));
    memset(R.tx_alias, 0, sizeof(R.tx_alias)); memset(R.tx_xor, 0, sizeof(R.tx_xor));
    memset(R.tb_s0, 0, sizeof(R.tb_s0)); memset(R.tb_s1, 0, sizeof(R.tb_s1));
    memset(R.tb_xor, 0, sizeof(R.tb_xor)); R.tsh_n = 0;
    R.ts_ran = 0;                       /* x=0 / x=1 check: not reached when the writes stall */

    /* ---- 3dfx sizing ---- */
    if (sst1InitGetTmuMemory(sstbase, sst1CurrentBoard, 0, &tsz) && tsz) {
        R.tex_mb = mb = (int)tsz;
        R.texsize.pass = 1;
        res(1, "3dfx texture memory sizing: %d MB%s\n", mb,
            getenv("SST_TMUMEM_SIZE") ? "  (forced by SST_TMUMEM_SIZE, not detected)" : "");
    } else {
        R.tex_mb = 0;
        res(0, "3dfx texture memory sizing failed; testing 2 MB anyway\n");
    }
    if (mb > 4 || mb < 1) mb = 2;
    recover();
    r_reset_state();
    tex_cfg_mem(mb);

    if (!tex_calibrate())
        warnl("texel alignment not verified (texture path faulty?), using default\n");
    else
        out("    texel alignment verified (pixel x shows texel s=x)\n");

    /* 2.7: 3dfx found 2 MB (or nothing) - probe above 2 MB anyway */
    R.tx_up = TXU_NOTRIED;
    if (mb <= 2 && R.fbaddr.ran && !R.fbaddr.pass)
        out("    upper 2 MB probe skipped: the frame buffer every texel is read back\n"
            "    through fails (section 4)\n");
    else if (mb <= 2) {
        unsigned long nok, nal, nn;
        R.tx_up = tex_probe_upper(&nok, &nal, &nn);
        r_reset_state();
        tex_cfg_mem(mb);
        switch (R.tx_up) {
        case TXU_WORKS:
            warnl("set up for 4 MB, the upper 2 MB answer (%lu/%lu texels right) although\n"
                  "         3dfx sizing said %d MB: testing all 4 MB. Games use 3dfx's result\n"
                  "         unless SET SST_TMUMEM_SIZE=4.\n",
                  nok, nn, R.tex_mb ? R.tex_mb : 2);
            mb = 4;
            tex_cfg_mem(4);
            break;
        case TXU_ALIAS:
            infol("above 2 MB the texels come back as the lower 2 MB (%lu/%lu): no\n"
                  "         upper bank is selected. Normal for a 2 MB card; on a 4 MB card or an\n"
                  "         add-on, its bank select (RAS / CAS / address) does not reach it.\n",
                  nal, nn);
            break;
        case TXU_MOSTLY:
            warnl("the upper 2 MB answer, but %lu of %lu probe texels are wrong: an upper\n"
                  "         bank is there and has errors. Testing all 4 MB.\n", nn - nok, nn);
            mb = 4;
            tex_cfg_mem(4);
            break;
        case TXU_NONE:
            infol("above 2 MB: %lu/%lu texels right, %lu read as the lower 2 MB, the rest\n"
                  "         garbage. Normal for a 2 MB card (nothing there); on a 4 MB card or\n"
                  "         an add-on, the upper bank does not answer properly.\n",
                  nok, nn, nal);
            break;
        default:
            warnl("texture writes stall when set up for 4 MB\n");
            break;
        }
    }

    /* ---- data lines ---- */
    sub("data lines: walking 1 / walking 0 per texture DRAM bank");
    out("    The TMU reads a 2x2 texel footprint in one go: bank = texel s odd + 2 x\n"
        "    t odd, one DRAM chip each (which physical chip: scope menu S -> 5).\n");
    npat16(pats);
    if (!tex_write_block(0, 0, 0, 256, TEX_PAT_ROWS, gen_pat, pats)) {
        res(0, "texture writes stall: PCI FIFO does not drain (FT bus / TMU not accepting data)\n");
        R.texdata.pass = 0; R.texaddr.pass = 0;
        recover();
        return;
    }
    tex_render_block(0, SST_RGB565 | SST_TC_REPLACE | SST_TCA_REPLACE, 0, 0, 256, TEX_PAT_ROWS);
    read_block(0, 0, 256, TEX_PAT_ROWS, px);
    for (i = 0; i < 256 * TEX_PAT_ROWS; i++) {
        int s = i & 255, t = i >> 8, bk = tex_bank(s, t);
        FxU16 e = gen_pat(0, s, t, pats), g = sim_tmu_pixel(px[i]);
        l = px_chip(0, s, t);                       /* read back through this chip */
        R.tx_s0[l] |= (FxU16)(e & ~g);
        R.tx_s1[l] |= (FxU16)(~e & g);
        R.tb_s0[bk] |= (FxU16)(e & ~g);
        R.tb_s1[bk] |= (FxU16)(~e & g);
    }
    bank_table("texture RAM at 0..76 KB", R.tb_s0, R.tb_s1);
    {
        FxU16 m[4]; int bad = 0;
        for (l = 0; l < 4; l++) { m[l] = (FxU16)(R.tb_s0[l] | R.tb_s1[l]); bad |= m[l]; }
        R.texdata.pass = !bad;
        if (bad) { res(0, "texture data bits wrong:\n"); bank_classify(m); }
        else res(1, "all 64 texture data lines OK (write via FT, read back via TF)\n");
    }

    tex_shift_test();

    /* ---- address lines + cells ---- */
    nb = mb * 8;
    /* 2.6: every texel is read back through the frame buffer. When the frame
       buffer has bad bits, each block is drawn a second time at x=1, so every
       texel also passes through another frame buffer chip; a texel bit counts
       as wrong only where the frame buffer bit it passed through is good. */
    R.texgood.ran = 0; R.txg_err = 0;
    memset(R.txg_xor, 0, sizeof(R.txg_xor)); memset(R.txg_unver, 0, sizeof(R.txg_unver));
    for (l = 0; l < 4; l++) {
        fbbad[l] = R.fbdata.ran ? (FxU16)(R.fb_s0[l] | R.fb_s1[l] | R.fb_xor[l]) : 0;
        if (fbbad[l]) R.texgood.ran = 1;
    }
    tg_none = far64 = 0;
    if (R.texgood.ran) {
        int all = 1;
        for (l = 0; l < 4; l++) {
            /* the pixel to the right: the other chip of the tile, or (last column
               of a tile) the first chip of the next tile */
            R.txg_unver[l] = (FxU16)(fbbad[l] & (fbbad[l ^ 1] | ((l & 1) ? fbbad[l ^ 3] : 0)));
            if (R.txg_unver[l]) far64 = 1;
        }
        for (l = 0; l < 4; l++) {
            /* 2.18: bits that are bad in both chips of a tile: draw a third time
               64 pixels to the right, in the tiles of the other two chips */
            if (far64) R.txg_unver[l] &= fbbad[l ^ 2];
            if (R.txg_unver[l] != 0xFFFF) all = 0;
        }
        if (all) { R.texgood.ran = 0; tg_none = 1; }   /* nothing left to read through */
    }
    sub("address lines + every cell: unique value per texel over the full memory");
    bridge_clear();
    tsh_clear();
    R.tx_ka = R.tx_jb = -1;
    for (pass = 0; pass < (opt.longmode ? 4 : 2); pass++) {
        g_tinv = pass & 1;
        for (blk = 0; blk < nb; blk++)
            if (!tex_write_block((FxU32)blk << 17, 0, 0, 256, 256, gen_hash, NULL)) {
                res(0, "texture writes stall at block %d\n", blk);
                recover();
                blk = nb; pass = 9; stalled = 1;
            }
        if (pass == 9) break;
        for (blk = 0; blk < nb; blk++) {
            static FxU16 bl[256 * 256];
            FxU32 base = (FxU32)blk << 17;
            int k, b;
            if (R.texgood.ran) {    /* x=1 first: the x=0 copy below overdraws it */
                static FxU16 b1[256 * 256], b64[256 * 256];
                if (far64) {
                    tex_render_block(base, SST_RGB565 | SST_TC_REPLACE | SST_TCA_REPLACE, 64, 0, 256, 256);
                    read_block(64, 0, 256, 256, b64);
                }
                tex_render_block(base, SST_RGB565 | SST_TC_REPLACE | SST_TCA_REPLACE, 1, 0, 256, 256);
                read_block(1, 0, 256, 256, b1);
                tex_render_block(base, SST_RGB565 | SST_TC_REPLACE | SST_TCA_REPLACE, 0, 0, 256, 256);
                read_block(0, 0, 256, 256, bl);
                for (k = 0; k < 256 * 256; k++) {
                    FxU32 a = base + ((FxU32)(k >> 8) << 9) + ((FxU32)(k & 255) << 1);
                    FxU16 e = texhash(a);
                    int s = k & 255, t = k >> 8;
                    FxU16 d0 = (FxU16)((sim_tmu_pixel(bl[k]) ^ e) & ~fbbad[px_chip(0, s, t)]);
                    FxU16 d1 = (FxU16)((sim_tmu_pixel(b1[k]) ^ e) & ~fbbad[px_chip(0, s + 1, t)]);
                    if (far64) d1 |= (FxU16)((sim_tmu_pixel(b64[k]) ^ e) & ~fbbad[px_chip(0, s + 64, t)]);
                    if (!(d0 | d1)) continue;
                    R.txg_err++;
                    R.txg_xor[tex_bank(k & 255, k >> 8)] |= (FxU16)(d0 | d1);
                }
            } else {
                tex_render_block(base, SST_RGB565 | SST_TC_REPLACE | SST_TCA_REPLACE, 0, 0, 256, 256);
                read_block(0, 0, 256, 256, bl);
            }
            for (k = 0; k < 256 * 256; k += 2) {
                FxU32 a = base + ((FxU32)(k >> 8) << 9) + ((FxU32)(k & 255) << 1);
                FxU32 w = ((FxU32)texhash(a + 2) << 16) | texhash(a);
                FxU32 g2 = ((FxU32)sim_tmu_pixel(bl[k + 1]) << 16) | sim_tmu_pixel(bl[k]);
                if (w != g2) bridge_add(w, g2);
            }
            for (k = 0; k < 256 * 256; k++) {
                FxU32 a = base + ((FxU32)(k >> 8) << 9) + ((FxU32)(k & 255) << 1);
                FxU16 e = texhash(a), g = sim_tmu_pixel(bl[k]);
                if (g == e) continue;
                errs++;
                R.tx_xor[px_chip(0, k & 255, k >> 8)] |= (FxU16)(g ^ e);
                R.tb_xor[tex_bank(k & 255, k >> 8)] |= (FxU16)(g ^ e);
                tsh_add(base, k, e, g, bl);
                if (errs < 100000) for (b = 1; b < 22; b++) {
                    FxU32 a2 = a ^ (1UL << b);
                    if (a2 < ((FxU32)mb << 20) && g == texhash(a2)) R.tx_alias[b]++;
                }
                if (nshow < 8) {
                    out("    addr %06lx (block %2d s=%3d t=%3d) expect %04x got %04x\n",
                        (unsigned long)a, blk, k & 255, k >> 8, e, g);
                    nshow++;
                }
            }
            if (key_abort()) { warnl("aborted by ESC\n"); blk = nb; pass = 9; }
        }
        if (pass < 9)
            out("    pass %d (%s) done, errors so far %lu\n", pass + 1, g_tinv ? "inverted" : "normal", errs);
    }
    g_tinv = 0;
    R.tx_err = errs;
    R.texaddr.pass = (errs == 0 && !g_fifo_stuck && pass < 9);
    if (pass >= 9) R.texgood.ran = R.texgood.pass = 0;      /* half a comparison */
    if (R.texaddr.pass) res(1, "every texel holds a unique value over %d MB\n", mb);
    else if (pass >= 9 && !errs && !stalled) not_run(&R.texaddr);
    else if (stalled && !errs) out("    the write test could not be finished: nothing was read back\n");
    else {
        int b, any = 0;
        res(0, "%lu texel errors\n", errs);
        out("    wrong bits per bank (xor):  %04x %04x %04x %04x   (bank 0-3)\n",
            R.tb_xor[0], R.tb_xor[1], R.tb_xor[2], R.tb_xor[3]);
        for (b = 1; b < 22; b++)
            if (R.tx_alias[b] > 64) {
                out("    aliasing on byte-address bit %d (%d hits)\n", b, R.tx_alias[b]);
                any = 1;
            }
        if (any) out("    -> TMU DRAM address line (or RAS/CAS) open/shorted\n");
        else if (!R.texdata.pass) out("    -> errors follow the data-line faults above\n");
        else out("    -> scattered errors: weak DRAM, refresh, or power noise\n");
        /* the 32-bit bridge view only makes sense for the CPU write path:
           both texels of a write are in two different DRAM chips */
        if (R.texgood.ran && !R.txg_err)
            out("    (no search for shorted texture lines: read through the good frame buffer\n"
                "     bits the texels are right, see below)\n");
        else if (!tsh_report()) bridge_report("bit ", &R.tx_ka, &R.tx_jb);
    }
    if (tg_none)
        warnl("every frame buffer bit fails somewhere, so no texel can be read back\n"
              "         through a good bit: texture memory NOT tested (fix the frame buffer)\n");
    if (R.texgood.ran && pass < 9) {
        FxU16 un = 0;
        sub(far64 ? "the same texels, only through GOOD frame buffer bits (x=0, x=1, x=64)"
                  : "the same texels, read back only through GOOD frame buffer bits (x=0 + x=1)");
        out("    frame buffer bits skipped, FB-A..D:  %04x %04x %04x %04x\n",
            fbbad[0], fbbad[1], fbbad[2], fbbad[3]);
        for (l = 0; l < 4; l++) un |= R.txg_unver[l];
        if (un)
            out("    texel bits that land on a bad bit in EVERY position (not verified):\n"
                "                                         %04x %04x %04x %04x\n",
                R.txg_unver[0], R.txg_unver[1], R.txg_unver[2], R.txg_unver[3]);
        R.texgood.pass = (R.txg_err == 0);
        if (R.texgood.pass)
            res(1, "texture memory clean through the good frame buffer bits:\n         %s\n"
                   "         The texture failures above come from the frame buffer.\n",
                un ? "every texel bit except those above verified" : "every texel bit verified");
        else {
            res(0, "%lu texels wrong on GOOD frame buffer bits:\n         a texture-side fault of its own\n",
                R.txg_err);
            out("    wrong texel bits per texture bank (xor):  %04x %04x %04x %04x\n",
                R.txg_xor[0], R.txg_xor[1], R.txg_xor[2], R.txg_xor[3]);
        }
    }
    recover();
    r_reset_state();
}

/* ===================================================================== */
void t_tf_bus(void)
{
    FxU8 pats[24];
    int np = 0, i, v;
    FxU32 rgb;
    hr("8  TMU -> FBI data (TF bus), 8 bit per channel");
    R.tf.ran = 1;
    R.tf.pass = 0;                      /* "texture writes stall" below leaves early */
    R.tf_c0 = R.tf_c1 = R.tf_a0 = R.tf_a1 = 0;
    R.tf_nodecode = 0;
    if (skipped()) { R.tf.ran = 0; return; }
    R.dither_dup = ensure_sums();
    if (R.dither_dup) { warnl("skipped: dither table not unique (FBI side)\n"); R.tf.ran = 0; return; }
    out("  A 4x4 AI88 texel block is rendered with dithering on; the 16 pixels are\n"
        "  summed to recover the full 8-bit value the TMU sent (3dfx's own trick).\n"
        "  Colour = intensity I on R,G,B. Alpha is turned into colour by the FBI.\n");
    for (i = 0; i < 8; i++) pats[np++] = (FxU8)(1u << i);
    for (i = 0; i < 8; i++) pats[np++] = (FxU8)~(1u << i);
    pats[np++] = 0x00; pats[np++] = 0xFF; pats[np++] = 0x55; pats[np++] = 0xAA;
    r_reset_state();
    for (i = 0; i < np; i++)
        for (v = 0; v < 2; v++) {
            FxU8 I = v ? (FxU8)~pats[i] : pats[i];
            FxU8 A = v ? pats[i] : (FxU8)~pats[i];
            FxU8 r, g, b;
            g_const = (FxU16)((A << 8) | I);
            if (!tex_write_block(0, 0, 0, 4, 4, gen_const, NULL)) {
                res(0, "texture writes stall\n");
                recover();
                return;
            }
            /* colour */
            g_tex_fbz = SST_ENDITHER;
            tex_render_block(0, SST_AI88 | SST_TC_REPLACE | SST_TCA_REPLACE, 0, 0, 4, 4);
            if (read_color8(0, 0, &rgb, NULL)) {
                r = (FxU8)(rgb >> 16); g = (FxU8)(rgb >> 8); b = (FxU8)rgb;
                R.tf_c0 |= (FxU8)(I & ~(r & g & b));
                R.tf_c1 |= (FxU8)(~I & (r | g | b));
                if (opt.verbose || r != I || g != I || b != I)
                    out("    I=%02x -> R %02x G %02x B %02x%s\n", I, r, g, b,
                        (r != I || g != I || b != I) ? "   <-" : "");
            } else { R.tf_nodecode++; if (opt.verbose) out("    I=%02x -> no decode\n", I); }
            /* alpha, via FBI: out = C1(white) * alpha_from_TMU */
            fifo_wait(6);
            ISET(sst->c1, 0xFFFFFF);
            ISET(sst->fbzColorPath, SST_RGBSEL_C1 | SST_ASEL_TMUOUT | SST_CC_MAOTHER |
                 SST_CC_REVERSE_BLEND | SST_ENTEXTUREMAP);
            ISET(sst->textureMode, SST_AI88 | SST_TC_REPLACE | SST_TCA_REPLACE);
            ISET(sst->tLOD, 0);
            ISET(sst->texBaseAddr, 0);
            if (opt.sim != SIM_TMUDEAD) r_tex_rect(0, 0, 4, 4, 0, 0);
            wait_render("alpha render");
            if (read_color8(0, 0, &rgb, NULL)) {
                r = (FxU8)(rgb >> 16);
                R.tf_a0 |= (FxU8)(A & ~r);
                R.tf_a1 |= (FxU8)(~A & r);
                if (opt.verbose || r != A) out("    A=%02x -> %02x%s\n", A, r, r != A ? "   <-" : "");
            } else { R.tf_nodecode++; if (opt.verbose) out("    A=%02x -> no decode\n", A); }
            g_tex_fbz = 0;
        }
    {
        char a[10], b[10], c[10], d[10];
        bits8(a, R.tf_c0); bits8(b, R.tf_c1); bits8(c, R.tf_a0); bits8(d, R.tf_a1);
        out("    colour bits reading 0: %s  reading 1: %s\n", a, b);
        out("    alpha  bits reading 0: %s  reading 1: %s\n", c, d);
        out("    blocks that did not decode: %d of %d\n", R.tf_nodecode, np * 4);
    }
    R.tf.pass = !(R.tf_c0 | R.tf_c1 | R.tf_a0 | R.tf_a1) && R.tf_nodecode == 0;
    res(R.tf.pass, "TMU->FBI 8-bit data path %s\n", R.tf.pass ? "OK for colour and alpha" : "has errors");
    if (!R.tf.pass && R.texdata.ran && R.texdata.pass)
        out("         texture RAM test passed, so the fault is in the low colour bits or\n"
            "         alpha lines of the TF path (they are invisible in 16-bit readback)\n");
    r_reset_state();
}

/* ===================================================================== */
/* TMU config read at one FT or TF delay; 1 = decoded. A delay that hangs the
   chip so that not even the reset gets through ends here (after_timeout() in
   hw.c), before anything else is sent. */
static int delay_try(int ft, int d, FxU32 f3, FxU32 *cfg)
{
    FxU16 px[16];
    volatile FxU32 t1 = g_tmuInit1;
    int r;
    if (setjmp(g_step_jmp)) return -2;
    g_step = 1;
    if (ft) {
        ISET(sst->fbiInit3, (f3 & ~SST_FT_CLK_DEL_ADJ) | ((FxU32)d << SST_FT_CLK_DEL_ADJ_SHIFT));
        wait_render("ft");
    } else {
        t1 = (g_tmuInit1 & ~SST_TEX_TF_CLK_DEL_ADJ) | ((FxU32)d << SST_TEX_TF_CLK_DEL_ADJ_SHIFT);
        ISET(SST_TREX(sst, 0)->trexInit1, t1);
        wait_render("tf");
    }
    r = read_tmu_config(t1, cfg, px, 0);
    g_step = 0;
    return r;
}

void t_sweep_delays(void)
{
    FxU32 f3, cfg;
    int d, r, rep;
    unsigned long to;
    hr("9  Link timing: FT and TF clock delay sweep (16 MHz)");
    R.ftsweep.ran = 1;
    R.ft_ok_mask = R.tf_ok_mask = 0;
    if (skipped()) { R.ftsweep.ran = 0; return; }
    R.dither_dup = ensure_sums();
    f3 = IGET(sst->fbiInit3);
    to = g_timeouts; rep = g_timeout_reported; g_timeout_reported = 1;
    g_scan++;
    out("  3dfx defaults: FT 8 / TF F at 16 MHz bring-up, 5/5 at 50 MHz (FBI rev 2)\n");
    out("  FT delay: ");
    for (d = 0; d < 16; d++) {
        r = delay_try(1, d, f3, &cfg);
        if (r == 1 && (!R.tmucfg.pass || cfg == R.cfg_val)) R.ft_ok_mask |= 1 << d;
        if (r != 1) { ISET(sst->fbiInit3, f3); must_be_alive(); }  /* reset at a delay that works */
        outa(r == 1 ? A_PASS : A_FAIL, "%X", d);
    }
    ISET(sst->fbiInit3, f3);
    wait_render("ft restore");
    scan_end(); g_scan++;
    out("   (green = config decodes)\n  TF delay: ");
    for (d = 0; d < 16; d++) {
        r = delay_try(0, d, f3, &cfg);
        if (r == 1 && (!R.tmucfg.pass || cfg == R.cfg_val)) R.tf_ok_mask |= 1 << d;
        if (r != 1) { ISET(SST_TREX(sst, 0)->trexInit1, g_tmuInit1); must_be_alive(); }
        outa(r == 1 ? A_PASS : A_FAIL, "%X", d);
    }
    ISET(SST_TREX(sst, 0)->trexInit1, g_tmuInit1);
    wait_render("tf restore");
    recover();
    R.scan_timeouts += g_timeouts - to;
    g_timeouts = to; g_timeout_reported = rep;
    scan_end();
    out("\n");
    if (R.scan_timeouts)
        out("  (%lu pipeline timeouts at delays where the link does not work: expected)\n",
            R.scan_timeouts);
    R.ftsweep.pass = (R.ft_ok_mask != 0 && R.tf_ok_mask != 0);
    if (!R.ft_ok_mask && !R.tf_ok_mask) res(0, "no delay setting works: not a timing problem\n");
    else if (R.tmucfg.ran && !R.tmucfg.pass) res(0, "only some delay settings work: marginal link / clock\n");
    else res(1, "working window FT %04x  TF %04x (bit n = delay n OK)\n", R.ft_ok_mask, R.tf_ok_mask);
}

/* ===================================================================== */
static unsigned long g_qte[4];          /* wrong texels and bits per texture bank */
static FxU16 g_qtx[4];
static int quick_tex(void)
{
    static FxU16 px[256 * 8];
    int i, e = 0;
    g_tinv = 0;
    memset(g_qte, 0, sizeof(g_qte)); memset(g_qtx, 0, sizeof(g_qtx));
    if (!tex_write_block(0x40000, 0, 0, 256, 8, gen_hash, NULL)) return 9999;
    tex_render_block(0x40000, SST_RGB565 | SST_TC_REPLACE | SST_TCA_REPLACE, 0, 0, 256, 8);
    read_block(0, 0, 256, 8, px);
    for (i = 0; i < 256 * 8; i++) {
        FxU32 a = 0x40000 + ((FxU32)(i >> 8) << 9) + ((FxU32)(i & 255) << 1);
        FxU16 d = (FxU16)(sim_tmu_pixel(px[i]) ^ texhash(a));
        if (!d) continue;
        e++;
        g_qte[tex_bank(i & 255, i >> 8)]++;
        g_qtx[tex_bank(i & 255, i >> 8)] |= d;
    }
    return e;
}

/* 2.18: at 16 MHz every texel is right (section 7), but at higher clocks all
   wrong ones sit in ONE texture DRAM and in one or two bits: that line is too
   slow. Seen on a real card: the sweep failed at 50 MHz and the report blamed
   heat and clocks, although nothing but U13 bit 7 was wrong. */
static int slow_texels(unsigned long *e, FxU16 *x)    /* per bank: wrong texels, wrong bits */
{
    unsigned long tot = 0;
    int l, i, sweep = R.clk.ran && !R.clk.pass;
    if (!R.texdata.ran || !R.texdata.pass || !R.texaddr.ran || !R.texaddr.pass) return 0;
    if (!R.fbdata.ran || !R.fbdata.pass || !R.fbaddr.ran || !R.fbaddr.pass || R.warm_fb) return 0;
    if (sweep)
        for (i = 0; i < R.clk_n; i++)
            if (R.clk_fb[i] || (R.clk_mhz[i] <= 50 && R.clk_cfg[i] < 3)) return 0;   /* not only the texels */
    for (l = 0; l < 4; l++) {
        e[l] = (sweep ? R.clk_te[l] : 0) + (R.warm_tex ? R.warm_te[l] : 0);
        x[l] = (FxU16)(!e[l] ? 0 : (sweep ? R.clk_tx[l] : 0) | (R.warm_tex ? R.warm_tx[l] : 0));
        tot += e[l];
    }
    return tot >= 4;
}

static int bits_in(FxU16 x)
{
    int i, n = 0;
    for (i = 0; i < 16; i++) n += (x >> i) & 1;
    return n;
}

int tex_slow_line(int *bank, FxU16 *bits)
{
    unsigned long e[4];
    FxU16 x[4];
    int l, n = 0;
    if (!slow_texels(e, x)) return 0;
    for (l = 0; l < 4; l++) if (e[l]) { n++; *bank = l; }
    if (n != 1 || bits_in(x[*bank]) < 1 || bits_in(x[*bank]) > 2) return 0;
    *bits = x[*bank];
    return 1;
}

/* 2.18: the same, but the wrong bits are (nearly) all of ONE BYTE: that is no
   data line but the CAS of that byte. Banks 0 + 1 and banks 2 + 3 share theirs,
   so both of them fail when the line is slow, and one alone when only its own
   pin has a bad contact. Seen on a real card: banks 2 and 3, bits 0-7, perfect
   up to 25 MHz, every texel wrong at 50. */
int tex_slow_cas(int *banks, int *high)
{
    unsigned long e[4];
    FxU16 x[4], all = 0;
    int l, m = 0;
    if (!slow_texels(e, x)) return 0;
    for (l = 0; l < 4; l++)
        if (e[l]) {
            if (bits_in(x[l]) < 5) return 0;
            m |= 1 << l; all |= x[l];
        }
    if ((m & 3) && (m & 12)) return 0;
    if ((all & 0x00FF) && (all & 0xFF00)) return 0;
    *banks = m; *high = (all & 0xFF00) != 0;
    return 1;
}

static int quick_fb(void)
{
    int x, y, e = 0;
    lfb_mode_rw(0, 0);
    ISET(sst->fbzMode, SST_RGBWRMASK | SST_DRAWBUFFER_FRONT);
    for (y = 200; y < 216; y++)
        for (x = 0; x < 640; x += 2)
            fb_write_pair(x, y, fbhash(x, y, 0, 0), fbhash(x + 1, y, 0, 0));
    sst1InitIdleFBI(sstbase);
    for (y = 200; y < 216; y++)
        for (x = 0; x < 640; x += 2) {
            FxU32 d = lfb_rd32(x, y);
            if ((FxU16)d != fbhash(x, y, 0, 0)) e++;
            if ((FxU16)(d >> 16) != fbhash(x + 1, y, 0, 0)) e++;
        }
    return e;
}

/* FT / TF delay values (0-15) that give a correct config readback at the
   current clock; the other delay stays at 'base' */
/* 512 random texels written and read back: texture data needs more timing
   margin on the FT/TF link than the near-constant TMU config pixels */
static int g_win_tex = 1;   /* 0: texture already fails at 16 MHz -> config only */
/* the download goes FBI -> TMU over FT: only call it with an FT delay that
   is known to work (see delay_windows) */
static int small_tex_upload(void)
{
    if (!g_win_tex) return 1;
    g_tinv = 0;
    if (!tex_write_block(0x40000, 0, 0, 256, 2, gen_hash, NULL)) { recover(); return 0; }
    return 1;
}

/* render the uploaded texels (TMU -> FBI over TF) and compare */
static int small_tex_check(void)
{
    static FxU16 px[256 * 2];
    int i;
    if (!g_win_tex) return 1;
    tex_render_block(0x40000, SST_RGB565 | SST_TC_REPLACE | SST_TCA_REPLACE, 0, 0, 256, 2);
    read_block(0, 0, 256, 2, px);
    for (i = 0; i < 256 * 2; i++) {
        FxU32 a = 0x40000 + ((FxU32)(i >> 8) << 9) + ((FxU32)(i & 255) << 1);
        if (sim_tmu_pixel(px[i]) != texhash(a)) return 0;
    }
    return 1;
}

static int small_tex_ok(void) { return small_tex_upload() && small_tex_check(); }

/* Which TMU config value counts as "reads back right"? Test 6 knows it
   (R.cfg_val). When test 8 runs alone, test 6 has not run: then the value
   read twice alike at 3dfx's own delays at the start of the sweep is the
   reference. Before 2.6 any value that decoded was accepted, so garbage at
   a broken delay counted as working - and the texture download that
   followed froze the PC. */
static FxU32 g_cfg_ref = 0;
static int g_cfg_have = 0;
static int cfg_match(FxU32 cfg)
{
    if (R.tmucfg.pass) return cfg == R.cfg_val;
    if (g_cfg_have) return cfg == g_cfg_ref;
    return 1;
}

static int g_row = 0;   /* clock sweep row, high nibble of the trace code */
#define TR(step) ((g_row << 4) | (step))

/* one FT delay: do config and texels come through? (see delay_try()) */
static int ft_works(FxU32 f3, int base, int d)
{
    FxU32 cfg;
    FxU16 px[16];
    int up, ok = 0;
    if (setjmp(g_step_jmp)) return 0;
    g_step = 1;
    /* Texel data travels FBI -> TMU over FT. A texture download over an
       FT delay that does not work froze the whole PC (PCI bus hang,
       test 8 alone, last step "FT 0: 512 texels"). So the texels are
       downloaded at the base FT delay (3dfx's value, works), then FT is
       switched to d and the TMU only renders them. */
    mojo_trace(TR(8), "FT %X: upload texels at base FT %X", d, base >> 4);
    ISET(sst->fbiInit3, (f3 & ~SST_FT_CLK_DEL_ADJ) | ((FxU32)(base >> 4) << SST_FT_CLK_DEL_ADJ_SHIFT));
    wait_render("ft base");
    up = small_tex_upload();
    mojo_trace(TR(7), "FT %X: set delay + config read", d);
    ISET(sst->fbiInit3, (f3 & ~SST_FT_CLK_DEL_ADJ) | ((FxU32)d << SST_FT_CLK_DEL_ADJ_SHIFT));
    wait_render("ft");
    if (read_tmu_config(g_tmuInit1, &cfg, px, 0) == 1 && cfg_match(cfg)) {
        mojo_trace(TR(0xC), "FT %X: render + read texels", d);
        ok = up && small_tex_check();
    }
    g_step = 0;
    return ok;
}

/* one TF delay. TF only carries TMU -> FBI data; the download still uses the
   base FT delay, so the full upload + check is safe here */
static int tf_works(int d)
{
    FxU32 cfg, t1 = (g_tmuInit1 & ~SST_TEX_TF_CLK_DEL_ADJ) | ((FxU32)d << SST_TEX_TF_CLK_DEL_ADJ_SHIFT);
    FxU16 px[16];
    int ok = 0;
    if (setjmp(g_step_jmp)) return 0;
    g_step = 1;
    mojo_trace(TR(9), "TF %X: set delay + config read", d);
    ISET(SST_TREX(sst, 0)->trexInit1, t1);
    wait_render("tf");
    if (read_tmu_config(t1, &cfg, px, 0) == 1 && cfg_match(cfg)) {
        mojo_trace(TR(0xA), "TF %X: 512 texels", d);
        ok = small_tex_ok();
    }
    g_step = 0;
    return ok;
}

/* FT / TF delays (0-15) that work at the current clock: the TMU config
   reads back AND 512 random texels come back right. The other delay stays
   at 'base'. Ends early when the base delays do not bring the chip back. */
static void delay_windows(int base, int *ftm, int *tfm)
{
    FxU32 f3 = IGET(sst->fbiInit3);
    int d;
    unsigned long to = g_timeouts;   /* delays at the window edges hang the
                                        pipeline: expected, counted apart */
    int rep = g_timeout_reported, stuck = 0;
    g_timeout_reported = 1;          /* no warning for an expected hang */
    *ftm = *tfm = 0;
    for (d = 0; d < 16 && !stuck; d++) {
        if (ft_works(f3, base, d)) *ftm |= 1 << d;
        mojo_trace(TR(0xE), "FT %X: back to base FT, recover", d);
        /* the TMU reset in recover() is sent over FT: use a working delay */
        ISET(sst->fbiInit3, (f3 & ~SST_FT_CLK_DEL_ADJ) | ((FxU32)(base >> 4) << SST_FT_CLK_DEL_ADJ_SHIFT));
        stuck = !card_alive() && !card_alive();
    }
    for (d = 0; d < 16 && !stuck; d++) {
        if (tf_works(d)) *tfm |= 1 << d;
        mojo_trace(TR(0xE), "TF %X: recover", d);
        stuck = !card_alive() && !card_alive();
    }
    R.scan_timeouts += g_timeouts - to;
    g_timeouts = to;
    g_timeout_reported = rep;
}

/* middle of the longest run of set bits (-1 if none) */
static int mid_of_run(int m)
{
    int d, best = -1, bl = 0, st = -1;
    for (d = 0; d <= 16; d++) {
        if (d < 16 && ((m >> d) & 1)) { if (st < 0) st = d; continue; }
        if (st >= 0 && d - st > bl) { bl = d - st; best = st + (d - st - 1) / 2; }
        st = -1;
    }
    return best;
}

static void mask16(char *o, int m)
{
    int d;
    for (d = 0; d < 16; d++) o[d] = (char)((m >> d) & 1 ? "0123456789ABCDEF"[d] : '.');
    o[16] = 0;
}

static int clk_ok(int i) { return R.clk_cfg[i] == 3 && !R.clk_tex[i] && !R.clk_fb[i]; }

/* steps from delay d to the nearest failing delay inside 0-15 (the ends of
   the range count as good); -1 if d itself does not work */
static int margin_of(int m, int d)
{
    int k, lo = 99, hi = 99;
    if (!((m >> d) & 1)) return -1;
    for (k = d - 1; k >= 0; k--) if (!((m >> k) & 1)) { lo = d - 1 - k; break; }
    for (k = d + 1; k < 16; k++) if (!((m >> k) & 1)) { hi = k - d - 1; break; }
    return lo < hi ? lo : hi;
}

/* clock i is fine: no errors with 3dfx's delays AND at least one working
   delay step on both sides of them */
static int clk_good(int i) { return clk_ok(i) && R.clk_marg[i] >= 1; }
/* 2.18: section 7 found the texture memory faulty. The texels of the sweep go
   through it: wrong ones say nothing about clocks and delays then. */
static int clk_texmem(void)
{
    return (R.texdata.ran && !R.texdata.pass) || (R.texaddr.ran && !R.texaddr.pass);
}

/* set the clock, let PLL and TMU settle, then measure with delays d.
   3dfx's own switch waits for the PLL, but the TMU keeps running while
   the clock changes; on real cards the first texture/config access after a
   change could fail on good cards too (2.2 logs: the same clocks failed on
   a good and a bad Monster 3D). So: wait, reset the pipeline, one
   throw-away config read, then measure. */
static int clk_measure_1(int mhz, int d, int *okc, int *te, int *fe)
{
    FxU32 cfg;
    FxU16 px[16];
    clock_t t0;
    int k;
    unsigned long to = g_timeouts;
    mojo_trace(TR(1), "%d MHz FT %X TF %X: set clock", mhz, d >> 4, d & 15);
    if (!set_grxclk(mhz, d >> 4, d & 15)) return 0;
    mojo_trace(TR(2), "%d MHz: clock set, settle + recover", mhz);
    t0 = clock();
    while (clock() - t0 < CLOCKS_PER_SEC / 20) rdstat();
    recover();
    r_reset_state();
    mojo_trace(TR(3), "%d MHz: texture memory config", mhz);
    tex_cfg_mem(R.tex_mb ? R.tex_mb : 2);
    build_sum_tables();
    mojo_trace(TR(4), "%d MHz: config readback x4", mhz);
    (void)read_tmu_config(g_tmuInit1, &cfg, px, 0);
    if (!R.tmucfg.pass && !g_cfg_have) {
        /* test 6 has not run: take the reference config here (twice alike) */
        FxU32 c1 = 0, c2 = 1;
        if (read_tmu_config(g_tmuInit1, &c1, px, 0) == 1 &&
            read_tmu_config(g_tmuInit1, &c2, px, 0) == 1 && c1 == c2) {
            g_cfg_ref = c1;
            g_cfg_have = 1;
        }
    }
    R.scan_timeouts += g_timeouts - to;
    g_timeouts = to;
    *okc = 0;
    for (k = 0; k < 3; k++)
        if (read_tmu_config(g_tmuInit1, &cfg, px, 0) == 1 && cfg_match(cfg)) (*okc)++;
    r_reset_state();
    tex_cfg_mem(R.tex_mb ? R.tex_mb : 2);
    mojo_trace(TR(5), "%d MHz: 2048 texels", mhz);
    *te = quick_tex();
    mojo_trace(TR(6), "%d MHz: frame buffer check", mhz);
    *fe = quick_fb();
    return 1;
}

/* the same, but a clock at which the chip hangs for good ends the measurement
   at once: nothing came back */
static int clk_measure(int mhz, int d, int *okc, int *te, int *fe)
{
    int r;
    memset(g_qte, 0, sizeof(g_qte)); memset(g_qtx, 0, sizeof(g_qtx));
    if (setjmp(g_step_jmp)) { *okc = 0; *te = 9999; *fe = 0; return 1; }
    g_step = 1;
    r = clk_measure_1(mhz, d, okc, te, fe);
    g_step = 0;
    return r;
}

/* Does a reset bring the chip back at this clock? If not: back to 16 MHz.
   When that does not help either, the card is gone and the test ends. */
static int clk_alive(void)
{
    if (card_alive() || card_alive()) return 1;
    set_grxclk(16, 8, 15);
    must_be_alive();
    return 0;
}

void t_clock_sweep(void)
{
    /* 16-36 MHz: reference (how the delay windows shrink with speed);
       50 MHz: what games use, decides PASS/FAIL; 52 and 55 MHz: overclocking
       headroom, warn only. 38-49 MHz are not tested: see README.md. */
    static const int f[] = { 16, 25, 30, 33, 36, 50, 52, 55 };
    int i, n = sizeof(f) / sizeof(f[0]), rep0, basic, aborted = 0;
    unsigned long to0;
    hr("10 Graphics clock sweep (Voodoo1 runs games at 50 MHz)");
    R.clk.ran = 1;
    R.clk_n = 0;
    R.clk_kind = CLK_OK;
    memset(R.clk_te, 0, sizeof(R.clk_te)); memset(R.clk_tx, 0, sizeof(R.clk_tx));
    if (skipped()) { R.clk.ran = 0; return; }
    out("  At every clock: 3dfx's own FT/TF delays for this chip revision (FBI %d,\n"
        "  TMU %lu), then every FT and TF delay 0-F (window = config reads back AND\n"
        "  512 random texels come back right). 'margin' = working delay steps\n"
        "  around 3dfx's value; 'edge' = 3dfx's value is the last one that works.\n"
        "  Only 50 MHz (what games use) decides PASS/FAIL; the frame buffer does\n"
        "  not use these delays, so fb errors at any clock = memory timing.\n",
        R.fbi_rev, R.tmucfg.pass ? (unsigned long)(R.cfg_val & 7) : 1UL);
    /* no timeout warnings in the middle of the table: count them instead */
    to0 = g_timeouts; rep0 = g_timeout_reported; g_timeout_reported = 1;
    basic = 0;
    g_cfg_have = 0;
    g_scan++;
    out("  MHz  FT/TF cfg  tex   fb FT window        TF window       margin retry\n");
    /* commit the log to disk now and after every row, so a freeze does not
       leave a 0-byte log; with /TRACE (menu T) after every line and step */
    log_sync(opt.trace);
    for (i = 0; i < n; i++) {
        int d = default_delay_for(f[i]), okc = 0, te = 0, fe = 0, ftm = 0xFFFF, tfm = 0xFFFF, j = R.clk_n, settle = 0, alive;
        char a[20], b[20];
        g_row = i;
        if (!clk_measure(f[i], d, &okc, &te, &fe)) { out("  %3d  could not set clock\n", f[i]); continue; }
        alive = clk_alive();
        if (i == 0) {
            g_win_tex = te == 0 && !clk_texmem();
            if (fe || R.dither_dup) {
                basic = 1;
                out("  (the frame buffer already fails at 16 MHz, and every TMU readback goes\n"
                    "   through it: no delay windows. The table only shows whether the errors\n"
                    "   change with the clock.)\n");
            } else if (!okc && R.tmuresp.ran && !R.tmuresp.pass && !(R.ft_ok_mask && R.tf_ok_mask)) {
                basic = 1;      /* 256 delay settings that cannot work: 2 to 3 minutes */
                out("  (the TMU does not answer with any delay, see sections 6 and 9: no delay\n"
                    "   windows)\n");
            } else if (te)
                out("  (texture data already fails at 16 MHz: windows use the TMU config\n"
                    "   readback only)\n");
            else if (!g_win_tex)
                out("  (the texture memory is faulty, see section 7: windows use the TMU\n"
                    "   config readback only)\n");
        }
        if (alive && !basic && (okc < 3 || te || fe)) {
            /* one repeat at the same clock and delays before it counts */
            int o2, t2, f2;
            if (clk_measure(f[i], d, &o2, &t2, &f2) && o2 == 3 && !t2 && !f2) {
                settle = 1; okc = o2; te = t2; fe = f2;
            }
            alive = clk_alive();
        }
        if (alive && te) {                      /* after a repeat: the repeat's texels */
            int l;
            for (l = 0; l < 4; l++) { R.clk_te[l] += g_qte[l]; R.clk_tx[l] |= g_qtx[l]; }
        }
        if (!alive) ftm = tfm = 0;
        else if (!basic) { delay_windows(d, &ftm, &tfm); alive = clk_alive(); }
        R.clk_mhz[j] = f[i]; R.clk_cfg[j] = okc; R.clk_tex[j] = te; R.clk_fb[j] = fe;
        R.clk_del[j] = d; R.clk_ftm[j] = ftm; R.clk_tfm[j] = tfm; R.clk_settle[j] = settle;
        {
            int m1 = margin_of(ftm, d >> 4), m2 = margin_of(tfm, d & 15);
            R.clk_marg[j] = basic ? 99 : m1 < m2 ? m1 : m2;
        }
        R.clk_bdel[j] = -1; R.clk_cfg2[j] = 0; R.clk_tex2[j] = 0;
        mask16(a, ftm); mask16(b, tfm);
        if (basic) { strcpy(a, "       --       "); strcpy(b, a); }
        {
            char ms[8];
            if (R.clk_marg[j] < 0) strcpy(ms, "out ");
            else if (R.clk_marg[j] == 0) strcpy(ms, "edge");
            else if (basic) strcpy(ms, " -- ");
            else if (R.clk_marg[j] > 9) strcpy(ms, " ok ");
            else sprintf(ms, "  %d ", R.clk_marg[j]);
            outa(clk_good(j) ? A_PASS : (fe || f[i] == 50) ? A_FAIL : A_WARN,
                 "  %3d%c %X/%X  %d/3 %4d %4d %s %s %s", f[i], settle ? '*' : ' ',
                 d >> 4, d & 15, okc, te > 9999 ? 9999 : te, fe > 9999 ? 9999 : fe, a, b, ms);
        }
        if (alive && !basic && (okc < 3 || te || R.clk_marg[j] < 1) && ftm && tfm) {
            int bf = mid_of_run(ftm), bt = mid_of_run(tfm), c2, t2, f2;
            mojo_trace(TR(0xB), "%d MHz: retry with FT %X TF %X", f[i], bf, bt);
            if (clk_measure(f[i], (bf << 4) | bt, &c2, &t2, &f2)) {
                R.clk_tex2[j] = t2;
                R.clk_cfg2[j] = c2;
                R.clk_bdel[j] = (bf << 4) | bt;
                out(" %X/%X %d/3 %d", bf, bt, c2, t2 > 9999 ? 9999 : t2);
            }
        }
        out("\n");
        log_sync(opt.trace);
        R.clk_n++;
        (void)clk_alive();
        if (key_abort()) { warnl("aborted by ESC\n"); aborted = 1; break; }
    }
    R.scan_timeouts += g_timeouts - to0;
    g_timeouts = to0;
    g_timeout_reported = rep0;
    {
        int k, ns = 0;
        for (k = 0; k < R.clk_n; k++) ns += R.clk_settle[k];
        if (ns)
            out("  * failed right after the clock change, passed on a repeat at the same\n"
                "    clock and delays: settling, not counted as a failure\n");
        if (R.scan_timeouts)
            out("  (%lu pipeline timeouts during the sweeps: delays outside a window hang\n"
                "   the TMU link - expected, not counted in the summary)\n",
                R.scan_timeouts);
    }
    mojo_trace(0xFD, "sweep done: 3dfx re-init");
    hw_reinit();
    scan_end();
    tex_cfg_mem(R.tex_mb ? R.tex_mb : 2);
    mojo_trace(0xFE, "re-init done");
    log_sync(0);
    {
        int k, nfb = 0, nedge = 0, low = 0, g50 = -1, nowin = 0;
        char fl[100], fe2[100], fn[100];
        fl[0] = fe2[0] = fn[0] = 0;
        for (k = 0; k < R.clk_n; k++) {
            if (R.clk_mhz[k] == 50) g50 = k;
            if (R.clk_fb[k]) nfb++;
            if (!clk_good(k)) {
                int none = !R.clk_ftm[k] || !R.clk_tfm[k];
                if (R.clk_mhz[k] <= 16 && !clk_ok(k)) low = 1;
                if (none) nowin++;
                nedge++;
                /* 16 MHz with right data but a narrow window is no failure */
                if ((R.clk_mhz[k] > 16 || !clk_ok(k)) && strlen(fl) < 80)
                    sprintf(fl + strlen(fl), " %d", R.clk_mhz[k]);
                if (none) { if (strlen(fn) < 80) sprintf(fn + strlen(fn), " %d", R.clk_mhz[k]); }
                else if (strlen(fe2) < 80) sprintf(fe2 + strlen(fe2), " %d", R.clk_mhz[k]);
            }
        }
        if (low) R.clk_kind = CLK_LOW;
        else if (clk_texmem() && !nfb && nedge) R.clk_kind = CLK_TEXMEM;
        else if (nfb) R.clk_kind = CLK_FBMEM;
        else if (nowin) R.clk_kind = CLK_SPEED;
        else if (nedge) R.clk_kind = CLK_DELAY;
        else R.clk_kind = CLK_OK;
        /* games run at 50 MHz: only that clock (and memory errors anywhere)
           make the sweep FAIL; other clocks only warn */
        R.clk.pass = !nfb && !low && (g50 < 0 ? !nedge : clk_good(g50));
        {
            int bk;
            FxU16 bits;
            int hi;
            if ((R.clk_kind == CLK_SPEED || R.clk_kind == CLK_DELAY) &&
                (tex_slow_line(&bk, &bits) || tex_slow_cas(&bk, &hi))) R.clk_kind = CLK_TEXLINE;
        }
        if (aborted && R.clk.pass) {
            not_run(&R.clk);
            out("  (back to 16 MHz, 3dfx init defaults)\n");
            return;
        }
        R.clk_warn = R.clk.pass && nedge;
        if (R.clk_kind == CLK_OK) res(1, "clock sweep clean, 3dfx's delays have margin at every clock\n");
        else if (R.clk.pass) {
            infol("50 MHz (what games use) works with margin. Other clocks:\n");
            if (fe2[0])
                out("    - 3dfx's delay at the edge / outside the window at%s MHz:\n"
                    "      a delay from the retry column (SST_FT_CLK_DEL / SST_TF0_CLK_DEL)\n"
                    "      fixes them.\n", fe2);
            if (fn[0])
                out("    - NO delay gets textures through at%s MHz (the TMU config\n"
                    "      still reads back): this card's texture path does not work at\n"
                    "      those clocks. Keep games at 50 MHz (SET SST_GRXCLK=50) and check\n"
                    "      that no driver or tweak tool sets one of these clocks.\n", fn);
        } else
            res(0, "clock sweep fails at%s MHz\n", fl);
        switch (R.clk.pass ? CLK_OK : R.clk_kind) {
        case CLK_DELAY:
            out("    -> at 50 MHz 3dfx's delay sits on the edge of this card's working\n"
                "       window: FBI <-> TMU link timing (TMU clock pin 186, FT/TF lines,\n"
                "       decoupling near the TMU). Workaround: SET SST_FT_CLK_DEL=x and\n"
                "       SET SST_TF0_CLK_DEL=y with x, y from the retry column at 50 MHz.\n");
            break;
        case CLK_FBMEM:
            out("    -> the FRAME BUFFER fails at some clocks (it does not use FT/TF):\n"
                "       FBI <-> DRAM timing at that memory clock: slow / marginal DRAM,\n"
                "       DRAM joints, FBI memory pins, decoupling near the DRAMs.\n");
            break;
        case CLK_SPEED:
            out("    -> no delay works at all at some clocks: a real speed limit - heat,\n"
                "       decoupling, clock quality, marginal joints near FBI / TMU.\n");
            break;
        case CLK_TEXLINE: {
            int bk = 0, hi;
            FxU16 bits = 0;
            if (tex_slow_cas(&bk, &hi)) {
                out("    -> not the clock: every wrong texel has only bits %s wrong and is in\n"
                    "       texture bank%s. That is one line, the CAS of this byte. It is too slow.\n",
                    hi ? "8-15" : "0-7", bk == 3 ? "s 0 and 1" : bk == 12 ? "s 2 and 3" :
                    bk == 1 ? " 0" : bk == 2 ? " 1" : bk == 4 ? " 2" : " 3");
                break;
            }
            tex_slow_line(&bk, &bits);
            out("    -> not the clock: every wrong texel has bits %04x wrong and is in\n"
                "       texture DRAM %s. That line is too slow.\n", bits, tex_bank_name(bk));
            break; }
        case CLK_TEXMEM:
            out("    -> the texture memory is faulty (section 7) and these texels go through\n"
                "       it, so this says nothing about the clocks. Repair that first.\n");
            break;
        case CLK_LOW:
            out("    -> fails already at 16 MHz: a fault, not timing (see sections 4-8).\n");
            break;
        }
    }
    out("  (back to 16 MHz, 3dfx init defaults)\n");
}

/* ===================================================================== */
/* Live error monitor: frame buffer write/read sweeps forever, with beep */
void spk(int on)
{
    if (on) {
        outp(0x43, 0xB6); outp(0x42, 0x50); outp(0x42, 0x05);   /* ~880 Hz */
        outp(0x61, inp(0x61) | 3);
    } else outp(0x61, inp(0x61) & ~3);
}

static void fb_prepare(FxU32 *i0)
{
    sst1InitIdle(sstbase);
    *i0 = IGET(sst->fbiInit0);
    ISET(sst->fbiInit0, *i0 & ~SST_MEM_FIFO_EN);
    sst1InitIdleFBI(sstbase);
    layout_800();
    ISET(sst->fbzMode, SST_RGBWRMASK | SST_ZAWRMASK | SST_DRAWBUFFER_FRONT);
    wait_render("fbzMode");
}

static void fb_restore(FxU32 i0)
{
    layout_640();
    ISET(sst->fbiInit0, i0);
    sst1InitIdleFBI(sstbase);
    lfb_mode_rw(0, 0);
}

/* 2.18: change the clock for a loop. 3dfx's code sends a texel right after the
   change, still with the delays of the OLD clock. From 16 straight to 50 MHz
   that is TF delay F where 3-9 work: the TMU stops for good (seen on the
   reference board; up to 2.17 key 8 of the scope menu did just that). The slow
   clock takes the delays of the fast one, so going up they are set first. Then
   as in the clock sweep: wait for the PLL, reset, one config read to throw away. */
void go_clock(int mhz)
{
    int d = default_delay_for(mhz);
    FxU32 cfg;
    FxU16 px[16];
    clock_t t0;
    if (mhz > g_grxclk) set_delays(d >> 4, d & 15);
    if (!set_grxclk(mhz, d >> 4, d & 15)) return;
    t0 = clock();
    while (clock() - t0 < CLOCKS_PER_SEC / 20) rdstat();
    recover();
    r_reset_state();
    tex_cfg_mem(R.tex_mb ? R.tex_mb : 2);
    build_sum_tables();
    (void)read_tmu_config(g_tmuInit1, &cfg, px, 0);
    r_reset_state();
    tex_cfg_mem(R.tex_mb ? R.tex_mb : 2);
}

/* ---- live monitor (menu S -> 9, /WARM) ----
   Up to 2.17 it only watched the frame buffer. Now one sweep is
   - the frame buffer: 800x600 front + back, random data,
   - texture memory: 4 blocks of 128 KB, other ones every sweep, drawn and
     read back; only through frame buffer bits that never failed,
   - drawing: the same picture every time (Gouraud, dithered, textured). It
     must be the same, pixel for pixel, as the first one.
   Heat, cold and pressure can be tried on the whole card, and a card that
   fails only when it is warm shows it here. */
enum { MON_FB = 1, MON_TEX = 2, MON_DRAW = 4 };
static FxU32 g_mon_seed;
static FxU16 gen_mon(FxU32 addr, int s, int t, void *ctx)
{
    (void)s; (void)t; (void)ctx;
    return hash16((addr >> 1) ^ g_mon_seed);
}

static void mon_picture(FxU16 *px)
{
    r_reset_state();
    r_fill(0, 0, 256, 128, 0x204060, 0);
    r_clip(0, 0, 256, 128);
    fifo_wait(30);
    ISET(sst->fbzColorPath, SST_RGBSEL_RGBA | SST_CC_PASS);
    ISET(sst->fbzMode, SST_DRAWBUFFER_FRONT | SST_RGBWRMASK | SST_ENRECTCLIP | SST_ENDITHER);
    ISET(sst->r, 4L << 12); ISET(sst->g, 250L << 12); ISET(sst->b, 90L << 12); ISET(sst->a, 0);
    ISET(sst->drdx, 1L << 11); ISET(sst->dgdx, -(1L << 11)); ISET(sst->dbdx, 1L << 10);
    ISET(sst->drdy, 1L << 10); ISET(sst->dgdy, -(1L << 10)); ISET(sst->dbdy, 1L << 10);
    ISET(sst->vA.x, 0); ISET(sst->vA.y, 0);
    ISET(sst->vB.x, 256 * XY_ONE); ISET(sst->vB.y, 0);
    ISET(sst->vC.x, 0); ISET(sst->vC.y, 128 * XY_ONE);
    ISET(sst->triangleCMD, 0);
    wait_render("gouraud");
    tex_render_block(0, SST_RGB565 | SST_TC_REPLACE | SST_TCA_REPLACE, 128, 64, 64, 48);
    r_noclip();
    read_block(0, 0, 256, 128, px);
}

/* what: MON_*. seconds 0 = until ESC (menu), else /WARM: stops by itself.
   Returns the number of errors. */
unsigned long live_monitor(int what, long seconds)
{
    static FxU16 bl[256 * 256], pic0[256 * 128], pic[256 * 128];
    static Inter ia;
    static Results keep;
    FxU32 i0, seed = 1;
    unsigned long sweeps = 0, err[2][4], bitc[4][16], terr[4], tn = 0, pics = 0, badpics = 0, now, last[3];
    unsigned long mfb = 0, mtx = 0, mpic = 0, total = 0;
    FxU16 msk[4], tmsk[4], fbbad[4];
    int beep = !seconds, k, l, blk = 0, stop = 0, mb = R.tex_mb ? R.tex_mb : 2, havepic = 0;
    long first = -1, minute = 0, s = 0;
    clock_t t0;
    char b[140];        /* the per-bit line is 82 characters with four 10-digit counts */
    con_showcursor(0);
    keep = R;                                       /* the monitor must not change the tests' results */
    if (seconds) go_clock(50);                      /* warm-up: at the clock games use */
restart:
    memset(err, 0, sizeof(err)); memset(bitc, 0, sizeof(bitc)); memset(msk, 0, sizeof(msk));
    memset(terr, 0, sizeof(terr)); memset(tmsk, 0, sizeof(tmsk)); memset(last, 0, sizeof(last));
    memset(&ia, 0, sizeof(ia));
    sweeps = tn = pics = badpics = mfb = mtx = mpic = total = 0;
    first = -1; minute = 0; havepic = 0;
    /* bits the tests found bad: texels and pictures are not judged through them */
    for (l = 0; l < 4; l++) fbbad[l] = (FxU16)(R.fb_s0[l] | R.fb_s1[l] | R.fb_xor[l]);
    t0 = clock();
    con_cls(A_NORM);
    outa(A_TITLE, seconds ? "Warm-up test  (frame buffer, texture memory, drawing: again and again)\n\n"
                          : "Live monitor  (heat, cool or press parts while this runs, errors beep)\n\n");
    out("  Keys: ESC back   B beep on/off   R reset counters   F frame buffer only\n"
        "        T texture memory only   A everything\n\n");
    if (logf) fprintf(logf, "\n-- %s: errors per minute (frame buffer, texels, pictures)\n",
                      seconds ? "warm-up test" : "live monitor");
    while (!stop) {
        int buf, x, y;
        now = 0;
        g_waited = 0;                               /* only a hang that lasts ends this */
        if (what & MON_FB) {
            fb_prepare(&i0);
            for (buf = 0; buf < 2; buf++) {
                FxU32 sd = mix32(seed * 2 + buf);
                lfb_mode_rw(buf, buf);
                for (y = 0; y < 600; y++)
                    for (x = 0; x < 800; x += 2)
                        fb_write_pair(x, y, hash16(sd ^ ((FxU32)y << 10) ^ (FxU32)x),
                                      hash16(sd ^ ((FxU32)y << 10) ^ (FxU32)(x + 1)));
                sst1InitIdleFBI(sstbase);
                for (y = 0; y < 600; y++)
                    for (x = 0; x < 800; x += 2) {
                        FxU32 g = fb_read32(x, y), w, xo;
                        int p, c0 = px_chip(buf, x, y);
                        w = (FxU32)hash16(sd ^ ((FxU32)y << 10) ^ (FxU32)x) |
                            ((FxU32)hash16(sd ^ ((FxU32)y << 10) ^ (FxU32)(x + 1)) << 16);
                        xo = w ^ g;
                        if (xo)
                            for (p = 0; p < 2; p++) {
                                FxU16 xp = (FxU16)(p ? xo >> 16 : xo);
                                int bi;
                                if (!xp) continue;
                                err[buf][c0 + p]++; now++; mfb++;
                                msk[c0 + p] |= xp; fbbad[c0 + p] |= xp;
                                for (bi = 0; bi < 16; bi++) if (xp & (1u << bi)) bitc[c0 + p][bi]++;
                            }
                        if (ia.nv) ia_word(&ia, c0, w, g);
                    }
            }
            fb_restore(i0);
            if (!ia.nv && (msk[0] | msk[1] | msk[2] | msk[3])) ia_init(&ia, msk);
            else if (ia.nv) ia_report(&ia, 0);
        }
        if (what & MON_TEX) {
            r_reset_state();
            tex_cfg_mem(mb);
            for (k = 0; k < 4; k++, blk = (blk + 1) % (mb * 8)) {
                FxU32 base = (FxU32)blk << 17;
                g_mon_seed = mix32(seed ^ 0x7E000000UL);
                if (!tex_write_block(base, 0, 0, 256, 256, gen_mon, NULL)) { recover(); terr[0]++; now++; mtx++; break; }
                tex_render_block(base, SST_RGB565 | SST_TC_REPLACE | SST_TCA_REPLACE, 0, 0, 256, 256);
                read_block(0, 0, 256, 256, bl);
                for (x = 0; x < 256 * 256; x++) {
                    int sx = x & 255, ty = x >> 8;
                    FxU16 e = hash16(((base + ((FxU32)ty << 9) + ((FxU32)sx << 1)) >> 1) ^ g_mon_seed);
                    FxU16 d = (FxU16)((sim_tmu_pixel(bl[x]) ^ e) & ~fbbad[px_chip(0, sx, ty)]);
                    if (!d) continue;
                    terr[tex_bank(sx, ty)]++; tmsk[tex_bank(sx, ty)] |= d; now++; mtx++;
                }
                tn += 65536UL;
            }
        }
        if (what & MON_DRAW) {
            /* always the same texture, the sweep above has overwritten it (64 rows:
               the picture uses 48 and the one the extra edge pixels come from) */
            g_mon_seed = 0x5A5A1234UL;
            tex_cfg_mem(mb);
            tex_write_block(0, 0, 0, 256, 64, gen_mon, NULL);
            mon_picture(havepic ? pic : pic0);
            if (havepic) {
                unsigned long d = 0;
                for (x = 0; x < 256 * 128; x++)
                    if ((pic[x] ^ pic0[x]) & ~fbbad[px_chip(0, x & 255, x >> 8)]) d++;
                pics++;
                if (d) { badpics++; mpic++; now++; }
            }
            havepic = 1;
        }
        seed++; sweeps++;
        total += now;
        s = (long)((clock() - t0) / CLOCKS_PER_SEC);
        if (now && first < 0) first = s;
        if (beep && now) spk(1);

        sprintf(b, "  sweeps %lu   time %ld:%02ld%s   %d MHz   errors this sweep %lu      ", sweeps, s / 60, s % 60,
                seconds ? " (stops by itself)" : "", g_grxclk, now);
        con_text(0, 5, now ? A_FAIL : A_PASS, b);
        for (k = 0; k < 4; k++) {
            char m[24], mt[24];
            bits16(m, msk[k]); bits16(mt, tmsk[k]);
            sprintf(b, "  %-10s front %8lu  back %8lu errors  bits %s   ", fb_name(k), err[0][k], err[1][k], m);
            con_text(0, 7 + k, (err[0][k] | err[1][k]) ? A_FAIL : (what & MON_FB) ? A_NORM : A_DIM, b);
            sprintf(b, "  texture bank %d %-14.14s %8lu errors    bits %s   ", k,
                    txchip_sure(k) ? txchip(k) : "", terr[k], mt);
            con_text(0, 12 + k, terr[k] ? A_FAIL : (what & MON_TEX) ? A_NORM : A_DIM, b);
        }
        con_text(56, 11, A_DIM, "RRRRR GGGGGG BBBBB");
        sprintf(b, "  texels checked %lu MB    pictures %lu, different from the first %lu      ",
                tn >> 19, pics, badpics);
        con_text(0, 16, badpics ? A_FAIL : A_NORM, b);
        if (first >= 0) sprintf(b, "  first error after %ld:%02ld          ", first / 60, first % 60);
        else strcpy(b, "  no error so far          ");
        con_text(0, 17, first >= 0 ? A_WARN : A_PASS, b);
        if (ia.nv && R.ia_n) {
            int a = R.ia_v[0] >> 4, bt = R.ia_v[0] & 15;
            if (R.ia_p[0] >= 0)
                sprintf(b, "  FB-%c bit %d wrong %4.1f%% if FB-%c bit %d differs, %4.1f%% if equal  ", 'A' + a, bt,
                        R.ia_rd[0] * 100, 'A' + (R.ia_p[0] >> 4), R.ia_p[0] & 15, R.ia_rs[0] * 100);
            else if (R.ia_line[0] == LINE_OPEN)
                sprintf(b, "  FB-%c bit %d carries no data (reads 1 in %.0f%%, whatever was written)  ", 'A' + a, bt,
                        R.ia_r0[0] * 100);
            else
                sprintf(b, "  FB-%c bit %d wrong %4.1f%% (0 written) / %4.1f%% (1 written)      ", 'A' + a, bt,
                        R.ia_r0[0] * 100, R.ia_r1[0] * 100);
            con_text(0, 18, A_WARN, b);
        }
        {
            int bi, line = 18;
            for (bi = 15; bi >= 0 && line < con_rows() - 2; bi--) {
                if (!(bitc[0][bi] | bitc[1][bi] | bitc[2][bi] | bitc[3][bi])) continue;
                sprintf(b, "    bit %2d:  FB-A %lu  FB-B %lu  FB-C %lu  FB-D %lu      ",
                        bi, bitc[0][bi], bitc[1][bi], bitc[2][bi], bitc[3][bi]);
                con_text(0, ++line, A_NORM, b);
            }
        }
        if (beep && now) { clock_t c = clock(); while (clock() - c < CLOCKS_PER_SEC / 10); spk(0); }
        /* one line per minute, so the log shows when it started */
        if (s / 60 != minute || (seconds && s >= seconds)) {
            if (logf) {
                fprintf(logf, "   %3ld min: %lu, %lu, %lu\n", minute + 1, mfb - last[0], mtx - last[1], mpic - last[2]);
                fflush(logf);
            }
            last[0] = mfb; last[1] = mtx; last[2] = mpic;
            minute = s / 60;
        }
        if (seconds && s >= seconds) stop = 1;
        if (kbhit()) {
            k = wait_key();
            if (k >= 'a' && k <= 'z') k -= 32;
            if (k == 27) stop = 1;
            else if (k == 'B') beep = !beep;
            else if (k == 'R') goto restart;
            else if (k == 'F') { what = MON_FB; goto restart; }
            else if (k == 'T') { what = MON_TEX; goto restart; }
            else if (k == 'A') { what = MON_FB | MON_TEX | MON_DRAW; goto restart; }
        }
    }
    spk(0);
    r_reset_state();
    if (logf) {
        fprintf(logf, "   %lu sweeps in %ld s, %lu MB of texels, %lu pictures: ", sweeps, s, tn >> 19, pics);
        if (first >= 0) fprintf(logf, "first error after %ld s\n", first); else fprintf(logf, "no error\n");
        for (k = 0; k < 4; k++)
            fprintf(logf, "   %s: front %lu, back %lu errors, bits %04x\n", fb_name(k),
                    err[0][k], err[1][k], msk[k]);
        for (k = 0; k < 4; k++) fprintf(logf, "   texture %s: %lu errors, bits %04x\n", tex_bank_name(k), terr[k], tmsk[k]);
        if (badpics) fprintf(logf, "   %lu of %lu pictures differ from the first one\n", badpics, pics);
        fflush(logf);
    }
    if (seconds) go_clock(16);
    R = keep;
    R.warm_s = s; R.warm_first = first; R.warm_fb = mfb; R.warm_tex = mtx; R.warm_pic = badpics;
    for (k = 0; k < 4; k++) { R.warm_te[k] = terr[k]; R.warm_tx[k] = tmsk[k]; }
    return total;
}

/* Single-bit toggle: only one data line of one frame buffer DRAM toggles */
void bit_toggle(int chip, int bit)
{
    FxU32 i0;
    unsigned long n = 0;
    char b[80];
    fb_prepare(&i0);
    lfb_mode_rw(0, 0);
    /* the rest stays 0: also the tiles of the other two chips */
    r_fill(0, 0, 800, 600, 0x000000, 0);
    lfb_mode_rw(0, 0);
    while (!kbhit()) {
        int x, y, tx;
        FxU32 w = (n & 1) ? 1UL << ((chip & 1) * 16 + bit) : 0;
        for (y = 0; y < 600; y += 2)
            for (tx = 0; tx < 768; tx += 64) {
                if ((px_chip(0, tx, y) ^ chip) & 2) continue;
                for (x = tx; x < tx + 64; x += 2) lfb_wr32(x, y, w);
            }
        n++;
        if ((n & 7) == 0) {
            sprintf(b, "toggles: %lu   ", n);
            con_text(0, con_rows() - 1, A_INFO, b);
        }
    }
    wait_key();
    fb_restore(i0);
}
