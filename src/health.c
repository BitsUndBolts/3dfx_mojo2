/*
 * MOJO2 - health estimate per part ("FBI 7%  TMU 96% ...")
 *
 * How it works
 * ------------
 * Every part starts with a prior chance of being the faulty one on a card
 * that is being diagnosed (something is wrong with it). Each finding of the
 * tests multiplies the odds of a part by a factor:
 *     > 1  the finding is more likely when this part is bad
 *     < 1  the finding is less likely when this part is bad
 * Health = 100% - P(faulty). Parts are scored independently, so a card can
 * have two bad parts (common on corroded cards).
 *
 * How to add a rule (new test, or what a repaired card taught us)
 * ----------------------------------------------------------------
 *     if (<condition on R>) ev(P_xxx, factor, "short reason, < 66 chars");
 * Factor scale: 1.5 weak hint, 3 clear, 6 strong, 15 near proof;
 * 0.6 / 0.3 / 0.15 / 0.07 the same strength in the other direction.
 * Count each fact once: when two tests show the same thing, give the second
 * a factor near 1, otherwise the estimate becomes overconfident.
 * The numbers are judgement, not statistics. When repaired cards report
 * back what was really broken, tune the factors here.
 */
#include "mojo2.h"

enum { P_FBI, P_TMU, P_FBDRAM, P_TXDRAM, P_FBBUS, P_TXBUS, P_PCIB, P_LINK, P_DAC, P_CLK, P_HOST, P_N };

static const char *pname[P_N] = {
    "FBI chip (500-0003)",
    "TMU chip (500-0004)",
    "Frame buffer DRAM chips",
    "Texture DRAM chips",
    "FB bus: FBI<->DRAM traces/vias/joints",
    "Texture bus: TMU<->DRAM traces/joints",
    "PCI fingers + traces to the FBI",
    "FBI<->TMU link (FT/TF traces, joints)",
    "RAMDAC + video output",
    "Clocks, power, decoupling",
    "The PC: PCI slot / chipset"
};
static const double prior[P_N] = { 0.10, 0.08, 0.10, 0.07, 0.10, 0.07, 0.08, 0.06, 0.06, 0.05, 0.03 };

#define MAXEV 16
typedef struct { double f; char t[72]; } Ev;
static Ev evs[P_N][MAXEV];
static int nev[P_N];
static double odds[P_N];
static int g_shared;              /* FBI, FB bus, FB DRAM: shares of the cause ranking */
static int g_tshared;             /* TMU, texture bus, texture DRAM: the same */

static void ev(int p, double f, const char *t)
{
    if (f == 1.0) return;
    odds[p] *= f;
    if (nev[p] < MAXEV) {
        evs[p][nev[p]].f = f;
        strncpy(evs[p][nev[p]].t, t, sizeof(evs[p][0].t) - 1);
        evs[p][nev[p]].t[sizeof(evs[p][0].t) - 1] = 0;
        nev[p]++;
    }
}

static double health(int p)
{
    double q = odds[p] / (1.0 + odds[p]);
    if (q < 0.01) q = 0.01;
    if (q > 0.99) q = 0.99;
    return 1.0 - q;
}

/* ---- facts derived from the results ---- */
static FxU16 fbm(int l) { return (FxU16)(R.fb_s0[l] | R.fb_s1[l] | R.fb_xor[l]); }
/* 2.10: texture per DRAM bank (s & 1, t & 1), not s mod 4 */
static FxU16 txm(int l) { return (FxU16)(R.tb_s0[l] | R.tb_s1[l] | R.tb_xor[l]); }

/* bits failing in exactly one chip / in the two chips of one half of the CPU
   word (FB-A + FB-C = even pixels, FB-B + FB-D = odd pixels) / in all */
static void chip_kinds(FxU16 (*m)(int), int *one, int *pair, int *all, int *other)
{
    int b, l;
    *one = *pair = *all = *other = 0;
    for (b = 0; b < 16; b++) {
        int s = 0, c = 0;
        for (l = 0; l < 4; l++) if ((m(l) >> b) & 1) { s |= 1 << l; c++; }
        if (!c) continue;
        if (c == 1) (*one)++;
        else if (s == 0x5 || s == 0xA) (*pair)++;
        else if (c == 4) (*all)++;
        else (*other)++;
    }
}

static int fb_alias(void) { return fb_alias_fault(); }

/* 2.17: (nearly) all frame buffer errors in ONE DRAM and in one buffer only.
   Front and back buffer use the same four chips and the same data lines, at
   other addresses: a part of that DRAM is bad, not its data line. */
int fb_part_of_chip(int *chip, int *buf)
{
    unsigned long tot = 0, best = 0;
    int b, c, k;
    if (!R.fbaddr.ran || R.fb_err < 32 || fb_alias()) return 0;
    for (b = 0; b < 2; b++)
        for (c = 0; c < 4; c++) {
            unsigned long s = 0;
            for (k = 0; k < 16; k++) s += R.fb_map[b][c][k];
            tot += s;
            if (s > best) { best = s; *chip = c; *buf = b; }
        }
    return tot && best >= tot / 20 * 19;
}

static int tx_alias(void)
{
    int b;
    for (b = 1; b < 22; b++) if (R.tx_alias[b] > 64) return 1;
    return 0;
}

/* the same (bit, partner bit) interference on two different DRAM chips:
   physically separate pins cannot fail identically -> cause is upstream */
static int same_pair_two_chips(void)
{
    int i, j;
    for (i = 0; i < R.ia_n; i++)
        for (j = i + 1; j < R.ia_n; j++) {
            int li = R.ia_v[i] >> 4, lj = R.ia_v[j] >> 4;
            if (R.ia_p[i] < 0 || R.ia_p[j] < 0 || li == lj) continue;
            if ((R.ia_v[i] & 15) == (R.ia_v[j] & 15) && (R.ia_p[i] & 15) == (R.ia_p[j] & 15) &&
                (R.ia_p[i] >> 4) - li == (R.ia_p[j] >> 4) - lj)
                return 1;
        }
    return 0;
}

/* a partner bit in the other chip of the word, and section 4b says that the
   fault is on the memory side (the two are also in one CPU write) */
static int partner_other_chip(void)
{
    int i;
    if (R.wpath.ran && R.wp_class != WPC_MEMSIDE_DRAM) return 0;
    for (i = 0; i < R.ia_n; i++)
        if (R.ia_p[i] >= 0 && (R.ia_p[i] >> 4) != (R.ia_v[i] >> 4)) return 1;
    return 0;
}

static int partner_same_chip(void)
{
    int i;
    for (i = 0; i < R.ia_n; i++)
        if (R.ia_p[i] >= 0 && (R.ia_p[i] >> 4) == (R.ia_v[i] >> 4)) return 1;
    return 0;
}

/* texture errors are exactly the CPU-word bits the frame buffer loses */
static int tex_same_cpu_bits(void)
{
    int l, any = 0;
    for (l = 0; l < 4; l++) {
        /* per frame buffer chip the texel is read back through */
        FxU16 t = (FxU16)(R.tx_s0[l] | R.tx_s1[l] | R.tx_xor[l]), f = fbm(l);
        if (t & ~f) return 0;
        any |= t;
    }
    return any != 0;
}

/* 4c value map: two failing bits on DIFFERENT chips with the same bit
   number and the same bit deciding whether they fail. Two separate nets
   (different DRAMs, FBI pins far apart) cannot fail with the same data
   signature by accident: the parts they share are the FBI and its supply.
   Up to 2.16 "two chips" meant two values of x mod 4, and x and x+2 are the
   same chip: one bad line looked like two and "proved" a bad FBI. */
int rv_same_signature(int *k1, int *k2)
{
    int i, j;
    /* a fault on the way in (a PCI line, the FBI's input) always hits two
       chips: every even or every odd pixel. That is no signature. */
    if (R.wpath.ran && R.wp_class != WPC_MEMSIDE_DRAM) return 0;
    for (i = 0; i < R.rv_n; i++)
        for (j = i + 1; j < R.rv_n; j++) {
            if (R.rv_kind[i] == RV_NONE || R.rv_kind[j] == RV_NONE) continue;
            if ((R.rv_vb[i] >> 4) == (R.rv_vb[j] >> 4)) continue;          /* same chip */
            if ((R.rv_vb[i] & 15) != (R.rv_vb[j] & 15)) continue;          /* other bit */
            if (R.rv_ib[i][0] != R.rv_ib[j][0]) continue;                   /* other decider */
            if (R.rv_inf[i][0] < 0.2 || R.rv_inf[j][0] < 0.2) continue;     /* no real say */
            if (k1) *k1 = i;
            if (k2) *k2 = j;
            return 1;
        }
    return 0;
}

/* the bits that decide (value map) sit on neither neighbour pin of the
   failing line, at the FBI and at the DRAM: no bridge to a neighbour */
int rv_deciders_far(int k)
{
    int chip = R.rv_vb[k] >> 4, bit = R.rv_vb[k] & 15, i;
    int fp = fb_fbi_pin(chip, bit), dp = fb_dq_pin(chip, bit);
    for (i = 0; i < 3; i++) {
        int b = R.rv_ib[k][i];
        if (b < 0 || b > 15 || R.rv_inf[k][i] < 0.1) continue;
        if (abs(fb_fbi_pin(chip, b) - fp) <= 1 || abs(fb_dq_pin(chip, b) - dp) <= 1) return 0;
    }
    return 1;
}

static void collect(void)
{
    int i, one = 0, pair = 0, all = 0, other = 0;
    int fb_ran = R.fbdata.ran && R.fbaddr.ran;
    int fb_ok = fb_ran && R.fbdata.pass && R.fbaddr.pass && (!R.fbfull.ran || R.fbfull.pass);
    /* not with aliasing: it makes CPU data fail and FBI-drawn stripes pass by itself */
    int cpu_path = R.pt_ran && R.pt_e0 > 100 && R.pt_erd == 0 && !pt_ramp_major() && !fbi_drawn_fails_4b() &&
                   !fb_alias();
    int wait_helps = R.pt_ran && R.pt_e0 > 100 && R.pt_e1 * 5 < R.pt_e0;
    int fbi_drawn_bad = (R.pt_ran && R.pt_e0 > 100 && (pt_ramp_major() || R.pt_erd)) || fbi_drawn_fails_4b();
    int tx_ran = R.texdata.ran && R.texaddr.ran;
    int tx_ok = tx_ran && R.texdata.pass && R.texaddr.pass;
    int inside_fbi = R.wpath.ran && (R.wp_class == WPC_FIFO || R.wp_class == WPC_LFBPATH ||
                                     R.wp_class == WPC_PACK16 || R.wp_class == WPC_MEMSIDE_FBI);
    /* 4c: the data in memory is right, the error is made on the LFB read.
       Every memory finding read its data back through that path, so the
       memory-side evidence of sections 4/4b is not counted then. */
    int rd_path = rp_readpath();

    for (i = 0; i < P_N; i++) { odds[i] = prior[i] / (1.0 - prior[i]); nev[i] = 0; }

    /* ---- parts the owner already replaced (MOJO2.CFG REPLACED=) ---- */
    if (g_replaced & RP_FBDRAM) ev(P_FBDRAM, 0.1, "replaced with new chips (MOJO2.CFG)");
    if (g_replaced & RP_TXDRAM) ev(P_TXDRAM, 0.1, "replaced with new chips (MOJO2.CFG)");
    if (g_replaced & RP_FBI) ev(P_FBI, 0.1, "replaced (MOJO2.CFG)");
    if (g_replaced & RP_TMU) ev(P_TMU, 0.1, "replaced (MOJO2.CFG)");
    if (g_replaced & RP_DAC) ev(P_DAC, 0.1, "replaced (MOJO2.CFG)");
    if ((g_replaced & RP_FBDRAM) && R.wpath.ran && R.wp_class == WPC_MEMSIDE_DRAM && !rd_path) {
        ev(P_FBI, 3, "memory-side fault unchanged after new DRAMs");
        ev(P_FBBUS, 1.5, "memory-side fault unchanged after new DRAMs");
    }

    /* ---- joints already redone, bench observations (MOJO2.CFG) ---- */
    if (g_reworked & RW_FBIPINS) ev(P_FBBUS, 0.6, "FBI pins already reflowed (MOJO2.CFG)");
    if (g_reworked & RW_FBDRAMPINS) ev(P_FBBUS, 0.7, "FB DRAM pins already resoldered (MOJO2.CFG)");
    if (g_reworked & RW_TMUPINS) { ev(P_TXBUS, 0.6, "TMU pins already reflowed (MOJO2.CFG)");
                                   ev(P_LINK, 0.7, "TMU pins already reflowed (MOJO2.CFG)"); }
    if (g_reworked & RW_TXDRAMPINS) ev(P_TXBUS, 0.7, "TEX DRAM pins already resoldered (MOJO2.CFG)");
    if (g_cold && ((fb_ran && !fb_ok) || (tx_ran && !tx_ok))) {
        if (g_cold == COLD_NOCHANGE) {
            /* cracked joints, vias and leaks through residue react to cold
               (and to the condensation); a damaged chip cell usually not */
            ev(P_FBBUS, 0.6, "freeze spray changes nothing: no cracked joint/via/leak");
            ev(P_TXBUS, 0.7, "freeze spray changes nothing");
            ev(P_LINK, 0.8, "freeze spray changes nothing");
        } else {
            ev(P_FBBUS, 2, "errors change with freeze spray: joint, via or leak");
            ev(P_TXBUS, 1.5, "errors change with freeze spray");
            ev(P_LINK, 1.5, "errors change with freeze spray");
            ev(P_CLK, 1.3, "errors change with freeze spray (marginal timing?)");
        }
    }

    /* ---- PCI / system ---- */
    if (R.pci.ran && !R.pci.pass) {
        if (pci_bus < 0 && !R.pci_ndev) {
            /* MOJO2 could not read config space at all: nothing about the card */
        } else if (R.pci_nobar) {
            /* the card answers; the BIOS gave it no address (some do with PnP OS = Yes) */
            ev(P_HOST, 30, "the BIOS gave the card no memory address (BAR0 = 0)");
        } else if (pci_bus < 0 && R.pci_other_id && !R.pci_near_bits) {
            /* another 3dfx card (Voodoo2, Voodoo3 ...): nothing about a Voodoo1 */
        } else if (pci_bus < 0 && R.pci_near_bits) {
            ev(P_PCIB, 20, "Voodoo ID reads back with wrong bits (PCI AD line)");
            ev(P_FBI, 2, "ID with wrong bits (FBI AD pin, or the trace)");
        } else {
            ev(P_PCIB, 20, "card not usable on the PCI bus");
            ev(P_HOST, 4, "card not usable on the PCI bus");
            ev(P_FBI, 3, "card not usable on the PCI bus (FBI is the PCI chip)");
            if (pci_bus < 0)
                ev(P_CLK, 3, "card silent on PCI: 5V, PCI CLK or RST# at the FBI?");
        }
    }
    if (R.pci_status_after & 0x8000) {
        ev(P_PCIB, 4, "PCI parity errors during the tests");
        ev(P_HOST, 2, "PCI parity errors during the tests");
    }
    if (R.pcibus.ran) {
        if (R.pcibus.pass) {
            ev(P_PCIB, 0.35, "AD2-AD27 carry data both ways (3b register test)");
            ev(P_HOST, 0.5, "AD2-AD27 carry data both ways (3b register test)");
        } else if (R.pci_ka >= 0) {
            ev(P_PCIB, 10, "two AD lines bridged in the 3b register test");
            ev(P_HOST, 2, "AD lines wrong in the register test (try another slot)");
            ev(P_FBI, 2, "AD lines wrong in the register test (FBI input pins)");
        } else {
            ev(P_PCIB, 6, "AD lines wrong in the 3b register test");
            ev(P_HOST, 2, "AD lines wrong in the register test (try another slot)");
            ev(P_FBI, 2, "AD lines wrong in the register test (FBI input pins)");
        }
    }
    if (R.init.ran && !R.init.pass && !R.pci_nobar) {   /* no address: nothing to init */
        if (sst1HangCount) {
            ev(P_CLK, 6, "FBI never goes idle in 3dfx init");
            ev(P_FBI, 4, "FBI never goes idle in 3dfx init");
            ev(P_FBDRAM, 2, "FBI never goes idle (a DRAM may hold the bus)");
        }
        if (R.dac_type > 2) { ev(P_DAC, 10, "3dfx init cannot detect the RAMDAC"); ev(P_FBI, 1.5, "RAMDAC not detected"); }
        if (!sst1HangCount && R.dac_type <= 2) ev(P_FBI, 3, "3dfx init failed");
    }
    if (R.hung) {
        if ((R.hung_stat & (SST_FBI_BUSY | SST_TMU_BUSY)) == SST_TMU_BUSY) {
            ev(P_TMU, 4, "the TMU stays busy: the card hung during the tests");
            ev(P_LINK, 4, "the TMU stays busy: the card hung during the tests");
            ev(P_CLK, 3, "the TMU stays busy: the card hung during the tests");
        } else {
            ev(P_CLK, 6, "the FBI stays busy: the card hung during the tests");
            ev(P_FBI, 4, "the FBI stays busy: the card hung during the tests");
            ev(P_FBDRAM, 2, "the FBI stays busy (a DRAM may hold the bus)");
        }
    }
    if (R.dacbus.ran) {
        if (R.dacbus.pass) ev(P_DAC, 0.4, "DAC data bus D0-D7 OK both ways");
        else { ev(P_DAC, 6, "DAC data bus D0-D7 has wrong bits"); ev(P_FBI, 1.5, "DAC data bus wrong (FBI side pins)"); }
    }

    /* ---- frame buffer (section 4) ---- */
    if (fb_ok) {
        ev(P_FBDRAM, 0.1, "frame buffer: every data line and cell OK");
        ev(P_FBBUS, 0.15, "frame buffer: every data line and cell OK");
        ev(P_FBI, 0.6, "frame buffer works through the FBI");
    }
    /* 2.8: section 4d, every cell of the whole frame buffer */
    if (R.fbfull.ran && R.fbfull.pass && fb_ok)
        ev(P_FBDRAM, 0.7, "every cell of all the frame buffer memory OK (4d)");
    else if (R.fbfull.ran && !R.fbfull.pass && R.fbdata.pass && R.fbaddr.pass) {
        /* only memory beyond section 4's 1.83 MB fails */
        if (fm_aliasing()) {
            ev(P_FBBUS, 5, "memory beyond section 4 holds other cells' data: select/address");
            ev(P_FBDRAM, 1.5, "memory beyond section 4 aliases");
        } else {
            ev(P_FBDRAM, 4, "cells beyond section 4's area fail (4d)");
            ev(P_FBBUS, 2, "cells beyond section 4's area fail (4d)");
        }
        ev(P_PCIB, 0.3, "section 4 clean: PCI and write path work");
        ev(P_FBI, 0.6, "section 4 clean: the FBI handles the lower memory fine");
    }
    if (R.fb_sizing_mixed) {
        ev(P_FBBUS, 3, "3dfx sizing changes between tries: intermittent contact");
        ev(P_FBDRAM, 1.5, "3dfx sizing changes between tries");
    }
    if (fb_ran && !fb_ok) {
        chip_kinds(fbm, &one, &pair, &all, &other);
        if (fb_alias()) {
            ev(P_FBBUS, 6, "frame buffer cells alias: address line / RAS / CAS");
            ev(P_FBDRAM, 2, "frame buffer cells alias");
            ev(P_FBI, 2, "frame buffer cells alias (FBI address pins)");
        }
        if (fb_alias()) {
            /* every bit looks wrong when cells hold other cells' data: the
               chip pattern below says nothing more */
            one = pair = all = other = 0;
        }
        if (fb_part_of_chip(&i, &other)) {
            ev(P_FBDRAM, 8, "only a part of one DRAM fails, its other half is fine");
            ev(P_FBBUS, 0.5, "the same data line works in the other buffer");
            ev(P_FBI, 0.3, "the same data line works in the other buffer");
        } else if (one && !pair && !all && !cpu_path) {
            ev(P_FBDRAM, 5, "errors confined to single DRAM chips");
            ev(P_FBBUS, 5, "errors confined to single DRAM chips");
        }
        if (all >= 12) {
            /* (nearly) every bit in every chip: the whole bus, see WPC_WHOLEBUS */
            ev(P_CLK, 3, "nearly every bit fails in every chip: whole memory bus");
            ev(P_FBBUS, 2, "nearly every bit fails in every chip: whole memory bus");
            ev(P_FBI, 1.5, "nearly every bit fails in every chip (memory controller?)");
            if (R.fb_mb_3dfx == 4)
                ev(P_FBDRAM, 3, "4 MB board: a second DRAM bank may drive the bus");
            else
                ev(P_FBDRAM, 1.5, "nearly every bit fails (a DRAM driving the bus?)");
        } else if (all) {
            ev(P_FBI, 5, "the same bit fails in every chip: common path");
            ev(P_FBBUS, 1.5, "the same bit fails in every chip");
        }
        if (pair && !one && !(R.wpath.ran && R.wp_class == WPC_MEMSIDE_DRAM)) {
            ev(P_FBI, 2.5, "same bit in FB-A+C or FB-B+D = one bit of the CPU word");
            ev(P_PCIB, 2.5, "same bit in FB-A+C or FB-B+D = one bit of the CPU word");
            ev(P_FBDRAM, 0.4, "two chips fail identically: not one DRAM");
            ev(P_FBBUS, 0.5, "two chips fail identically: not one DQ line");
        }
    }
    if (rd_path) ;   /* explained by the read path (4c) */
    else if (same_pair_two_chips() && R.wpath.ran && R.wp_class == WPC_MEMSIDE_DRAM) {
        ev(P_FBI, 2, "same bit pair on 2+ chips, FBI-drawn too: FBI memory interface");
        ev(P_FBDRAM, 0.5, "same bit pair on 2+ separate chips");
    } else if (same_pair_two_chips()) {
        ev(P_FBI, 3, "same bit pair interferes on 2+ DRAM chips: cause upstream");
        ev(P_PCIB, 1.5, "same bit pair on 2+ chips: cause upstream");
        ev(P_FBDRAM, 0.3, "same bit pair on 2+ separate chips: not the DRAMs");
        ev(P_FBBUS, 0.4, "same bit pair on 2+ separate chips: not their pins");
    } else if (partner_other_chip()) {
        ev(P_FBBUS, 5, "a bit follows another chip's data: DQ lines leak");
        ev(P_FBDRAM, 1.5, "a bit follows another chip's data");
    } else if (partner_same_chip() && !cpu_path) {
        ev(P_FBBUS, 3, "two data lines of one chip interfere");
        ev(P_FBDRAM, 2, "two data lines of one chip interfere");
    }
    if (cpu_path) {
        ev(P_FBDRAM, 0.3, "FBI-drawn data reads back clean, CPU data does not");
        ev(P_FBBUS, 0.4, "FBI-drawn data reads back clean, CPU data does not");
        ev(P_FBI, 1.8, "CPU-written data fails, FBI-drawn data is clean");
        ev(P_PCIB, 1.8, "CPU-written data fails, FBI-drawn data is clean");
    }
    if (wait_helps) {
        ev(P_PCIB, 5, "an extra PCI write wait state removes the errors");
        ev(P_FBI, 1.5, "an extra PCI write wait state removes the errors");
        ev(P_HOST, 1.5, "an extra PCI write wait state removes the errors");
    }
    if (fbi_drawn_bad && !rd_path) {
        ev(P_FBBUS, 3, "FBI-drawn data fails too (exact check)");
        ev(P_FBDRAM, 2.5, "FBI-drawn data fails too (exact check)");
        ev(P_PCIB, 0.4, "FBI-drawn data fails too: not only the PCI side");
    }
    for (i = 0; i < R.ia_n; i++) {
        int g = R.ia_gate[i];
        if (g < 0 || (R.ia_g1[i] < 0.1 && R.ia_g0[i] < 0.1)) continue;
        if (g >= 64 && g < 96) {
            ev(P_PCIB, 1.5, "a failing bit depends on the previous write's data");
            ev(P_FBI, 1.5, "a failing bit depends on the previous write's data");
        } else if (g >= 96) ev(P_FBBUS, 2, "a failing bit depends on the address");
        else if (g < 32) ev(P_FBI, 1.5, "a third line of the same CPU write takes part");
        else ev(P_FBBUS, 1.5, "a failing bit depends on the word before or after it");
        break;
    }

    /* same failing bit, same deciding bits, on two separate chips (4c). A hint,
       not a proof: no repaired card has confirmed it yet (2.17: factor 6 -> 3) */
    if (!rd_path && rv_same_signature(&i, 0)) {
        ev(P_FBI, 3, "same bit fails alike on 2 chips (same deciding bit)");
        ev(P_FBBUS, 0.5, "two separate nets fail with the same data signature");
        ev(P_FBDRAM, 0.5, "two separate chips fail with the same data signature");
        if (rv_deciders_far(i)) ev(P_FBBUS, 0.7, "deciding bits are not neighbour pins: no bridge");
    }

    /* ---- write path map (section 4b) ---- */
    if (R.wpath.ran) {
        int b3 = R.pcibus.ran && R.pcibus.pass;
        switch (R.wp_class) {
        case WPC_PCI:
            ev(P_PCIB, 6, "failing AD line fails the register test too");
            ev(P_HOST, 2, "failing AD line fails the register test too");
            if (R.pci_ka >= 0) ev(P_FBI, 0.4, "a bridge between two AD lines is usually copper");
            break;
        case WPC_FIFO:
            ev(P_FBI, 6, "error follows the AD line in all formats + FIFO registers");
            ev(P_PCIB, b3 ? 0.5 : 1.5, b3 ? "but init-register writes on that line pass"
                                          : "error follows the AD line (4b)");
            ev(P_FBDRAM, 0.2, "error follows the AD line, not a memory bit");
            ev(P_FBBUS, 0.3, "error follows the AD line, not a memory bit");
            break;
        case WPC_LFBPATH:
            ev(P_FBI, b3 ? 5 : 2.5, "error follows the AD line in every pixel format");
            ev(P_PCIB, b3 ? 0.5 : 2, b3 ? "register writes on that line pass (3b, 4b)"
                                        : "error follows the AD line (4b)");
            ev(P_FBDRAM, 0.2, "error follows the AD line, not a memory bit");
            ev(P_FBBUS, 0.3, "error follows the AD line, not a memory bit");
            break;
        case WPC_PACK16:
            ev(P_FBI, 10, "error only in 16-bit pixel-pair writes (4b)");
            ev(P_PCIB, 0.2, "32-bit pixel writes carry the same line fine");
            ev(P_HOST, 0.5, "32-bit pixel writes carry the same line fine");
            ev(P_FBDRAM, 0.2, "32-bit pixel writes store the same bit fine");
            ev(P_FBBUS, 0.2, "32-bit pixel writes store the same bit fine");
            break;
        case WPC_MEMSIDE_DRAM:
            if (rd_path) break;
            ev(P_FBDRAM, 4, "error stays on the memory bit in every pixel format");
            ev(P_FBBUS, 4, "error stays on the memory bit in every pixel format");
            ev(P_PCIB, 0.2, "error does not follow the AD line");
            ev(P_HOST, 0.3, "error does not follow the AD line");
            if (pair || all) ev(P_FBI, 1.5, "same memory bit on several chips: FBI memory pins?");
            /* one chip only does not clear the FBI: it has a pin of its own for
               every line. The Monster 3D's bad FBI looked exactly like that. */
            else ev(P_FBI, 1.2, "one line of one chip: the FBI's own pin for it can be bad too");
            break;
        case WPC_WHOLEBUS:
            ev(P_PCIB, 0.4, "every memory bit fails, also for FBI-drawn data");
            ev(P_HOST, 0.5, "every memory bit fails, also for FBI-drawn data");
            if (R.fb_mb_3dfx == 4 && !g_fb_banked)
                ev(P_CLK, 0.7, "4 MB board tested without DRAM banking (/NOBANK)");
            break;
        case WPC_MEMSIDE_FBI:
            ev(P_FBI, 4, "memory-side error only for CPU data (FBI write stage)");
            ev(P_PCIB, 0.3, "error does not follow the AD line");
            ev(P_FBDRAM, 0.5, "FBI-drawn data on the same bits is clean");
            break;
        default:
            break;
        }
        if (R.wpath.pass) {
            ev(P_FBI, 0.6, "every write path delivers data unchanged (4b)");
            ev(P_PCIB, 0.5, "every write path delivers data unchanged (4b)");
        }
        if (R.gb_e && !R.gb_chipspec && R.gb_bands_bad >= 4 && R.wp_class != WPC_WHOLEBUS)
            ev(P_FBI, 3, "FBI-drawn bands wrong as a whole (iterators / registers)");
        if (R.gb_n && !R.gb_e && !R.wpath.pass && R.wp_class != WPC_MEMSIDE_DRAM) {
            ev(P_FBDRAM, 0.5, "FBI-drawn bands (chips differ) read back exactly");
            ev(P_FBBUS, 0.6, "FBI-drawn bands (chips differ) read back exactly");
        }
    }

    /* ---- read path (section 4c) ---- */
    if (R.rpath.ran) {
        int b3 = R.pcibus.ran && R.pcibus.pass;
        switch (R.rp_class) {
        case RPC_READPATH:
            ev(P_FBI, b3 ? 15 : 3, "error follows the AD line on READS, memory data right (4c)");
            if (b3) ev(P_PCIB, 0.4, "register reads on that AD line pass (3b)");
            else ev(P_PCIB, 3, "error follows the AD line on reads, 3b fails too");
            ev(P_FBDRAM, 0.1, "read swap: the stored data is right (4c)");
            ev(P_FBBUS, 0.15, "read swap: the stored data is right (4c)");
            ev(P_HOST, 1.5, "LFB reads fail on one AD line (another PC?)");
            break;
        case RPC_MEM_READ:
            ev(P_FBBUS, 1.5, "stored value right, misread on the DQ line (4c)");
            if (g_replaced & RP_FBDRAM) ev(P_FBI, 2, "new DRAMs, value still misread: FBI memory input");
            else ev(P_FBDRAM, 1.5, "stored value right, misread (DRAM output?)");
            ev(P_PCIB, 0.5, "read swap: the error stays on the memory bit (4c)");
            break;
        case RPC_MEM_STORED:
            /* only says the READ is fine; where it is stored wrong is 4b's job */
            if (!R.wpath.ran || R.wp_class == WPC_MEMSIDE_DRAM || R.wp_class == WPC_MEMSIDE_FBI) {
                ev(P_FBBUS, 1.3, "value stored wrong, read path fine (4c)");
                if (g_replaced & RP_FBDRAM) ev(P_FBI, 1.5, "new DRAMs, still stored wrong: FBI memory output");
            }
            break;
        case RPC_MEM_MIXED:
            ev(P_FBBUS, 1.5, "DQ line wrong in both directions (4c)");
            ev(P_PCIB, 0.5, "read swap: the error stays on the memory bit (4c)");
            break;
        default:
            break;
        }
        if (R.rpath.pass && R.rp_rd_e[0] == 0) ev(P_FBI, 0.8, "LFB reads exact, also through the read swap (4c)");
    }

    /* ---- FBI rendering (section 5) ---- */
    if (R.fbirender.ran) {
        int explained = !fb_ok || (R.wpath.ran && R.ff_e);
        if (R.fbi_wrong && !explained) ev(P_FBI, 4, "FBI draws wrong colours although memory works");
        if (R.dither_dup && !explained && !R.fbi_wrong) ev(P_FBI, 2, "dither table not unique, memory fine");
        if (R.fbirender.pass) ev(P_FBI, 0.7, "fills, triangles, Gouraud, dither table correct");
    }

    /* ---- TMU and link (sections 6, 8, 9) ---- */
    if (R.tmuresp.ran) {
        if (!R.tmuresp.pass) {
            ev(P_TMU, 4, "TMU does not deliver pixels");
            ev(P_LINK, 3, "TMU does not deliver pixels (FT bus / handshake)");
            ev(P_CLK, 2, "TMU does not deliver pixels (TMU clock)");
        } else if (R.tmuconst.pass && R.tmucfg.pass) {
            ev(P_TMU, 0.3, "TMU answers; constants and config readback correct");
            ev(P_LINK, 0.3, "TMU constants and config readback correct");
        }
        if (R.tmuresp.pass && !R.tmuconst.pass) {
            int l, expl = 0;
            for (l = 0; l < 4; l++) if ((R.const_wrong & ~fbm(l)) == 0 && fbm(l)) expl = 1;
            if (!expl) { ev(P_LINK, 5, "TMU constants arrive with wrong bits"); ev(P_TMU, 2, "TMU constants wrong"); }
        }
        if (R.tmuresp.pass && R.tmuconst.pass && !R.tmucfg.pass && !R.dither_dup) {
            if (R.cfg_ok_runs) { ev(P_LINK, 3, "config readback unstable"); ev(P_CLK, 1.5, "config readback unstable"); }
            else { ev(P_TMU, 2, "config never decodes, constants pass"); ev(P_LINK, 2, "config never decodes"); }
        }
    }
    if (R.tf.ran) {
        if (R.tf.pass) { ev(P_LINK, 0.5, "TF bus 8-bit colour + alpha correct"); ev(P_TMU, 0.8, "TF bus correct"); }
        else if (cpu_path || inside_fbi || (R.wpath.ran && R.wp_class == WPC_PCI))
            ev(P_LINK, 1.2, "TF test fails, but its texels pass the broken CPU write path");
        else if (tx_ran && !tx_ok)
            ev(P_LINK, 1.2, "TF test fails, but it stores its texels in faulty texture RAM");
        else { ev(P_LINK, 4, "TF bus 8-bit path has errors"); ev(P_TMU, 1.5, "TF bus 8-bit path has errors"); }
    }
    if (R.ftsweep.ran && R.ftsweep.pass) {
        int b, nf = 0, nt = 0;
        for (b = 0; b < 16; b++) { nf += (R.ft_ok_mask >> b) & 1; nt += (R.tf_ok_mask >> b) & 1; }
        if (nf < 4 || nt < 4) { ev(P_LINK, 2, "narrow FT/TF delay window"); ev(P_CLK, 1.5, "narrow FT/TF delay window"); }
    }

    /* ---- texture memory (section 7) ---- */
    if (tx_ran) {
        FxU16 bits;
        int hi;
        if (tex_slow_line(&i, &bits)) {
            ev(P_TXDRAM, 8, "one line of one chip fails at 50 MHz, works at 16");
            ev(P_TXBUS, 8, "one line of one chip fails at 50 MHz, works at 16");
        } else if (tex_slow_cas(&i, &hi)) {
            ev(P_TXDRAM, 8, "one byte fails at 50 MHz, works at 16: a slow CAS line");
            ev(P_TXBUS, 8, "one byte fails at 50 MHz, works at 16: a slow CAS line");
            ev(P_TMU, 2, "one byte fails at 50 MHz, works at 16: a slow CAS line");
        } else if (tx_ok) {
            ev(P_TXDRAM, 0.1, "texture memory: every texel OK");
            ev(P_TXBUS, 0.15, "texture memory: every texel OK");
            ev(P_TMU, 0.6, "texture memory works through the TMU");
        } else if (fb_ran && !fb_ok && fb_wholebus() && !(R.texgood.ran && !R.texgood.pass)) {
            /* every texel comes back through a frame buffer that fails on
               every bit: the texture results say nothing either way */
            ev(P_TXDRAM, 0.7, "texture read back through a fully failing frame buffer");
            ev(P_TXBUS, 0.7, "texture read back through a fully failing frame buffer");
            ev(P_TMU, 0.7, "texture read back through a fully failing frame buffer");
        } else if (R.texgood.ran && R.texgood.pass) {
            int l, un = 0;
            for (l = 0; l < 4; l++) un |= R.txg_unver[l];
            ev(P_TXDRAM, un ? 0.15 : 0.1, "texture clean when read through good FB bits");
            ev(P_TXBUS, un ? 0.2 : 0.15, "texture clean when read through good FB bits");
            ev(P_TMU, 0.6, "texture memory works through the TMU (good FB bits)");
        } else if (R.texgood.ran && !R.texgood.pass) {
            ev(P_TXDRAM, 3, "texels wrong even on good frame buffer bits");
            ev(P_TXBUS, 3, "texels wrong even on good frame buffer bits");
            ev(P_TMU, 1.5, "texels wrong even on good frame buffer bits");
        } else if (R.ts_ran && R.ts_side == TS_SCREEN) {
            ev(P_TXDRAM, 0.2, "texture errors stay in one frame buffer chip");
            ev(P_TXBUS, 0.2, "texture errors stay in one frame buffer chip");
            ev(P_TMU, 0.4, "texture errors stay in one frame buffer chip");
        } else if (tex_same_cpu_bits() && (cpu_path || inside_fbi || R.wp_class == WPC_PCI)) {
            ev(P_TXDRAM, 0.3, "texture loses the same CPU-word bit as the frame buffer");
            ev(P_TXBUS, 0.3, "texture loses the same CPU-word bit as the frame buffer");
            ev(P_TMU, 0.5, "texture loses the same CPU-word bit as the frame buffer");
        } else {
            chip_kinds(txm, &one, &pair, &all, &other);
            if (tx_alias()) {
                ev(P_TXBUS, 5, "texture cells alias: address line");
                ev(P_TMU, 2, "texture cells alias");
                ev(P_TXDRAM, 2, "texture cells alias");
            } else if (R.tsh_n && R.tsh_pbank[0] == R.tsh_bank[0]) {
                ev(P_TXBUS, 8, "two data pins of one texture DRAM shorted");
                ev(P_TXDRAM, 3, "two data pins of one texture DRAM shorted");
                ev(P_TMU, 0.5, "the fault sits in one texture DRAM bank only");
                ev(P_LINK, 0.5, "the fault sits in one texture DRAM bank only");
            } else if (R.tsh_n) {
                ev(P_TXBUS, 8, "data lines of two texture DRAMs shorted");
                ev(P_TMU, 1.5, "data lines of two texture DRAMs shorted");
            } else if (one && !pair && !all) {
                /* one chip or one of its lines, whether or not the short shift
                   test catches it: on a card with a fault that came and went it
                   did not, and both parts were "probably OK" (2.18: 4 -> 8,
                   shift test 3 -> 1.5, together the same as before) */
                ev(P_TXDRAM, 8, "texels wrong in single DRAM banks");
                ev(P_TXBUS, 8, "texels wrong in single DRAM banks");
                if (R.ts_ran && R.ts_side == TS_TEXEL) {
                    ev(P_TXDRAM, 1.5, "shift test: the errors move with the texels");
                    ev(P_TXBUS, 1.5, "shift test: the errors move with the texels");
                    ev(P_TMU, 0.7, "errors in one texture DRAM bank only");
                }
            } else if (all) {
                ev(P_TMU, 3, "the same texel bit fails in every bank");
                ev(P_LINK, 3, "the same texel bit fails in every bank (FT/TF)");
            } else if (pair) {
                ev(P_FBI, 2, "texel bit wrong for every s-even / s-odd texel (32-bit write)");
                ev(P_PCIB, 1.5, "texel bit wrong for every s-even / s-odd texel (32-bit write)");
            } else {
                ev(P_TXDRAM, 2, "texture data errors in several banks");
                ev(P_TXBUS, 2, "texture data errors in several banks");
            }
        }
    }

    /* ---- clocks (section 10) ---- */
    if (R.clk.ran && R.clk_n > 1) {
        if (R.clk.pass && !R.clk_warn) ev(P_CLK, 0.4, "clean from 16 to 55 MHz, delays with margin");
        else if (R.clk.pass) ev(P_CLK, 0.8, "50 MHz fine; some other clocks lack FT/TF margin");
        else if (R.clk_kind == CLK_DELAY) {
            ev(P_LINK, 3, "fails only with some FT/TF delays: link timing margin");
            ev(P_TMU, 1.3, "fails only with some FT/TF delays");
            ev(P_CLK, 1.5, "fails only with some FT/TF delays (TMU clock quality?)");
        } else if (R.clk_kind == CLK_FBMEM) {
            ev(P_FBDRAM, 2.5, "frame buffer fails only at higher clocks");
            ev(P_FBBUS, 2, "frame buffer fails only at higher clocks");
            ev(P_CLK, 1.5, "frame buffer fails only at higher clocks");
        } else if (R.clk_kind == CLK_SPEED || R.clk_kind == CLK_MIXED) {
            ev(P_CLK, 4, "works at 16 MHz, fails at higher clocks");
            ev(P_FBBUS, 1.3, "fails only at higher clocks (marginal joint?)");
            ev(P_LINK, 1.5, "fails only at higher clocks");
        }
    }

    /* 2.18: one fault on a data line between FBI and DRAM. The findings above
       fit all three parts alike, so counting them per part made the board look
       worse with every one of them. Take the shares of the cause ranking. */
    g_shared = g_tshared = 0;
    if (!R.hung) {
        double sf, sb, sd;
        if (fb_line_shares(&sf, &sb, &sd)) {
            odds[P_FBI] = sf / (1.0 - sf + 0.001);
            odds[P_FBBUS] = sb / (1.0 - sb + 0.001);
            odds[P_FBDRAM] = sd / (1.0 - sd + 0.001);
            g_shared = 1;
        }
        /* the same for a fault in one texture DRAM */
        if (tex_chip_shares(&sb, &sd, &sf)) {
            odds[P_TXBUS] = sb / (1.0 - sb + 0.001);
            odds[P_TXDRAM] = sd / (1.0 - sd + 0.001);
            odds[P_TMU] = sf / (1.0 - sf + 0.001);
            g_tshared = 1;
        }
    }
}

/* 2.9c: a part no finding speaks to was not tested: show "--", not its prior */
static const char *pct(char *b, int p)
{
    if (!nev[p]) return "--";
    sprintf(b, "%.0f%%", health(p) * 100);
    return b;
}

/* part i for MOJO2.RES: a short key and its health in percent */
int health_part(int i, char *key, char *val)
{
    static const char *k[P_N] = { "FBI", "TMU", "FB_DRAM", "TEX_DRAM", "FB_BUS", "TEX_BUS", "PCI", "FBI_TMU_LINK",
                                  "RAMDAC", "CLOCK_POWER", "PC" };
    if (i < 0 || i >= P_N) return 0;
    strcpy(key, k[i]);
    pct(val, i);
    if (nev[i]) val[strlen(val) - 1] = 0;           /* without the % sign */
    else strcpy(val, "NOT_TESTED");
    return 1;
}

/* sort key: untested parts go last */
static double hkey(int p) { return nev[p] ? health(p) : 2.0; }

static int any_evidence(void)
{
    int p;
    for (p = 0; p < P_N; p++) if (nev[p]) return 1;
    return 0;
}

static void headline(void)
{
    static const int bp[4] = { P_PCIB, P_FBBUS, P_TXBUS, P_LINK };
    char b[6][8], hbs[8];
    double hb = 2.0;
    int i;
    for (i = 0; i < 4; i++)
        if (nev[bp[i]] && health(bp[i]) < hb) hb = health(bp[i]);
    if (hb > 1.0) strcpy(hbs, "--");
    else sprintf(hbs, "%.0f%%", hb * 100);
    outa(A_TITLE, "  FBI %s   TMU %s   FB DRAM %s   TEX DRAM %s   board %s   RAMDAC %s\n",
         pct(b[0], P_FBI), pct(b[1], P_TMU), pct(b[2], P_FBDRAM), pct(b[3], P_TXDRAM),
         hbs, pct(b[5], P_DAC));
}

/* for the RESULT page: headline + the weakest parts (needs health_report first) */
void health_summary(void)
{
    int i, j, order[P_N], k = 0;
    headline();
    for (i = 0; i < P_N; i++) order[i] = i;
    for (i = 0; i < P_N; i++)
        for (j = i + 1; j < P_N; j++)
            if (hkey(order[j]) < hkey(order[i])) { int t = order[i]; order[i] = order[j]; order[j] = t; }
    if (!any_evidence()) { out("  Nothing on the card could be tested: no health estimate.\n"); return; }
    for (i = 0; i < P_N && k < 3; i++) {
        double h = health(order[i]);
        if (h >= 0.9) break;
        if (!nev[order[i]]) continue;              /* not tested */
        outa(h < 0.4 ? A_FAIL : h < 0.75 ? A_WARN : A_NORM, "  %s %-40s %3.0f%%  %s\n", k ? "        " : "Weakest:",
             pname[order[i]], h * 100, h < 0.4 ? "SUSPECT" : h < 0.75 ? "check" : "probably OK");
        k++;
    }
    if (!k && tests_failed())
        out("  No part stands out, but tests failed: go by the findings below.\n");
    else if (!k) out("  Every part 90%% or better.\n");
}

static void bar(char *o, double h)
{
    int i, n = (int)(h * 10.0 + 0.5);
    o[0] = '[';
    for (i = 0; i < 10; i++) o[i + 1] = (char)(i < n ? '#' : '.');
    o[11] = ']'; o[12] = 0;
}

void health_report(void)
{
    int order[P_N], i, j, p;
    collect();
    for (i = 0; i < P_N; i++) order[i] = i;
    for (i = 0; i < P_N; i++)
        for (j = i + 1; j < P_N; j++)
            if (hkey(order[j]) < hkey(order[i])) { int t = order[i]; order[i] = order[j]; order[j] = t; }
    hr("HEALTH ESTIMATE  (per part, from all findings)");
    headline();
    out("  (board = the weakest of PCI traces, FB bus, texture bus, FBI<->TMU link)\n\n");
    for (i = 0; i < P_N; i++) {
        double h;
        char b[16];
        int k, shown, idx[MAXEV];
        p = order[i];
        h = health(p);
        bar(b, h);
        if (!nev[p]) {                              /* 2.9c: nothing tested it */
            outa(A_DIM, "  %-40s [    --    ]        not tested\n", pname[p]);
            continue;
        }
        outa(h < 0.4 ? A_FAIL : h < 0.75 ? A_WARN : A_NORM, "  %-40s %s %3.0f%%  %s\n", pname[p], b, h * 100,
             h < 0.4 ? "SUSPECT" : h < 0.75 ? "check" : "probably OK");
        /* strongest reasons first: by |log factor| */
        for (k = 0; k < nev[p]; k++) idx[k] = k;
        for (k = 0; k < nev[p]; k++)
            for (j = k + 1; j < nev[p]; j++) {
                double a = evs[p][idx[k]].f, c = evs[p][idx[j]].f;
                if ((c > 1 ? c : 1 / c) > (a > 1 ? a : 1 / a)) { int t = idx[k]; idx[k] = idx[j]; idx[j] = t; }
            }
        shown = h < 0.75 ? 4 : h < 0.9 ? 2 : 1;
        if ((g_shared && (p == P_FBI || p == P_FBBUS || p == P_FBDRAM)) ||
            (g_tshared && (p == P_TMU || p == P_TXBUS || p == P_TXDRAM)))
            out("      its share of MOST LIKELY CAUSE below: %.0f%%\n", 100 - h * 100);
        for (k = 0; k < nev[p] && k < shown; k++) {
            double f = evs[p][idx[k]].f;
            if (f >= 1) out("      x%-4.1f %s\n", f, evs[p][idx[k]].t);
            else out("      /%-4.1f %s\n", 1.0 / f, evs[p][idx[k]].t);
        }
    }
    outa(A_DIM, "  xN = finding makes a fault there N times more likely, /N = N times less.\n"
                "  Rule of thumb from the patterns (src/health.c), not repair statistics.\n");
}
