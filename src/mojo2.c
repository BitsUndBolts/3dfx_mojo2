/*
 * MOJO2 - Voodoo Graphics (SST-1) diagnostics
 * main program: menu, verdict, visual test patterns, scope loops
 *
 * Built on 3dfx's sst1init code (open source, 3DFX GLIDE Source Code
 * General Public License).
 */
#include "mojo2.h"
#include <signal.h>

Opts opt;

/* ===================================================================== */
static const char *st(TR *t)
{
    if (!t->ran) return "  --  ";
    return t->pass ? " PASS " : " FAIL ";
}

static void sumline(const char *name, TR *t)
{
    out("  %-44s", name);
    if (!t->ran) outa(A_DIM, "[  --  ]\n");
    else outa(t->pass ? A_PASS : A_FAIL, "[%s]\n", st(t));
}

/* ---- short copies of the findings for the one-page RESULT ---- */
static char g_dsum[8][200];
static int g_dn = 0;
static char g_rk[2][120];
static int g_rkp[2], g_rkn = 0;
static const char *g_rk_none = "";

/* collapse a multi-line text into one line, at most 'max' characters */
static void squeeze(char *o, const char *s, int max)
{
    int k = 0, sp = 0;
    for (; *s && k < max - 4; s++) {
        if (*s == '\n' || *s == ' ') { sp = 1; continue; }
        if (sp && k) o[k++] = ' ';
        sp = 0;
        o[k++] = *s;
    }
    o[k] = 0;
    if (*s) {   /* cut at the last space and mark it */
        while (k > 0 && o[k - 1] != ' ') k--;
        strcpy(o + (k ? k - 1 : 0), " ...");
    }
}

/* one numbered DIAGNOSIS finding: printed in full, kept short for RESULT */
static void diag_item(int *n, const char *fmt, ...)
{
    static char buf[2048];
    char *p, *q;
    va_list ap;
    va_start(ap, fmt); vsnprintf(buf, sizeof(buf), fmt, ap); va_end(ap);
    (*n)++;
    outa(A_WARN, "  %d) ", *n);
    for (p = buf; *p; p = q) {           /* out() takes ~1 KB: line by line */
        char c;
        q = strchr(p, '\n');
        q = q ? q + 1 : p + strlen(p);
        c = *q; *q = 0; out("%s", p); *q = c;
    }
    if (g_dn < 8) squeeze(g_dsum[g_dn++], buf, 140);
}

/* 2.14: when a bad joint between FBI and TMU is likely: which pins to reflow.
   Not again when the owner already did it (menu C) - then what is left. */
static void link_reflow(void)
{
    if (g_reworked & RW_TMUPINS)
        out("     The TMU pins were already reflowed (MOJO2.CFG). Left: the FBI side of\n"
            "     these lines (FBI pins 131-179), broken traces, then the TMU itself\n"
            "     (swap from a donor).\n");
    else
        out("     A bad solder joint is likely here: reflow the TMU pins to the FBI (TMU\n"
            "     pins 2-50) with fresh flux and run the test again. No change: the same\n"
            "     for the FBI side (FBI pins 131-179).\n");
}

/* the same for data lines of one texture DRAM; bits = the wrong ones */
static void tex_reflow(int bank, FxU16 bits)
{
    int b, n = 0;
    out("     Pins of the wrong bits:\n");
    for (b = 0; b < 16; b++)
        if (bits & (1u << b)) {
            if (++n > 4) { out("       ... (all 16 bits: NETLIST.TXT, TEX_DATA)\n"); break; }
            out("       I/O%d: %s pin %d, TMU pin %s\n", tex_io(bank, b), txchip(bank),
                tex_dq_pin(bank, b), tex_tmu_pins(bank, b, b));
        }
    if (!(g_reworked & RW_TXDRAMPINS))
        out("     Order of work: reflow these memory chip pins with fresh flux and run the\n"
            "     test again. No change: measure each line from the chip to the TMU.\n");
    else if (!(g_reworked & RW_TMUPINS))
        out("     The memory chip pins were already reflowed (MOJO2.CFG). Next: measure\n"
            "     each line from the chip to the TMU, then reflow these TMU pins.\n");
    else
        out("     Memory chip and TMU pins were already reflowed (MOJO2.CFG). Left: a\n"
            "     broken trace or via%s.\n",
            (g_replaced & RP_TXDRAM) ? ", or the TMU itself" : ", or the memory chip itself (replace it)");
}

/* print s wrapped to lines of 'w' characters with an indent, at most 'lines' */
static void wrapout(const char *s, int indent, int w, int lines)
{
    char line[100];
    while (*s && lines-- > 0) {
        int len = (int)strlen(s), k = len > w ? w : len;
        if (len > w) { while (k > 0 && s[k] != ' ') k--; if (!k) k = w; }
        memcpy(line, s, (size_t)k); line[k] = 0;
        out("%*s%s\n", indent, "", line);
        s += k;
        while (*s == ' ') s++;
    }
}

/* how much of a "name, name, name" list fits into w characters, ending after
   a ", " (names contain spaces themselves: never cut inside one) */
static int list_cut(const char *s, int w)
{
    int k, best = 0, len = (int)strlen(s);
    if (len <= w) return len;
    for (k = 0; k < w && k + 1 < len; k++)
        if (s[k] == ',' && s[k + 1] == ' ') best = k + 1;
    return best ? best : w;
}

static const struct { TR *t; const char *name; } g_trs[] = {
    { &R.pci, "PCI" }, { &R.init, "init" }, { &R.dacbus, "DAC bus" }, { &R.pcibus, "PCI lines" },
    { &R.fbdata, "FB data lines" }, { &R.fbaddr, "FB cells" }, { &R.wpath, "write path" },
    { &R.rpath, "read path" }, { &R.fbfull, "whole FB" },
    { &R.fbirender, "FBI render" }, { &R.tmuresp, "TMU answers" }, { &R.tmuconst, "TMU constants" },
    { &R.tmucfg, "TMU config" }, { &R.texsize, "TMU sizing" }, { &R.texdata, "texture data" },
    { &R.texaddr, "texture cells" }, { &R.texgood, "texture via good FB" }, { &R.tf, "TF bus" }, { &R.ftsweep, "delay sweep" },
    { &R.clk, "clock sweep" } };

/* names of the tests that failed (want = 0) or did not run (want = 1).
   "texture via good FB" only runs when the frame buffer is faulty. */
static char g_names[256];           /* all 20 names with separators: 235 characters */
static int test_names(int want)
{
    int i, n = 0;
    g_names[0] = 0;
    for (i = 0; i < (int)(sizeof(g_trs) / sizeof(g_trs[0])); i++) {
        const TR *t = g_trs[i].t;
        if (want ? (t->ran || t == &R.texgood) : (!t->ran || t->pass)) continue;
        sprintf(g_names + strlen(g_names), "%s%s", n ? ", " : "", g_trs[i].name);
        n++;
    }
    return n;
}
int tests_failed(void) { return test_names(0); }

/* two lines at most, cut between names; what does not fit is counted */
static void name_lines(const char *head)
{
    const char *p = g_names;
    int w = 79 - (int)strlen(head), k = list_cut(p, w);
    out("%s%.*s\n", head, k, p);
    for (p += k; *p == ' '; p++) ;
    if (!*p) return;
    k = list_cut(p, w);
    if (p[k]) {
        int left = 0;
        const char *q;
        k = list_cut(p, w - 19);
        for (q = p + k; *q; q++) if (*q == ',') left++;
        out("%*s%.*s +%d more (SUMMARY)\n", (int)strlen(head), "", k, p, left + 1);
    } else out("%*s%s\n", (int)strlen(head), "", p);
}

/* the last screen: health, failed tests, findings, likely cause */
void result_page(long secs)
{
    int i, nf, nr;
    hr(log_ok() ? "RESULT  (one screen; every detail is above in MOJO2.LOG)"
                : "RESULT  (one screen; no log file, the details were on the screen)");
    health_summary();
    nf = tests_failed();
    if (nf) name_lines("  Failed: ");
    if (R.hung) outa(A_FAIL, "  STOPPED in section %s (%s): the card hung.\n", R.hung_sec, R.hung_name);
    nr = R.init.pass ? test_names(1) : 0;       /* no card, no init: said above */
    if (nr) {
        name_lines("  Not run: ");
    } else if (!nf && !R.hung) outa(A_PASS, "  All tests passed.\n");
    if (R.warm_s) {
        int e = (R.warm_fb | R.warm_tex | R.warm_pic) != 0;
        outa(e ? A_FAIL : A_PASS, "  Warm-up test, %ld:%02ld minutes at 50 MHz: %s.\n", R.warm_s / 60, R.warm_s % 60,
             e ? "ERRORS, see below" : "no error");
    }
    if (R.clk_warn) out("  Note: some clocks other than 50 MHz have no FT/TF margin (section 10).\n");
    for (i = 0; i < g_dn && i < 4 && !(nf == 0 && !strncmp(g_dsum[0], "All tests passed", 16)); i++) {
        outa(A_WARN, "  %d) ", i + 1);
        wrapout(g_dsum[i], 0, 72, 1);
        if ((int)strlen(g_dsum[i]) > 72) {
            const char *s = g_dsum[i] + 72;
            int k = 72;
            while (k > 0 && g_dsum[i][k] != ' ') k--;
            s = g_dsum[i] + (k ? k + 1 : 72);
            wrapout(s, 5, 72, 1);
        }
    }
    if (g_dn > 4) out("  (+%d more findings in DIAGNOSIS)\n", g_dn - 4);
    if (g_rkn) {
        out("  Most likely cause:\n");
        for (i = 0; i < g_rkn; i++) { out("   %3d%%  ", g_rkp[i]); wrapout(g_rk[i], 0, 68, 1); }
    } else if (*g_rk_none) out("  %s\n", g_rk_none);
    if (secs >= 0) out("  Time %ld s.  Pins: NETLIST.TXT.  %s  %s\n", secs,
                       *hold_option() ? "Measure it: menu S -> H." : "Scope helpers: menu S.", log_ok() ? "Log: MOJO2.LOG" : "No log file.");
}

/* 2.18: MOJO2.RES, the result for a program (DOSAI, a batch file, a script
   that compares two runs): one KEY=value per line, about 1 KB. Keys only get
   added, never renamed. */
static void result_file(long secs)
{
    static const char *key[] = { "PCI", "INIT", "DAC", "PCI_LINES", "FB_DATA", "FB_CELLS", "WRITE_PATH", "READ_PATH",
        "FB_WHOLE", "FBI_RENDER", "TMU_ANSWERS", "TMU_CONST", "TMU_CONFIG", "TEX_SIZE", "TEX_DATA", "TEX_CELLS",
        "TEX_GOOD", "TF_BUS", "DELAYS", "CLOCKS" };
    TR *t[] = { &R.pci, &R.init, &R.dacbus, &R.pcibus, &R.fbdata, &R.fbaddr, &R.wpath, &R.rpath,
        &R.fbfull, &R.fbirender, &R.tmuresp, &R.tmuconst, &R.tmucfg, &R.texsize, &R.texdata, &R.texaddr,
        &R.texgood, &R.tf, &R.ftsweep, &R.clk };
    char k[24], v[120];
    int i, bank;
    FxU16 bits;
    FILE *f = fopen("MOJO2.RES", "w");
    if (!f) return;
    fprintf(f, "MOJO2=%s\n", MOJO2_VERSION);
    fprintf(f, "RESULT=%s\n", R.hung ? "HUNG" : tests_failed() || (R.warm_fb | R.warm_tex | R.warm_pic) ? "FAIL" : test_names(1) ? "INCOMPLETE" : "PASS");
    if (opt.sim) fprintf(f, "SIMULATED=%d,%d,%d,%d\n", opt.sim, opt.simA, opt.simB, opt.simC);
    if (R.hung) fprintf(f, "HUNG_IN=%s\n", R.hung_sec);
    fprintf(f, "SECONDS=%ld\nCARD=%s\n", secs, card_key(g_card));
    fprintf(f, "REPLACED=%s\nREWORKED=%s\n", replaced_text(), reworked_text());
    fprintf(f, "FB_MB=%d\nTEX_MB=%d\n", R.fb_mb_3dfx, R.tex_mb);
    for (i = 0; i < (int)(sizeof(t) / sizeof(t[0])); i++)
        fprintf(f, "TEST_%s=%s\n", key[i], !t[i]->ran ? (t[i] == &R.texgood ? "NOT_NEEDED" : "NOT_RUN") : t[i]->pass ? "PASS" : "FAIL");
    for (i = 0; health_part(i, k, v); i++) fprintf(f, "HEALTH_%s=%s\n", k, v);
    for (i = 0; i < 4; i++)
        fprintf(f, "FB_%c_BAD_BITS=%04X\n", 'A' + i, R.fb_s0[i] | R.fb_s1[i] | R.fb_xor[i]);
    for (i = 0; i < 4; i++)
        fprintf(f, "TEX_%d_BAD_BITS=%04X\n", i,
                /* with a bad frame buffer: only what was seen through its good bits */
                R.texgood.ran ? R.txg_xor[i] : R.tb_s0[i] | R.tb_s1[i] | R.tb_xor[i]);
    fprintf(f, "FB_ERRORS=%lu\nTEX_ERRORS=%lu\n", R.fb_err, R.texgood.ran ? R.txg_err : R.tx_err);
    if (R.warm_s)
        fprintf(f, "WARM_SECONDS=%ld\nWARM_FIRST_ERROR=%ld\nWARM_FB_ERRORS=%lu\nWARM_TEX_ERRORS=%lu\nWARM_BAD_PICTURES=%lu\n",
                R.warm_s, R.warm_first, R.warm_fb, R.warm_tex, R.warm_pic);
    if (tex_slow_line(&bank, &bits))
        for (i = 0; i < 16; i++)
            if ((bits >> i) & 1)
                fprintf(f, "SLOW_LINE=T%d:%d %s pin %d, TMU pin %s\n", bank, i, txchip(bank), tex_dq_pin(bank, i),
                        tex_tmu_pins(bank, i, i));
    if (tex_slow_cas(&bank, &i)) {
        int l, hi = i;
        fprintf(f, "SLOW_LINE=");
        for (l = 0; l < 4; l++)
            if ((bank >> l) & 1)
                fprintf(f, "T%d:%s %s pin %d, ", l, hi ? "UCAS" : "LCAS", txchip(l), hi ? 28 : 29);
        fprintf(f, "TMU pin %d\n", tex_cas_tmu_pin(bank & 3 ? 0 : 2, hi));
    }
    for (i = 0; bad_line_text(i, v); i++) fprintf(f, "BAD_LINE_%d=%s\n", i + 1, v);
    if (*hold_option()) fprintf(f, "MEASURE=%s\n", hold_option());
    for (i = 0; i < g_dn && i < 8; i++) fprintf(f, "FINDING_%d=%s\n", i + 1, g_dsum[i]);
    for (i = 0; i < g_rkn; i++) fprintf(f, "CAUSE_%d=%d %s\n", i + 1, g_rkp[i], g_rk[i]);
    fclose(f);
}

static int one_chip(FxU16 *m, int *chip)
{
    int l, n = 0;
    for (l = 0; l < 4; l++) if (m[l]) { n++; *chip = l; }
    return n == 1;
}

/* ===================================================================== */
/* Ranked "most likely cause" with rough probabilities from the pattern  */
typedef struct { int pct; int kind; char txt[160]; } Cand;

/* what a candidate is, so rework notes and the value map can re-weigh it */
enum { K_OTHER = 0, K_FBI, K_FBIJ, K_LEAK, K_DRAMJ, K_DRAM, K_TRACE, K_PWR };

static void cand(Cand *c, int *n, int pct, const char *fmt, ...)
{
    va_list ap;
    c[*n].pct = pct;
    c[*n].kind = K_OTHER;
    va_start(ap, fmt); vsnprintf(c[*n].txt, sizeof(c[*n].txt), fmt, ap); va_end(ap);
    (*n)++;
}

static void candk(Cand *c, int *n, int kind, int pct, const char *fmt, ...)
{
    va_list ap;
    c[*n].pct = pct;
    c[*n].kind = kind;
    va_start(ap, fmt); vsnprintf(c[*n].txt, sizeof(c[*n].txt), fmt, ap); va_end(ap);
    (*n)++;
}

/* 2.6: re-weigh the frame buffer DQ-line candidates with what the owner
   already did (MOJO2.CFG) and with the 4c value map, then scale back to
   100%. Factors: same scale as src/health.c (judgement, not statistics). */
static char g_adj[260];
static void rank_adjust(Cand *c, int n)
{
    double w[8], f[8], sum = 0;
    int i, j, k1, sig = !rp_readpath() && rv_same_signature(&k1, 0);
    g_adj[0] = 0;
    for (i = 0; i < 8; i++) f[i] = 1.0;
    if (g_reworked & RW_FBIPINS) { f[K_FBIJ] *= 0.3; strcat(g_adj, ", FBI pins reflowed"); }
    if (g_reworked & RW_FBDRAMPINS) { f[K_DRAMJ] *= 0.4; strcat(g_adj, ", DRAM pins resoldered"); }
    if (g_cold == COLD_NOCHANGE) {
        f[K_FBIJ] *= 0.6; f[K_DRAMJ] *= 0.6; f[K_LEAK] *= 0.5; f[K_TRACE] *= 0.7;
        strcat(g_adj, ", freeze spray changes nothing");
    } else if (g_cold == COLD_CHANGES) {
        f[K_FBIJ] *= 2; f[K_DRAMJ] *= 2; f[K_LEAK] *= 1.5; f[K_TRACE] *= 1.5;
        strcat(g_adj, ", errors change with freeze spray");
    }
    if (g_replaced & RP_FBI) { f[K_FBI] *= 0.1; strcat(g_adj, ", FBI replaced"); }
    if (fb_line_open(0)) { f[K_LEAK] *= 0.2; strcat(g_adj, ", the line carries no data"); }
    if (sig) {
        f[K_FBI] *= 1.6; f[K_PWR] *= 1.5;
        f[K_LEAK] *= 0.5; f[K_TRACE] *= 0.5; f[K_DRAMJ] *= 0.5; f[K_DRAM] *= 0.4; f[K_FBIJ] *= 0.7;
        strcat(g_adj, ", same failure signature on 2 chips (4c)");
        if (rv_deciders_far(k1)) { f[K_LEAK] *= 0.6; strcat(g_adj, ", deciding bits not on neighbour pins"); }
    }
    for (i = 0; i < n; i++) { w[i] = c[i].pct * f[c[i].kind]; sum += w[i]; }
    if (sum <= 0) return;
    for (i = 0; i < n; i++) c[i].pct = (int)(w[i] * 100.0 / sum + 0.5);
    for (i = 0; i < n; i++)
        for (j = i + 1; j < n; j++)
            if (c[j].pct > c[i].pct) { Cand t = c[i]; c[i] = c[j]; c[j] = t; }
    {   /* rounding: make it add up to 100 on the top entry */
        int tot = 0;
        for (i = 0; i < n; i++) tot += c[i].pct;
        if (n) c[0].pct += 100 - tot;
    }
}

static int fb_aliasing(void) { return fb_alias_fault(); }

static int tex_explained_by_fb(void)
{
    int l, fbany = 0;
    for (l = 0; l < 4; l++) {
        FxU16 f = (FxU16)(R.fb_s0[l] | R.fb_s1[l] | R.fb_xor[l]);
        FxU16 t = (FxU16)(R.tx_s0[l] | R.tx_s1[l] | R.tx_xor[l]);
        fbany |= f;
        if (t & ~f) return 0;
    }
    return fbany != 0;
}

static double rate_pct(unsigned long n) { return (double)n * 100.0 / 32768.0; }

static int g_pciw = 0, g_pcic = 0, g_pa = -1, g_pb = -1, g_ramp = 0;

/* failing bit and partner in the same 32-bit CPU word -> PCI AD pair */
static void pci_pair(void)
{
    int i;
    g_pa = g_pb = -1;
    for (i = 0; i < R.ia_n; i++)
        if (R.ia_p[i] >= 0) {
            int l = R.ia_v[i] >> 4, b = R.ia_v[i] & 15, pl = R.ia_p[i] >> 4, pb = R.ia_p[i] & 15;
            if ((pl & 1) == (l & 1)) { g_pa = (l & 1) * 16 + b; g_pb = (pl & 1) * 16 + pb; return; }
        }
}
static char g_adlist[64];
static int g_ad0 = -1;

/* section 4b says the bit is lost inside the FBI (and 3b passed) */
static int inside_fbi(void)
{
    int m;
    if (fb_select_fault(&m)) return 0;          /* every bit is wrong then: 4b says nothing */
    return R.wpath.ran && R.pcibus.ran && R.pcibus.pass &&
           (R.wp_class == WPC_FIFO || R.wp_class == WPC_LFBPATH ||
            R.wp_class == WPC_PACK16 || R.wp_class == WPC_MEMSIDE_FBI);
}

static const char *wpc_where(void)
{
    switch (R.wp_class) {
    case WPC_FIFO:        return "its PCI FIFO / input data path";
    case WPC_LFBPATH:     return "its LFB / texture write data path";
    case WPC_PACK16:      return "its 16-bit pixel-pair path";
    case WPC_MEMSIDE_FBI: return "its LFB -> memory write stage";
    }
    return "its write path";
}

/* a failing bit that depends on another data line, and no other finding that
   explains it better: two lines interfere. *v = which one (ia_v / ia_p) */
static int lines_interfere(int *v)
{
    int i;
    if ((R.pcibus.ran && !R.pcibus.pass && R.pci_ka >= 0) || g_pciw || g_pcic || rp_readpath()) return 0;
    for (i = 0; i < R.ia_n; i++) if (R.ia_p[i] >= 0) { if (v) *v = i; return 1; }
    return 0;
}

/* The candidates when the error sits on a data line between the FBI and a
   frame buffer DRAM (4b), re-weighed with what the owner already did.
   0 = another pattern. MOST LIKELY CAUSE and the health of the three parts
   involved both come from here: up to 2.17 the health was worked out on its
   own and called the FBI 63% healthy next to "65% FBI chip". */
static int line_cands(Cand *c, int *n, const char **why)
{
    int l, b, v = -1, multi = 0, inter = lines_interfere(&v);
    *n = 0;
    if (!R.wpath.ran || R.wp_class != WPC_MEMSIDE_DRAM || rp_readpath()) return 0;
    if (R.fbfull.ran && !R.fbfull.pass && R.fbaddr.ran && R.fbaddr.pass && R.fbdata.ran && R.fbdata.pass) return 0;
    if (inter && (R.ia_p[v] >> 4) != (R.ia_v[v] >> 4)) return 0;
    if (!inter && fb_part_of_chip(&l, &b)) return 0;
    *why = "the error stays on the same memory bit whatever AD line carries it,\n"
          "  and FBI-drawn data fails in the same chip(s)";
    {
        for (b = 0; b < 16; b++) {
            int k = 0;
            for (l = 0; l < 4; l++) k += ((R.gb_chip[l] | R.ff_chip[l] | R.wp_pos[0][l]) >> b) & 1;
            if (k > 1) multi = 1;
        }
        if ((g_replaced & RP_FBDRAM) && R.rpath.ran && R.rp_class == RPC_MEM_READ) {
            *why = "the memory-side fault is unchanged after new DRAMs, and the stored\n"
                  "  value is right but misread (4c)";
            candk(c, n, K_FBI, 50, "FBI chip: its memory data input for those bits (inside)");
            candk(c, n, K_FBIJ, 25, "Solder joints of those FBI pins (and their neighbours)");
            candk(c, n, K_LEAK, 15, "Leak between that line and its partner line (residue under\n"
                 "        the FBI, between the pins or vias)");
            candk(c, n, K_DRAMJ, 10, "Joints of the new DRAMs on those pins");
            candk(c, n, K_TRACE, 5, "DQ traces / vias (continuity alone does not rule out a leak)");
            candk(c, n, K_PWR, 5, "FBI power / ground pins or decoupling near those I/O pins");
        } else if ((g_replaced & RP_FBDRAM) && R.rpath.ran && R.rp_class == RPC_MEM_STORED) {
            *why = "the memory-side fault is unchanged after new DRAMs, and the wrong\n"
                  "  value is stored (4c: same in every read)";
            candk(c, n, K_FBI, 45, "FBI chip: its memory data output for those bits (inside)");
            candk(c, n, K_FBIJ, 25, "Solder joints of those FBI pins (and their neighbours)");
            candk(c, n, K_LEAK, 20, "Leak between that line and its partner line (residue under\n"
                 "        the FBI, between the pins or vias)");
            candk(c, n, K_DRAMJ, 10, "Joints of the new DRAMs on those pins");
            candk(c, n, K_TRACE, 5, "DQ traces / vias (continuity alone does not rule out a leak)");
            candk(c, n, K_PWR, 5, "FBI power / ground pins or decoupling near those I/O pins");
        } else if (g_replaced & RP_FBDRAM) {
            *why = "the memory-side fault is unchanged after the DRAMs were replaced\n"
                  "  (MOJO2.CFG), FBI-drawn data fails too";
            candk(c, n, K_FBI, 40, "FBI chip: its memory data pins / I/O for those bits (inside)");
            candk(c, n, K_FBIJ, 25, "Solder joints of those FBI pins (and their neighbours)");
            candk(c, n, K_LEAK, 20, "Leak between that line and its partner line (residue under\n"
                 "        the FBI, between the pins or vias)");
            candk(c, n, K_DRAMJ, 10, "Joints of the new DRAMs on those pins");
            candk(c, n, K_TRACE, 5, "DQ traces / vias (continuity alone does not rule out a leak)");
            candk(c, n, K_PWR, 5, "FBI power / ground pins or decoupling near those I/O pins");
        } else if (fb_line_open(&v)) {
            *why = "a data line of the frame buffer carries no data at all: what is read\n"
                  "  does not depend on what was written. An open line or a dead pin";
            candk(c, n, K_TRACE, 30, "Open line: broken trace, via or resistor array between FBI + DRAM");
            candk(c, n, K_DRAMJ, 30, "Open solder joint on the DRAM or FBI pin of that line");
            candk(c, n, K_DRAM, 20, "The DRAM chip: its pin for that line is dead");
            candk(c, n, K_FBI, 20, "FBI chip: its pin for that line is dead (docs/REPAIRS.md)");
        } else if (multi) {
            *why = "the error stays on the same memory bit whatever AD line carries it,\n"
                  "  FBI-drawn data fails too, and the same bit fails on more than one chip";
            candk(c, n, K_DRAMJ, 35, "Solder joints on the DRAM pins of those lines (corrosion often\n"
                 "        hits the same area of several chips)");
            candk(c, n, K_DRAM, 25, "The DRAM chips themselves");
            candk(c, n, K_TRACE, 25, "DQ traces / vias between FBI and DRAMs");
            candk(c, n, K_FBI, 15, "FBI memory interface (one chip drives all those lines)");
        } else {
            candk(c, n, K_TRACE, 35, "DQ line between FBI and DRAM: trace, via, leak to a neighbour");
            candk(c, n, K_DRAMJ, 30, "Solder joint on the DRAM or FBI pin of that line");
            candk(c, n, K_DRAM, 25, "The DRAM chip itself");
            /* 2.17: 5 -> 10. The one repaired card with this pattern (Monster
               3D: one line of one chip) had a bad FBI. */
            candk(c, n, K_FBI, 10, "FBI memory interface (one pin of it)");
        }
        rank_adjust(c, *n);
    }
    return *n;
}

/* 2.18: the candidates when whole chips (or one byte of a chip) never answer or
   alias: a select or address line. Which chips fail tells which line. Pin
   numbers: FBI pinout and SOJ-40 pinout. That each chip has its own CAS and each
   pair its own RAS and address lines was measured on the reference board. */
static int select_cands(Cand *c, int *n, const char **why)
{
    int m, l, kind = fb_select_fault(&m), pair = m == 0x3 || m == 0xC;
    static char w[200];
    *n = 0;
    if (!kind || rp_readpath()) return 0;
    for (l = 0; l < 3 && !((m >> l) & 1); l++) ;
    if (kind == SEL_ADDR && pair) {
        sprintf(w, "only cells in %s and %s hold other cells' data: these two\n"
                "  share their address lines", fb_name(l), fb_name(l + 1));
        candk(c, n, K_TRACE, 45, "Address line of that pair: joint at the FBI (pins %s), trace, via",
              l ? "113-122" : "103-111");
        candk(c, n, K_TRACE, 25, "A resistor array in these address lines");
        candk(c, n, K_FBI, 15, "FBI chip: one of these address outputs");
        candk(c, n, K_DRAM, 15, "One of the two DRAMs shorts the address line");
    } else if (kind == SEL_ADDR) {
        sprintf(w, "only cells in %s hold other cells' data, the chip that shares its\n"
                "  address lines (%s) is fine", fb_name(l), fb_name(l ^ 1));
        candk(c, n, K_DRAMJ, 65, "Open address pin on %s: pins 16-19, 22-26", fbchip(l));
        candk(c, n, K_DRAM, 25, "The DRAM chip itself (%s)", fbchip(l));
        candk(c, n, K_TRACE, 10, "Trace of one address line between %s and %s", fbchip(l ^ 1), fbchip(l));
    } else if (kind == SEL_LOW || kind == SEL_HIGH) {
        int lo = kind == SEL_LOW;
        sprintf(w, "bits %s of %s never answer, its other byte works:\n"
                "  the FBI drives both byte selects of a chip with one pin", lo ? "0-7" : "8-15", fb_name(l));
        candk(c, n, K_DRAMJ, 60, "Open joint on %s pin %d (%s)", fbchip(l), lo ? 29 : 28, lo ? "LCAS" : "UCAS");
        candk(c, n, K_DRAM, 30, "The DRAM chip itself (%s)", fbchip(l));
        candk(c, n, K_TRACE, 10, "Trace to that pin");
    } else if (pair) {
        sprintf(w, "%s and %s never answer, and these two\n  share RAS and the address lines",
                fb_name(l), fb_name(l + 1));
        candk(c, n, K_TRACE, 45, "RAS line of that pair: FBI pin %d to pin 14 of both chips", fb_ras_fbi_pin(l));
        candk(c, n, K_TRACE, 20, "+5 V or GND of both chips");
        candk(c, n, K_FBI, 20, "FBI chip: its RAS output (pin %d)", fb_ras_fbi_pin(l));
        candk(c, n, K_DRAM, 15, "One of the two DRAMs holds RAS or an address line");
    } else {
        sprintf(w, "%s never answers, the other three chips are fine", fb_name(l));
        candk(c, n, K_DRAMJ, 35, "Open joint on %s: pins 28+29 (CAS), 14 (RAS), 27 (OE), +5 V, GND", fbchip(l));
        candk(c, n, K_TRACE, 25, "Its CAS line: FBI pin %d to its pins 28+29, resistor array", fb_cas_fbi_pin(l));
        candk(c, n, K_DRAM, 25, "The DRAM chip itself (%s)", fbchip(l));
        candk(c, n, K_FBI, 15, "FBI chip: its CAS output (pin %d)", fb_cas_fbi_pin(l));
    }
    *why = w;
    rank_adjust(c, *n);
    return *n;
}

static void select_text(int kind, int m)
{
    int l, pair = m == 0x3 || m == 0xC;
    for (l = 0; l < 3 && !((m >> l) & 1); l++) ;
    out("     It is a select or address line, or the chip's supply, not a data line.\n");
    if (kind == SEL_ADDR || pair)
        out("     Card OUT, ohms: each of pins 16-19 and 22-26 (address) and pin 14 (RAS) of\n"
            "     %s against the same pin of %s. These lines are shared:\n"
            "     near 0 ohm is good, an open one is the fault.\n", fbchip(l), fbchip(l ^ 1));
    if (kind == SEL_LOW || kind == SEL_HIGH)
        out("     Card OUT, ohms: pin 28 against pin 29 of %s. Near 0 ohm is good; open =\n"
            "     the joint of pin %d.\n", fbchip(l), kind == SEL_LOW ? 29 : 28);
    if (kind == SEL_DEAD)
        out("     Card OUT, ohms: pin 27 (OE) and pin 13 (WE) of %s against the same pin of\n"
            "     another frame buffer DRAM (shared by all four, near 0 ohm is good)%s.\n"
            "     Then +5 V (pins 1, 6, 20) and GND (pins 21, 35, 40) of that chip.\n", fbchip(l),
            pair ? "" : ", pin 28\n     against pin 29 (joined, near 0 ohm)");
    if (card_traced() < 2)
        out("     (Which pins are joined was measured on the 3Dfx reference board. This card\n"
            "     may differ: compare with the other frame buffer DRAMs.)\n");
}

/* 2.18: the texture memory fails in ONE chip, everything before it is fine */
static int tex_bad_chip(int *bank)
{
    FxU16 m[4];
    int l;
    if (tex_slow_line(bank, m)) return 1;
    if (!R.texdata.ran || R.texdata.pass || R.tsh_n) return 0;
    if (!R.fbdata.ran || !R.fbdata.pass || !R.fbaddr.ran || !R.fbaddr.pass) return 0;
    for (l = 0; l < 4; l++) m[l] = (FxU16)(R.tb_s0[l] | R.tb_s1[l]);
    return one_chip(m, bank);
}

/* 2.18: one texture DRAM (or one line of it) fails. Weighed with what the owner
   already did: a new chip also got new joints on its side. Returns the TMU's
   share in percent. */
static int tex_chip_cands(Cand *c, int *n, int bank)
{
    double w[3], sum;
    FxU16 bits;
    int i, j, t, slow = tex_slow_line(&i, &bits);
    w[0] = 50; w[1] = 40; w[2] = 10;               /* joint / trace, chip, TMU */
    /* works, but not at 50 MHz: seen once on a real card. A new chip on cleaned
       pads cured it, but the old chip then worked in another card's socket */
    if (slow) { w[0] = 55; w[1] = 30; w[2] = 15; }
    g_adj[0] = 0;
    if (g_replaced & RP_TXDRAM) { w[1] *= 0.1; w[0] *= 0.5; strcat(g_adj, ", texture DRAM replaced"); }
    if (g_reworked & RW_TXDRAMPINS) { w[0] *= 0.6; strcat(g_adj, ", texture DRAM pins resoldered"); }
    if (g_reworked & RW_TMUPINS) { w[0] *= 0.6; strcat(g_adj, ", TMU pins reflowed"); }
    if (g_replaced & RP_TMU) { w[2] *= 0.1; strcat(g_adj, ", TMU replaced"); }
    sum = w[0] + w[1] + w[2];
    *n = 0;
    candk(c, n, K_TRACE, (int)(w[0] * 100 / sum + 0.5), "Solder joint / trace of %s (texture DRAM, bank %d)", txchip(bank), bank);
    candk(c, n, K_DRAM, (int)(w[1] * 100 / sum + 0.5), "The chip itself: %s", txchip(bank));
    t = 100 - c[0].pct - c[1].pct;
    cand(c, n, t, (g_replaced & RP_TXDRAM) ? "The TMU: its memory-side pin for that line, or inside" : "TMU memory-side pin");
    for (i = 0; i < 3; i++)
        for (j = i + 1; j < 3; j++)
            if (c[j].pct > c[i].pct) { Cand x = c[i]; c[i] = c[j]; c[j] = x; }
    return t;
}

/* 2.18: one byte of a texture chip, or of the two that share the CAS line, is
   only wrong at higher clocks. Estimates from one real card: a resistor of the
   array in LCAS of banks 2 + 3 (RA96) had 1.3 kohm instead of 47 ohm. */
static int tex_cas_cands(Cand *c, int *n, const char **why)
{
    static char w[160];
    int m, hi, l, pin, i, j;
    double f[3], sum;
    *n = 0;
    if (!tex_slow_cas(&m, &hi)) return 0;
    for (l = 0; l < 3 && !((m >> l) & 1); l++) ;
    pin = tex_cas_tmu_pin(l, hi);
    g_adj[0] = 0;
    if (m == 3 || m == 12) {
        sprintf(w, "bits %s of banks %d and %d fail at higher clocks, at 16 MHz they\n"
                "  work: these two chips share one %s line", hi ? "8-15" : "0-7", l, l + 1, hi ? "UCAS" : "LCAS");
        f[0] = 65; f[1] = 20; f[2] = 15;
    } else {
        sprintf(w, "bits %s of bank %d fail at higher clocks, at 16 MHz they work, and\n"
                "  the chip that shares the %s line is fine", hi ? "8-15" : "0-7", l, hi ? "UCAS" : "LCAS");
        f[0] = 70; f[1] = 0; f[2] = 30;
    }
    if (g_reworked & RW_TMUPINS) { f[0] *= 0.6; strcat(g_adj, ", TMU pins reflowed"); }
    if (g_replaced & RP_TMU) { f[1] *= 0.1; strcat(g_adj, ", TMU replaced"); }
    if (g_replaced & RP_TXDRAM) { f[2] *= 0.3; strcat(g_adj, ", texture DRAM replaced"); }
    if ((g_reworked & RW_TXDRAMPINS) && !f[1]) { f[0] *= 0.6; strcat(g_adj, ", texture DRAM pins resoldered"); }
    sum = f[0] + f[1] + f[2];
    for (i = 0; i < 3; i++) f[i] = f[i] * 100 / sum + 0.5;
    if (m == 3 || m == 12) {
        candk(c, n, K_TRACE, (int)f[0], "That line: its resistor array%s, joint at TMU pin %d, trace",
              card_traced() == 2 ? " RA96" : "", pin);
        candk(c, n, K_OTHER, (int)f[1], "TMU chip: weak output of pin %d", pin);
        candk(c, n, K_DRAM, 100 - c[0].pct - c[1].pct, "One of the two chips pulls on the line (%s, %s)", txchip(l), txchip(l + 1));
    } else {
        candk(c, n, K_TRACE, (int)f[0], "Joint of %s pin %d (%s)", txchip(l), hi ? 28 : 29, hi ? "UCAS" : "LCAS");
        candk(c, n, K_DRAM, 100 - c[0].pct, "The chip itself: %s", txchip(l));
    }
    for (i = 0; i < *n; i++)
        for (j = i + 1; j < *n; j++)
            if (c[j].pct > c[i].pct) { Cand x = c[i]; c[i] = c[j]; c[j] = x; }
    *why = w;
    return *n;
}

/* where to look and what to measure */
static void tex_cas_text(void)
{
    int m, hi, l, pin, dp, good;
    if (!tex_slow_cas(&m, &hi)) return;
    for (l = 0; l < 3 && !((m >> l) & 1); l++) ;
    pin = tex_cas_tmu_pin(l, hi); dp = hi ? 28 : 29; good = l & 2 ? 0 : 2;
    if (m == 3 || m == 12)
        out("     It runs from TMU pin %d to pin %d of %s and of %s.\n", pin, dp, txchip(l), txchip(l + 1));
    else
        out("     It runs from TMU pin %d to pin %d of %s.\n", pin, dp, txchip(l));
    out("     Card OUT, ohms: TMU pin %d to pin %d of %s. Then the good line next to\n"
        "     it: TMU pin %d to pin %d of %s. Both should read the same%s.\n",
        pin, dp, txchip(l), tex_cas_tmu_pin(good, hi), dp, txchip(good),
        card_traced() == 2 ? ",\n     about 47 ohm" : "");
    if (m == 3 || m == 12)
        out("     Much more in the bad line: measure the resistor array in it%s.\n"
            "     Both the same: reflow that TMU pin with fresh flux and test again.\n",
            card_traced() == 2 ? " (RA96)" : "");
    else
        out("     The same reading does not clear a joint: reflow the pin of that chip\n"
            "     with fresh flux and run the test again.\n");
    if (card_traced() < 2)
        out("     (Who shares the line was measured on the 3Dfx reference board.)\n");
}

/* the same as shares (0..1) of the parts, for the health estimate */
int fb_line_shares(double *fbi, double *bus, double *dram)
{
    Cand c[8];
    const char *why;
    int i, n;
    *fbi = *bus = *dram = 0;
    if (!select_cands(c, &n, &why) && !line_cands(c, &n, &why)) return 0;
    for (i = 0; i < n; i++) {
        double s = c[i].pct / 100.0;
        if (c[i].kind == K_FBI) *fbi += s;
        else if (c[i].kind == K_DRAM) *dram += s;
        else if (c[i].kind != K_PWR) *bus += s;
    }
    return 1;
}

/* the same for one bad texture DRAM: joint / trace, chip, TMU */
int tex_chip_shares(double *bus, double *dram, double *tmu)
{
    Cand c[3];
    const char *why;
    int i, n, bank, cas = tex_cas_cands(c, &n, &why);
    if (!cas && !tex_bad_chip(&bank)) return 0;
    if ((R.fbfull.ran && !R.fbfull.pass) || (R.pcibus.ran && !R.pcibus.pass)) return 0;
    if (!R.tmuresp.pass || (R.tmuconst.ran && !R.tmuconst.pass)) return 0;
    if (!cas) tex_chip_cands(c, &n, bank);
    *bus = *dram = *tmu = 0;
    for (i = 0; i < n; i++)
        *(c[i].kind == K_DRAM ? dram : c[i].kind == K_TRACE ? bus : tmu) = c[i].pct / 100.0;
    return 1;
}

static void ranked(int inter, int onechip)
{
    Cand c[8];
    int n = 0, i, l, v = -1, tmu = 0, bank;
    const char *why = "";
    hr("MOST LIKELY CAUSE  (estimate from the error pattern)");
    g_adj[0] = 0;
    for (i = 0; i < R.ia_n; i++) if (R.ia_p[i] >= 0) { v = i; break; }
    if (select_cands(c, &n, &why)) {
        ;
    } else if (rp_readpath()) {
        why = "the data in memory is right and the error follows the PCI AD line on\n"
              "  the READ (4c read swap)";
        if (R.pcibus.ran && R.pcibus.pass) {
            cand(c, &n, 70, "FBI chip: its LFB read path (memory data -> PCI output) for that bit");
            cand(c, &n, 10, "FBI power / ground / decoupling (internal logic misbehaves)");
            cand(c, &n, 10, "Joint of that FBI AD pin (register reads pass: unlikely)");
            cand(c, &n, 10, "Motherboard / chipset read timing (try another PC)");
        } else {
            cand(c, &n, 45, "PCI AD line: finger, trace, via or FBI pin (3b fails too)");
            cand(c, &n, 35, "FBI chip: its LFB read path / PCI output");
            cand(c, &n, 20, "Motherboard slot or chipset (try another slot / PC)");
        }
    } else if (inside_fbi()) {
        why = "register writes pass on the same pins (3b) and section 4b finds the\n"
              "  bit lost inside the FBI's write path";
        if (R.wp_class == WPC_PACK16) {
            cand(c, &n, 85, "FBI chip: its 16-bit pixel-pair (LFB/texture) data path");
            cand(c, &n, 7, "FBI power / ground / decoupling (internal logic misbehaves)");
            cand(c, &n, 5, "Motherboard / chipset (try another PC)");
            cand(c, &n, 3, "Board traces / joints");
        } else {
            cand(c, &n, 75, "FBI chip: %s", wpc_where());
            cand(c, &n, 10, "FBI power / ground / decoupling (internal logic misbehaves)");
            cand(c, &n, 10, "Motherboard / chipset (try another PC)");
            cand(c, &n, 5, "Board traces / joints (the register test argues against it)");
        }
    } else if (R.wpath.ran && R.wp_class == WPC_WHOLEBUS) {
        why = "nearly every bit of every chip fails, for CPU and FBI-drawn data";
        if (R.fb_mb_3dfx == 4) {
            cand(c, &n, 40, "The second DRAM bank (upper 2 MB) drives the data bus when it\n"
                 "        should not: its RAS / CAS / OE wiring (add-on boards, mods)");
            cand(c, &n, 20, "Memory configuration does not fit the board (%s)",
                 g_fb_banked ? "banking on - try /NOBANK to compare" : "tested with /NOBANK");
            cand(c, &n, 15, "DRAM supply / decoupling (two banks draw more current)");
            cand(c, &n, 15, "FBI memory controller");
            cand(c, &n, 10, "Memory clock / DRAM timing");
        } else {
            cand(c, &n, 35, "DRAM supply / decoupling or memory clock");
            cand(c, &n, 30, "A DRAM driving the bus all the time (shorted OE / CAS / WE)");
            cand(c, &n, 25, "FBI memory controller");
            cand(c, &n, 10, "Several bad joints at once (corrosion on the whole bus)");
        }
    } else if (R.fbfull.ran && !R.fbfull.pass && R.fbaddr.ran && R.fbaddr.pass &&
               R.fbdata.ran && R.fbdata.pass) {
        why = "only memory beyond section 4's 1.83 MB fails (section 4d)";
        if (fm_aliasing()) {
            cand(c, &n, 45, "Bank / chip select of that memory (RAS / CAS%s) does not reach it",
                 R.fm_mb == 4 ? " of the second bank, add-on wiring" : "");
            cand(c, &n, 30, "An address line (MA) or its series resistor to those chips");
            cand(c, &n, 15, "Those DRAM chips (not answering)");
            cand(c, &n, 10, "FBI memory controller");
        } else {
            cand(c, &n, 45, "The DRAM chip(s) holding that memory%s",
                 R.fm_mb == 4 ? " (second bank / add-on)" : "");
            cand(c, &n, 30, "Solder joints of those chips");
            cand(c, &n, 15, "Their supply / decoupling");
            cand(c, &n, 10, "FBI memory controller");
        }
    } else if (!inter && fb_part_of_chip(&l, &i)) {
        why = "only a part of one DRAM fails: the other buffer uses the same chip\n"
              "  and the same data line without errors";
        cand(c, &n, 75, "Bad cells inside that DRAM chip (%s): replace it", fbchip(l));
        cand(c, &n, 15, "Its address / RAS / CAS pins (joint, trace)");
        cand(c, &n, 10, "Its supply or decoupling");
    } else if (line_cands(c, &n, &why)) {
        ;
    } else if (g_ramp) {
        why = "FBI-written words fail only when their two chips hold different values";
        cand(c, &n, 45, "Leak between the failing DQ lines (or to a neighbour) on the\n"
             "        FBI <-> DRAM traces: corrosion, residue, cracked via");
        cand(c, &n, 30, "Bad joint on the FBI pin(s) of those DQ lines");
        cand(c, &n, 15, "DRAM data pin / joint of the failing chip(s)");
        cand(c, &n, 10, "DRAM chip input itself");
    } else if (g_pcic && g_pa >= 0) {
        why = "CPU-written data fails, FBI-drawn data with the same bit\n"
              "  combinations is (nearly) clean";
        cand(c, &n, 50, "Leak / coupling between PCI AD%d and AD%d on the card (fingers\n"
             "        %s / %s, their traces, vias or FBI pins)", g_pa, g_pb, pci_pin(g_pa), pci_pin(g_pb));
        cand(c, &n, 25, "FBI chip: its CPU write data path (board traces are fine)");
        cand(c, &n, 15, "Motherboard slot or chipset (try another slot / PC)");
        cand(c, &n, 10, "Frame buffer DRAM (unlikely: FBI-drawn data is clean)");
    } else if (g_pciw || g_pcic) {
        why = g_pciw ? "an extra PCI write wait state removes the errors"
                     : "CPU-written data fails while FBI-drawn data reads back clean";
        cand(c, &n, g_pciw ? 55 : 45, "%s PCI %s on the card: corrosion or residue at the\n"
             "        edge finger%s %s and its neighbours, the trace or via to the FBI",
             g_pciw ? "Slow / leaky" : "Leaky / bad joint on", g_adlist,
             strchr(g_adlist, ',') ? "s" : "", g_ad0 >= 0 ? pci_pin(g_ad0) : "");
        cand(c, &n, 25, "FBI input pin / solder joint of that AD line");
        cand(c, &n, 10, "Motherboard slot or chipset (try another slot / PC)");
        cand(c, &n, g_pciw ? 10 : 20, "Frame buffer DRAM data pin after all");
    } else if (R.pcibus.ran && !R.pcibus.pass && R.pci_ka >= 0) {
        why = "one PCI data line copies another in the register test";
        cand(c, &n, 70, "Leak / bridge between PCI AD%d and AD%d on the card", R.pci_ka, R.pci_jb);
        cand(c, &n, 20, "FBI input pin / joint of AD%d", R.pci_ka);
        cand(c, &n, 10, "Motherboard slot (try another slot)");
    } else if (inter && v >= 0) {
        int a = R.ia_v[v] >> 4, b = R.ia_v[v] & 15, cl = R.ia_p[v] >> 4, d = R.ia_p[v] & 15;
        why = a != cl ? "a frame buffer bit depends on another chip's data"
                      : "a frame buffer bit depends on another bit of the same chip";
        cand(c, &n, 60, "Leak / bridge between %s I/O%d and %s I/O%d (residue,\n"
             "        corrosion, solder bridge or contamination along the two traces/vias)",
             fbchip(a), fb_io(a, b), fbchip(cl), fb_io(cl, d));
        cand(c, &n, 30, "Cracked or corroded solder joint on one of those two pins: the\n"
             "        floating line picks up the other one");
        cand(c, &n, 7, "Damaged I/O buffer inside one of the two DRAM chips");
        cand(c, &n, 3, "FBI pin / joint of one of the two data lines");
    } else if (R.fbaddr.ran && R.fb_err && fb_aliasing()) {
        why = "frame buffer cells alias (an address bit has no effect)";
        cand(c, &n, 55, "Open / shorted DRAM address line (MA0-MA8), RAS or CAS joint/trace");
        cand(c, &n, 30, "Series arrays in the RAS/CAS lines (RP17/RP18 on a Monster 3D)");
        cand(c, &n, 15, "One DRAM chip's address input");
    } else if (R.fbaddr.ran && R.fb_err && (onechip || R.ia_n)) {
        int chip = 0, bit = 0;
        double r0 = 0, r1 = 0;
        if (R.ia_n) { chip = R.ia_v[0] >> 4; bit = R.ia_v[0] & 15; r0 = R.ia_r0[0]; r1 = R.ia_r1[0]; }
        why = "errors on one data bit without dependence on another line";
        if ((r0 > 0.02 && r1 < r0 * 0.3) || (r1 > 0.02 && r0 < r1 * 0.3)) {
            cand(c, &n, 50, "Open / cracked solder joint on %s I/O%d (line floats)", fbchip(chip), fb_io(chip, bit));
            cand(c, &n, 35, "Failed I/O on the DRAM chip itself (%s)", fbchip(chip));
            cand(c, &n, 15, "Broken trace or via between that pin and the FBI");
        } else {
            cand(c, &n, 45, "Solder joint on %s I/O%d", fbchip(chip), fb_io(chip, bit));
            cand(c, &n, 40, "The DRAM chip itself (%s)", fbchip(chip));
            cand(c, &n, 15, "Trace / via / FBI pin of that data line");
        }
    } else if (R.pcibus.ran && !R.pcibus.pass && R.pci_ka >= 0) {
        why = "one PCI data line copies another in the register test";
        cand(c, &n, 70, "Leak / bridge between PCI AD%d and AD%d on the card", R.pci_ka, R.pci_jb);
        cand(c, &n, 20, "FBI input pin / joint of AD%d", R.pci_ka);
        cand(c, &n, 10, "Motherboard slot (try another slot)");
    } else if (R.tmuresp.ran && !R.tmuresp.pass) {
        why = "the TMU never delivers pixels";
        cand(c, &n, 35, "TMU clock (pin 186) missing or weak");
        cand(c, &n, 30, "TMU reset (pin 208) or TMU power / ground pins");
        cand(c, &n, 20, "FT bus (FBI -> TMU) open line");
        cand(c, &n, 15, "TMU chip itself");
    } else if (R.tmuconst.ran && !R.tmuconst.pass) {
        why = "TMU constants arrive with wrong bits, frame buffer is fine";
        cand(c, &n, 60, "Open / shorted TF line (TMU -> FBI) joint or trace");
        cand(c, &n, 25, "TMU output pin / TMU chip");
        cand(c, &n, 15, "FBI input pin of that TF line");
    } else if (R.tsh_n && R.fbdata.pass && R.fbaddr.pass && R.tsh_pbank[0] == R.tsh_bank[0]) {
        /* 2.10: two data pins of one texture DRAM shorted */
        int bk = R.tsh_bank[0], pa = tex_dq_pin(bk, R.tsh_bit[0]), pb = tex_dq_pin(bk, R.tsh_pbit[0]);
        int nb = pa - pb == 1 || pb - pa == 1;
        why = "two data lines of one texture DRAM are shorted";
        cand(c, &n, nb ? 75 : 60, "%s pins %d+%d (I/O%d/%d) shorted: %s", txchip(bk), pa, pb,
             tex_io(bk, R.tsh_bit[0]), tex_io(bk, R.tsh_pbit[0]),
             nb ? "bridge or lifted pad" : "traces / vias touch");
        cand(c, &n, nb ? 15 : 30, "The same two traces / vias between that DRAM and the TMU");
        cand(c, &n, 10, "Inside the DRAM chip or at the TMU pins");
    } else if (R.tsh_n && R.fbdata.pass && R.fbaddr.pass) {
        why = "data lines of two texture DRAMs interfere";
        cand(c, &n, 70, "Traces / vias of %s I/O%d and %s I/O%d touch",
             txchip(R.tsh_bank[0]), tex_io(R.tsh_bank[0], R.tsh_bit[0]),
             txchip(R.tsh_pbank[0]), tex_io(R.tsh_pbank[0], R.tsh_pbit[0]));
        cand(c, &n, 20, "Solder bridge between neighbouring pins at the TMU");
        cand(c, &n, 10, "TMU chip");
    } else if (tex_cas_cands(c, &n, &why)) {
        tmu = 20;
    } else if (tex_bad_chip(&bank)) {
        why = R.texdata.pass ? "at 50 MHz one line of one texture DRAM fails, at 16 MHz it works"
                             : "texture errors in one DRAM bank only";
        tmu = tex_chip_cands(c, &n, bank);
    }
    g_rkn = 0;
    for (i = 0; i < n && i < 2; i++) { squeeze(g_rk[i], c[i].txt, 68); g_rkp[i] = c[i].pct; g_rkn++; }
    if (!n) {
        if (R.hung && !tests_failed())
            g_rk_none = "No ranking: the card hung before the tests were complete.";
        else if (R.warm_fb | R.warm_tex | R.warm_pic)
            g_rk_none = "No ranking: the tests pass, only the warm-up test finds errors.";
        else if (!tests_failed() && !test_names(1))
            g_rk_none = "Nothing found: the card passes every test MOJO2 can run.";
        else if (!tests_failed())
            g_rk_none = "No ranking: nothing has failed so far.";
        else
            g_rk_none = "No confident ranking for this pattern yet - see DIAGNOSIS.";
        out("  %s\n", g_rk_none);
    } else {
        out("  Because %s:\n", why);
        if (g_adj[0]) { out("  Weighed with:\n"); wrapout(g_adj + 2, 3, 74, 4); }
        for (i = 0; i < n; i++) outa(i == 0 ? A_WARN : A_NORM, "   %3d%%  %s\n", c[i].pct, c[i].txt);
    }
    /* most likely OK */
    {
        const char *it[12];
        static char fbok[60];
        double sf, sb, sd;
        int ni = 0, col;
        if (R.pci.pass && R.pcibus.ran && R.pcibus.pass) it[ni++] = "PCI interface";
        if (R.dacbus.ran && R.dacbus.pass) it[ni++] = "RAMDAC bus";
        fb_line_shares(&sf, &sb, &sd);
        if (R.fbirender.ran && R.fbi_wrong == 0 && sf < 0.15) it[ni++] = inside_fbi() ? "FBI rendering core" : "FBI core";
        if (inside_fbi()) it[ni++] = "PCI fingers + traces";
        if (R.tmuresp.ran && R.tmuresp.pass && R.tmucfg.ran && R.tmucfg.pass && tmu < 20) it[ni++] = "TMU";
        if (R.texaddr.ran && (R.texaddr.pass || tex_explained_by_fb()) && !tex_bad_chip(&bank) &&
            !R.warm_tex && !tex_slow_cas(&bank, &col)) it[ni++] = "texture memory";
        if (rp_readpath()) it[ni++] = "frame buffer DRAMs + DQ lines";
        else if (inside_fbi()) it[ni++] = "frame buffer DRAM chips";
        else if (R.fbdata.ran && (R.fb_err || !R.fbdata.pass)) {
            int first = 1;
            strcpy(fbok, "frame buffer ");
            for (l = 0; l < 4; l++)
                if (!(R.fb_s0[l] | R.fb_s1[l] | R.fb_xor[l])) {
                    if (!first) strcat(fbok, " + ");
                    strcat(fbok, fbchip(l));
                    first = 0;
                }
            if (!first) it[ni++] = fbok;
        }
        if (ni) {
            out("  Most likely OK:");
            col = 17;
            for (i = 0; i < ni; i++) {
                int len = (int)strlen(it[i]) + 2;
                if (col + len > 78) { out("\n                 "); col = 17; }
                out(" %s%s", it[i], i < ni - 1 ? "," : ".");
                col += len;
            }
            out("\n");
        }
    }
    outa(A_DIM, "  (Percentages are MOJO2's rule-of-thumb weights for this pattern, not\n"
                "   statistics from real repairs - yet.)\n");
}

void verdict(void)
{
    int n = 0, fbad = 0, common = 0, onechip = 0, inter = 0, sel = 0, selm = 0;
    FxU16 m[4], bits;
    int l, chip, bank, cas_hi = 0;

    hr("SUMMARY");
    sumline("PCI configuration", &R.pci);
    sumline("Init (3dfx sst1InitRegisters)", &R.init);
    sumline("DAC data bus D0-D7", &R.dacbus);
    sumline("PCI data lines AD2-AD27 (register)", &R.pcibus);
    sumline("Frame buffer data lines", &R.fbdata);
    sumline("Frame buffer address lines + cells", &R.fbaddr);
    sumline("Write path map (4b: formats, FIFO, FBI)", &R.wpath);
    sumline("Read path (4c: re-read, read swap)", &R.rpath);
    sumline("Whole frame buffer, every cell (4d)", &R.fbfull);
    sumline("FBI rendering + dither table", &R.fbirender);
    sumline("TMU answers (delivers pixels)", &R.tmuresp);
    sumline("TMU constant output (TF all-0/all-1)", &R.tmuconst);
    sumline("TMU config readback", &R.tmucfg);
    sumline("TMU memory sizing (3dfx)", &R.texsize);
    sumline("Texture memory data lines", &R.texdata);
    sumline("Texture memory address lines + cells", &R.texaddr);
    sumline("Texture cells via good FB bits (x=0+1)", &R.texgood);
    sumline("TF bus 8-bit colour + alpha", &R.tf);
    sumline("FT/TF delay sweep", &R.ftsweep);
    sumline("Clock sweep 16-55 MHz", &R.clk);
    if (R.hung) outa(A_FAIL, "  STOPPED in section %s (%s): the card hung. [ -- ] = not run\n",
                     R.hung_sec, R.hung_name);
    out("  timeouts: pipeline %lu, 3dfx idle loops %lu, delay scans %lu (expected)\n",
        g_timeouts, (unsigned long)sst1HangCount, R.scan_timeouts);

    /* CPU-written data fails, FBI-drawn data / slower PCI writes do not */
    g_pciw = R.pt_ran && R.pt_e0 > 100 && R.pt_e1 * 5 < R.pt_e0;
    /* not with aliasing: cells that share data fail for CPU data and read back
       clean for FBI-drawn stripes (the same in every row) all by themselves */
    g_pcic = !g_pciw && R.pt_ran && R.pt_e0 > 100 && R.pt_erd == 0 && !pt_ramp_major() &&
             !fbi_drawn_fails_4b() && !fb_aliasing();
    health_report();

    hr("DIAGNOSIS");
    g_dn = 0;
#define D(...) diag_item(&n, __VA_ARGS__)
    if (R.pci.ran && !R.pci.pass && pci_bus < 0 && !R.pci_ndev) {
        D("No PCI device answered at all, not even the chipset: MOJO2 could not\n"
          "     read PCI configuration space. Run it from plain DOS (no EMM386/QEMM,\n"
          "     not from Windows). The card has not been tested.\n");
        return;
    }
    if (R.pci.ran && !R.pci.pass && pci_bus < 0 && R.pci_other_id && !R.pci_near_bits) {
        D("The 3dfx card in this PC is a %s (%04lx:%04lx), not a\n"
          "     Voodoo Graphics (Voodoo1, 121A:0001). MOJO2 is made for the Voodoo1\n"
          "     only: it has not tested this card, and nothing here says that the\n"
          "     card is faulty.\n"
          "     If a Voodoo1 is in the PC as well, it does not answer on the PCI bus\n"
          "     at all: check its seating, clean the gold fingers, try another slot.\n",
          pci_other_name(), (unsigned long)(R.pci_other_id & 0xFFFF),
          (unsigned long)(R.pci_other_id >> 16));
        return;
    }
    if (R.pci.ran && !R.pci.pass && pci_bus < 0 && R.pci_near_bits) {
        FxU32 x = R.pci_near_id ^ 0x0001121AUL;
        char lst[120];
        int ad;
        lst[0] = 0;
        for (ad = 0; ad < 32; ad++)
            if ((x >> ad) & 1)
                sprintf(lst + strlen(lst), "%sAD%d (finger %s, FBI pin %d)", lst[0] ? ", " : "",
                        ad, pci_pin(ad), pci_fbi_pin(ad));
        D("The card answers, but its ID reads %04lx:%04lx instead of 121A:0001: a\n"
          "     PCI AD line is broken between the slot and the FBI: %s.\n"
          "     Check the finger, the trace, any series resistor and the joint at\n"
          "     the FBI pin. Nothing else can be tested until the ID reads right.\n",
          (unsigned long)(R.pci_near_id & 0xFFFF), (unsigned long)(R.pci_near_id >> 16), lst);
        sprintf(g_dsum[g_dn - 1], "Card answers with ID %04lx:%04lx, not 121A:0001: broken PCI line %.80s",
                (unsigned long)(R.pci_near_id & 0xFFFF), (unsigned long)(R.pci_near_id >> 16), lst);
        return;
    }
    if (R.pci.ran && !R.pci.pass && pci_bus < 0) {
        D("The Voodoo does not answer on the PCI bus at all (%d other device(s) do,\n"
          "     so the PC's PCI access works). No other test could run: every part\n"
          "     except the PCI path is 'not tested', not 'failed'. The FBI ignores\n"
          "     configuration cycles. Check, card in the slot unless noted:\n"
          "     - seating, clean gold fingers, another slot or PC\n"
          "     - +5V on the card; after a few minutes the FBI should be warm\n"
          "     - PCI CLK: finger B16 -> FBI pin 209 (33 MHz at the pin)\n"
          "     - RST#: finger A15 -> buffer gate -> FBI pin 11, high after boot;\n"
          "       measure both sides of the gate\n"
          "     - card out: IDSEL A26 -> FBI 224, FRAME# A34 -> 236, IRDY# B35 -> 237,\n"
          "       TRDY# A36 -> 238, DEVSEL# B37 -> 239, STOP# A38 -> 1, PAR A43 -> 2,\n"
          "       C/BE0-3# A52 -> 15, B44 -> 4, B33 -> 235, B26 -> 222\n"
          "     Then reflow the FBI's PCI-side pins.\n", R.pci_ndev);
        sprintf(g_dsum[g_dn - 1], "The Voodoo does not answer on the PCI bus at all; nothing else could "
                "be tested. Check 5V, PCI CLK, RST#, IDSEL/FRAME#.. (DIAGNOSIS)");
        return;
    }
    if (R.pci.ran && !R.pci.pass && R.pci_nobar) {
        D("The BIOS gave the Voodoo no memory address (BAR0 is 0), so nothing on the\n"
          "     card could be tested. That is usually the PC, not the card:\n"
          "     - BIOS setup: set \"PnP OS installed\" to No (with Yes, some BIOSes\n"
          "       leave the address to Windows)\n"
          "     - or let the BIOS reset its PCI configuration data, try another slot\n"
          "     If that changes nothing: the address is held in PCI AD24-AD31, and a\n"
          "     line among them that cannot carry a 1 looks the same (fingers %s %s\n"
          "     %s %s %s %s %s %s).\n", pci_pin(24), pci_pin(25), pci_pin(26), pci_pin(27),
          pci_pin(28), pci_pin(29), pci_pin(30), pci_pin(31));
        return;
    }
    if (R.pci.ran && !R.pci.pass) {
        D("The Voodoo is not usable on the PCI bus. Check seating, the gold fingers,\n"
          "     the 5V supply on the card and the PCI series resistors.\n");
        return;
    }
    if (R.init.ran && !R.init.pass) {
        if (sst1HangCount)
            D("The FBI never goes idle during 3dfx init: FBI clock (oscillator/DAC PLL),\n"
              "     FBI power pins or a frame buffer DRAM holding the bus.\n");
        if (R.dac_type > 2)
            D("3dfx init could not detect the RAMDAC: DAC data lines D0-D7, DAC power,\n"
              "     RD/WR strobes from the FBI.\n");
        if (!n) D("3dfx init failed. See M2INIT.LOG for the exact step.\n");
        return;
    }
    if (R.hung) {
        if (R.hung == HANG_DEAD)
            D("The card stopped answering in section %s (%s). It stays busy,\n"
              "     also after a reset; everything after that was skipped.\n", R.hung_sec, R.hung_name);
        else
            D("The card hangs again and again, last in section %s (%s).\n"
              "     A reset brings it back; MOJO2 stopped after %.0f s of waiting.\n",
              R.hung_sec, R.hung_name, g_waited);
        out((R.hung_stat & (SST_FBI_BUSY | SST_TMU_BUSY)) == SST_TMU_BUSY
            ? "     Only the TMU is busy: TMU clock (pin 186), reset (pin 208), supply, and\n"
              "     the bus between FBI and TMU.\n"
            : "     The FBI is busy: its clock and supply, its solder joints, or a frame\n"
              "     buffer DRAM that holds the bus. Does a chip get very hot?\n");
        if (R.hung == HANG_DEAD)
            out("     Switch the PC off and on before the next run. If it stops later on a\n"
                "     cold card, heat plays a part: cool one chip after the other.\n");
    }
    if (R.pci_status_after & 0x8000)
        D("PCI parity errors were detected: a PCI AD/PAR line is marginal.\n");
    if (R.dacbus.ran && !R.dacbus.pass)
        D("DAC data bus fault (masks above): D0-D7 between FBI and RAMDAC. Two\n"
          "     DAC registers were walked (address + pixel mask); the masks are the\n"
          "     bits wrong in both, i.e. on the lines, not one odd register.\n");

    if (rp_readpath()) {
        int v, i;
        char lst[80];
        lst[0] = 0;
        for (v = 0; v < R.rp_nv && v < 3; v++)
            sprintf(lst + strlen(lst), "%sFB-%c bit %d", v ? ", " : "", 'A' + (R.rp_vb[v] >> 4), R.rp_vb[v] & 15);
        i = R.rp_nv ? ((R.rp_vb[0] >> 4) & 1) * 16 + (R.rp_vb[0] & 15) : 0;
        D("The frame buffer holds the RIGHT data: the error is made on the way OUT.\n"
          "     Read back through the FBI's word swap / byte swizzle (section 4c), the\n"
          "     failing memory bits (%s) come back clean on\n"
          "     their new AD lines, while AD%d now fails on whatever bit it carries.\n",
          lst, i);
        sprintf(g_dsum[g_dn - 1], "READ path: memory holds the right data, PCI AD%d fails on every LFB "
                "read whatever bit it carries (4c read swap)", i);
        out("     %s"
            "     Every 'memory side' finding of sections 4, 4b, 5 and 7 read its data\n"
            "     back through this path, so they describe this read fault too\n"
            "     (the DRAMs, DQ lines and FBI memory pins are not proven faulty).\n"
            "     The wrong value %s.\n",
            R.pcibus.ran && R.pcibus.pass
                ? "Register READS on that AD line pass (3b), so slot, finger and trace\n"
                  "     carry it: the fault is inside the FBI - its LFB read data path.\n" : "",
            R.rp_flip >= 0.5 ? "changes from read to read (decided anew at every read)"
                             : "is mostly the same in every read");
        if (R.pcibus.ran && R.pcibus.pass)
            out("     What is left: the FBI chip (swap from a donor). Before that, one\n"
                "     cheap check in another PC, and a reflow of the FBI's PCI pins.\n");
        else
            out("     3b also fails: measure that AD line (finger %s -> FBI) first.\n", pci_pin(i));
        common = 1;
    }
    sel = rp_readpath() ? SEL_NONE : fb_select_fault(&selm);
    if (sel) {
        int l, k = 0;
        char nm[40];
        nm[0] = 0;
        for (l = 0; l < 4; l++) if ((selm >> l) & 1) sprintf(nm + strlen(nm), "%s%s", k++ ? " + " : "", fb_name(l));
        if (sel == SEL_ADDR)
            D("Frame buffer address fault only in %s:\n"
              "     cells there hold the data of other cells, the other chips are fine.\n", nm);
        else if (sel == SEL_DEAD)
            D("Frame buffer DRAM %s never answer%s:\n"
              "     every bit of every cell is wrong, the other chips are fine.\n", nm, k > 1 ? "" : "s");
        else
            D("Frame buffer DRAM %s: bits %s never answer,\n     the other byte is fine.\n",
              nm, sel == SEL_LOW ? "0-7" : "8-15");
        select_text(sel, selm);
        common = 1;
    }
    if (!sel && fbi_drawn_fails_4b() && R.wp_class == WPC_MEMSIDE_DRAM && !rp_readpath()) {
        int l, b, shown = 0;
        FxU16 m[4];
        char nm[80];
        for (l = 0; l < 4; l++) m[l] = (FxU16)(R.gb_chip[l] | R.ff_chip[l] | R.wp_pos[0][l]);
        D("The FBI's OWN writes fail on the same bits as CPU data: exact Gouraud\n"
          "     bands %lu of %lu wrong, single-pixel fills %lu of %lu (4b). And\n"
          "     the error stays on the same memory bit whatever PCI AD line carries\n"
          "     it (565, 555, 888 formats). So the PCI side and the FBI's input are\n"
          "     fine: the data goes wrong between the FBI and the DRAM cells.\n",
          R.gb_e, R.gb_n, R.ff_e, R.ff_n);
        out("     (Section 4's stripes / ramps could not see this: the stripes keep the\n"
            "     bit pairs equal, the ramps are only compared with themselves.)\n"
            "     The data lines involved:\n");
        strcpy(g_dsum[g_dn - 1], "DRAM side, FBI-drawn data fails too:");
        for (l = 0; l < 4; l++)
            for (b = 15; b >= 0; b--)
                if (((m[l] >> b) & 1) && shown < 6) {
                    fb_dq_name(l, b, nm);
                    out("       FB-%c bit %d  %s\n", 'A' + l, b, nm);
                    if (shown < 2) {
                        char sh[60];
                        fb_dq_short(l, b, sh);
                        strcat(g_dsum[g_dn - 1], shown ? ", " : " ");
                        strcat(g_dsum[g_dn - 1], sh);
                    }
                    shown++;
                }
        for (l = 0; l < R.ia_n; l++)
            if (R.ia_line[l] == LINE_OPEN) {
                out("     FB-%c bit %d carries NO DATA: it reads 1 in %.0f%% of the cases, whatever was\n"
                    "     written. So it is open somewhere (joint, trace, via, resistor array) or\n"
                    "     a pin of the FBI or the DRAM is dead - not a leak to another line.\n",
                    'A' + (R.ia_v[l] >> 4), R.ia_v[l] & 15, R.ia_r0[l] * 100);
                strcat(g_dsum[g_dn - 1], ". It carries NO DATA: open line or dead pin");
                break;
            }
        {   /* partner lines from the line interaction: where a leak could be */
            int v, np = 0;
            for (v = 0; v < R.ia_n; v++)
                if (R.ia_p[v] >= 0 && np < 2) {
                    fb_dq_name(R.ia_p[v] >> 4, R.ia_p[v] & 15, nm);
                    if (!np) out("     Partner line(s) the failing bit depends on:\n");
                    out("       FB-%c bit %d  %s\n", 'A' + (R.ia_p[v] >> 4), R.ia_p[v] & 15, nm);
                    np++;
                }
        }
        if (fb_part_of_chip(&l, &b))
            out("     But only a part of that DRAM fails, see below: the line itself is fine.\n");
        else if ((g_replaced & RP_FBDRAM) && (g_reworked & RW_FBIPINS))
            out("     The DRAMs were already replaced and the FBI pins reflowed (MOJO2.CFG),\n"
                "     and the fault is the same. Left before swapping the FBI: card OUT,\n"
                "     diode mode and resistance of each failing FBI pin against GND, VCC\n"
                "     and its neighbours, compared with the same bit of a healthy chip.\n"
                "     Alike -> the FBI itself (swap from a donor);\n"
                "     a lower reading only on the failing net -> leak, clean under the FBI.\n");
        else if (g_replaced & RP_FBDRAM)
            out("     The DRAMs were already replaced (MOJO2.CFG) and the fault is the same:\n"
                "     not the chips. Card OUT: resistance between each failing FBI pin and\n"
                "     its partner pin above (and its neighbours), compared with the same\n"
                "     pair of a healthy chip - many MOhm is normal, a lower reading only\n"
                "     here = leak (clean under / around the FBI). Then reflow those FBI\n"
                "     pins. If both are clean: the FBI itself (swap from a donor).\n");
        else
        out("     Order of work: reflow these DRAM pins (and look at them under the\n"
            "     microscope), rerun. Then diode/resistance of each line against the\n"
            "     same pin on a healthy chip. If they measure alike and reflow does\n"
            "     not help: swap or replace the DRAM - if the fault moves with the\n"
            "     chip it is the DRAM, if it stays at that place it is the trace / via /\n"
            "     FBI pin, or that pin's cell inside the FBI: on the one repaired card\n"
            "     with this pattern it was the FBI (docs/REPAIRS.md).\n");
        common = 1;
    }
    if (sel) ;
    else if (R.rpath.ran && !rp_readpath() && R.rp_nv &&
        (R.rp_class == RPC_MEM_READ || R.rp_class == RPC_MEM_STORED || R.rp_class == RPC_MEM_MIXED) &&
        R.wpath.ran && R.wp_class != WPC_MEMSIDE_DRAM && R.wp_class != WPC_MEMSIDE_FBI &&
        R.wp_class != WPC_NONE && R.wp_class != WPC_UNCLEAR) {
        if (R.rp_class == RPC_MEM_STORED)
            D("Section 4c: the read path is fine. Read back with the FBI's word swap /\n"
              "     byte swizzle the error stays on the memory bit, and every read gives\n"
              "     the same wrong value: it is stored wrong, as section 4b found on the\n"
              "     way IN.\n");
        else
            D("Section 4c: the error stays on the memory bit but changes from read to\n"
              "     read, while section 4b finds it on the way IN: possibly two effects\n"
              "     (compare with the DQ line of that bit).\n");
    } else if (R.rpath.ran && !rp_readpath() && R.rp_nv &&
        (R.rp_class == RPC_MEM_READ || R.rp_class == RPC_MEM_STORED || R.rp_class == RPC_MEM_MIXED)) {
        D("Section 4c confirms the memory side: read back with the FBI's word swap /\n"
          "     byte swizzle, the error stays on the memory bit, not on the AD line.\n"
          "     %s\n",
          R.rp_class == RPC_MEM_READ
              ? "The stored value is RIGHT, it changes from read to read: the bit is\n"
                "     misread - DRAM output, the DQ line (joint, via, leak to a neighbour)\n"
                "     or the FBI's memory INPUT of that bit."
              : R.rp_class == RPC_MEM_STORED
              ? "Every read gives the same wrong value: nothing random on the read.\n"
                "     Stored wrong (FBI memory OUTPUT, the DQ line during the write, the\n"
                "     cells) or misread the same way every time (see the value map)."
              : "Partly stored wrong, partly misread: the DQ line itself (leak, joint)\n"
                "     in both directions.");
        if (g_replaced & RP_FBDRAM)
            out("     The DRAMs are new (MOJO2.CFG): the FBI side of those lines is left.\n");
    }
    if (!sel && R.rpath.ran && R.rv_n) {
        static const char *kd[] = { "", "is DETERMINISTIC: the same values fail every time\n"
                                        "     (decided by the data, nothing random)",
            "is decided by the data AND by the pixels around it",
            "is decided when the word is WRITTEN, at random (reads agree)",
            "is decided at every READ, at random (re-reads of a value differ)",
            "is partly fixed by the data, partly random",
            "is decided by the PLACE in memory, not by the value: cells or\n"
            "     addresses of that DRAM" };
        int k = 0, pb = R.rv_ib[0][0];
        double p0 = rate_pct(R.rv_f0[k]), p1 = rate_pct(R.rv_f1[k]);
        D("Value map (4c, all 65536 values in FB-%c): bit %d fails for %lu values\n"
          "     (%.0f%% of 0s, %.0f%% of 1s - %s). The result\n"
          "     %s.\n",
          'A' + (R.rv_vb[k] >> 4), R.rv_vb[k] & 15, R.rv_fail[k], p0, p1,
          p1 >= 97 && p0 <= 3 ? (R.rv_ctx[k] < 0.9 ? "always 0 if the other chip is 0000" : "STUCK LOW") :
          p0 >= 97 && p1 <= 3 ? (R.rv_ctx[k] < 0.9 ? "always 1 if the other chip is 0000" : "STUCK HIGH") :
          "not stuck high or low",
          kd[R.rv_kind[k] < 7 ? R.rv_kind[k] : 5]);
        if (R.rv_pdiff[k] >= 0.95) {
            char more[200];     /* the longest text below is 173 characters */
            more[0] = 0;
            if (R.rv_pfrac[k] >= 0.97) strcpy(more, " A hard short between the two lines.");
            else if ((R.rv_kind[k] == RV_DET || R.rv_kind[k] == RV_CTX) && R.rv_spread[k] >= 5)
                sprintf(more, " Which of them fail depends on %d more\n"
                        "     bits (%s): a marginal level (weak driver / leak plus\n"
                        "     supply or ground bounce), not a hard short.", R.rv_spread[k],
                        R.rv_phi[k] > R.rv_plo[k] * 1.5 ? "worse when many are 1" :
                        R.rv_plo[k] > R.rv_phi[k] * 1.5 ? "worse when many are 0" : "no clear direction");
            else if (R.rv_kind[k] == RV_DET || R.rv_kind[k] == RV_CTX)
                sprintf(more, " Which of them fail depends on further\n"
                        "     bits (%d and %d have the most say): not a hard short.",
                        R.rv_ib[k][1], R.rv_ib[k][2]);
            out("     It fails only where bit %d holds the other value; of those values\n"
                "     %.0f%% fail.%s\n", pb, R.rv_pfrac[k] * 100, more);
        }
        if (R.rv_n > 1 && R.rv_kind[1] == R.rv_kind[0])
            out("     FB-%c bit %d behaves the same way.\n", 'A' + (R.rv_vb[1] >> 4), R.rv_vb[1] & 15);
    }
    {   /* 2.6: the same failure signature on two separate chips */
        int k1, k2;
        if (!sel && R.rpath.ran && !rp_readpath() && rv_same_signature(&k1, &k2)) {
            int fp1 = fb_fbi_pin(R.rv_vb[k1] >> 4, R.rv_vb[k1] & 15);
            int fp2 = fb_fbi_pin(R.rv_vb[k2] >> 4, R.rv_vb[k2] & 15);
            D("Same failure in two separate DRAMs: %s and %s, bit %d.\n"
              "     Both fail only when bit %d of the pixel has a certain value (value map).\n"
              "     Different chips, different traces, FBI pins %d and %d: two independent\n"
              "     board defects rarely look this alike. What both lines share is the FBI\n"
              "     (its memory I/O cells) and its supply. A hint, not a proof.\n",
              fb_name(R.rv_vb[k1] >> 4), fb_name(R.rv_vb[k2] >> 4), R.rv_vb[k1] & 15,
              R.rv_ib[k1][0], fp1, fp2);
            sprintf(g_dsum[g_dn - 1], "Same failure in 2 DRAMs: FB-%c + FB-%c bit %d, both decided by bit %d "
                    "- hints at the FBI", 'A' + (R.rv_vb[k1] >> 4), 'A' + (R.rv_vb[k2] >> 4),
                    R.rv_vb[k1] & 15, R.rv_ib[k1][0]);
            if (rv_deciders_far(k1))
                out("     The deciding bits (%d, %d, %d) are not neighbour pins of the failing\n"
                    "     line, at the FBI or at the DRAM: not a bridge to a neighbour.\n",
                    R.rv_ib[k1][0], R.rv_ib[k1][1], R.rv_ib[k1][2]);
            if (g_cold == COLD_NOCHANGE)
                out("     Freeze spray changed nothing (MOJO2.CFG): cracked joints, vias and\n"
                    "     leaks through residue usually react to cold; a damaged cell does not.\n");
        }
    }
    g_ramp = 0;
    if (!sel && R.pt_ran && R.pt_e0 > 100 && pt_ramp_major() && !g_pciw && !common) {
        D("The FBI's OWN writes fail as well (%lu errors in Gouraud ramps, where\n"
          "     the two chips of a memory word hold different values), while fills\n"
          "     and stripes (both equal) are clean and an extra PCI wait state\n"
          "     changes nothing. So it is NOT the PCI bus: the FBI -> DRAM data lines\n"
          "     of the failing bits are disturbed while a word is WRITTEN.\n", R.pt_eramp);
        out("     Reads are fine (FBI-drawn stripes read back clean).\n"
            "     Look at those DQ lines between FBI and DRAM: DRAM pins, the traces\n"
            "     and vias, series resistor packs if any, and the FBI pins. Compare\n"
            "     resistance/diode readings of the failing DQ net with the same bit\n"
            "     of a healthy chip, and measure between the failing nets.\n");
        g_ramp = 1;
        common = 1;
    }
    g_adlist[0] = 0; g_ad0 = -1;
    pci_pair();
    if (sel) ;
    else if (g_pcic && g_pa >= 0) {
        common = 1;
        D("CPU-written pixels fail (%lu of %lu), FBI-drawn ones are (almost)\n"
          "     clean. In the CPU data, bit %d of the %s pixel takes the value of\n"
          "     bit %d of the same pixel = PCI AD%d follows AD%d (one 32-bit write).\n",
          R.pt_e0, R.pt_n, g_pa & 15, g_pa >= 16 ? "odd" : "even", g_pb & 15, g_pa, g_pb);
        out("     The DRAMs are fine: the FBI fills colours where those two bits differ\n"
            "     (00FF00 = 07e0, 0000FF = 001f) and they read back clean.\n"
            "     Extra PCI write wait state: %lu -> %lu errors (%s).\n",
            R.pt_e0, R.pt_e1, R.pt_e1 * 5 < R.pt_e0 ? "helps: timing" : "no help");
        if (R.pt_eiso * 15 < R.pt_e0)
            out("     Single, separated writes are clean: it only happens on back-to-back\n"
                "     writes at full speed (coupling between the two lines).\n");
        else
            out("     Even single, separated writes fail: not a speed / crosstalk effect.\n");
        if (inside_fbi()) {
            out("     The copper is NOT the problem: register writes with AD%d != AD%d\n"
                "     arrive fine (3b, %d writes through the same pins and traces), and\n"
                "     section 4b shows where the bit is lost: %s.\n",
                g_pa, g_pb, 3052, wpc_where());
            out("     Measuring fingers %s / %s or reflowing the FBI pins will not fix\n"
                "     it. What is left: the FBI chip itself (swap it from a donor card),\n"
                "     after one cheap check with another PC / chipset.\n",
                pci_pin(g_pa), pci_pin(g_pb));
        } else {
            out("     Where: AD%d = finger %s, AD%d = finger %s. With the card OUT measure\n"
                "     resistance between those two fingers and compare with another pair\n"
                "     (e.g. AD21 %s / AD17 %s). Follow both traces to the FBI: where they\n"
                "     run side by side, vias, corrosion; reflow/clean the FBI pins.\n",
                g_pa, pci_pin(g_pa), g_pb, pci_pin(g_pb), pci_pin(21), pci_pin(17));
            out("     Scope AD%d and AD%d at the FBI while the live monitor (S -> 9) runs.\n",
                g_pa, g_pb);
        }
        out("     Texture writes use the same path: the same bit fails in texture memory.\n");
        if (R.pt_eramp)
            out("     FBI-drawn ramps had %lu errors (~%lux rarer): a second, intermittent\n"
                "     effect. If the card also changes with heat or flexing, look for a\n"
                "     cracked joint / via (S -> 9 + gentle pressure or hot air).\n",
                R.pt_eramp, pt_ratio());
    } else if (g_pciw || g_pcic) {
        int b, k = 0;
        for (b = 0; b < 32; b++) {
            FxU16 la = (FxU16)(R.fb_xor[b < 16 ? 0 : 1] | R.fb_s0[b < 16 ? 0 : 1] | R.fb_s1[b < 16 ? 0 : 1]);
            FxU16 lb = (FxU16)(R.fb_xor[b < 16 ? 2 : 3] | R.fb_s0[b < 16 ? 2 : 3] | R.fb_s1[b < 16 ? 2 : 3]);
            if (((la | lb) >> (b & 15)) & 1) {
                if (k++ < 4) sprintf(g_adlist + strlen(g_adlist), "%sAD%d", k > 1 ? ", " : "", b);
                if (g_ad0 < 0) g_ad0 = b;
            }
        }
        if (!k) strcpy(g_adlist, "AD line");
        common = 1;
        if (g_pciw)
            D("Frame buffer errors drop from %lu to %lu when the card gets ONE extra\n"
              "     PCI clock per write (fbiInit1 write wait state, SST_SLOWPCIWR).\n",
              R.pt_e0, R.pt_e1);
        else
            D("Data the FBI draws by itself reads back clean (also through PCI reads),\n"
              "     data the CPU writes does not (%lu wrong of %lu).\n", R.pt_e0, R.pt_n);
        out("     The DRAMs store and return these bits fine: the CPU->card WRITE path\n"
            "     is marginal. The failing pixel bits map to PCI %s%s%s.\n"
            "     %s"
            "     Texture writes use the same lines, which is why texture memory\n"
            "     shows the same bit.\n"
            "     With the card OUT: diode/resistance from that edge finger to GND\n"
            "     and to its neighbours, compared with a healthy AD finger; clean the\n"
            "     fingers and the area around the trace/via; reflow its FBI pin.\n"
            "     Scope it (live monitor S -> 9 keeps writing): slow, rounded rising\n"
            "     edges compared with a neighbour line = found.\n"
            "     Workaround for games meanwhile: SET SST_SLOWPCIWR=1\n",
            g_adlist, g_ad0 >= 0 ? " = edge finger " : "", g_ad0 >= 0 ? pci_pin(g_ad0) : "",
            g_pciw ? "A line that cannot rise in time turns written 1s into 0s.\n"
                   : "An extra wait state does not help: a leak or bad joint, not speed.\n");
    }

    /* a failing bit that depends on another data line = two lines interfere */
    {
        int v, pcibad = (R.pcibus.ran && !R.pcibus.pass && R.pci_ka >= 0) || g_pciw || g_pcic ||
                        rp_readpath() || sel;
        for (v = 0; v < R.ia_n && !pcibad; v++)
            if (R.ia_p[v] >= 0) {
                int a = R.ia_v[v] >> 4, b = R.ia_v[v] & 15, c = R.ia_p[v] >> 4, d = R.ia_p[v] & 15;
                inter = 1; common = 1;
                D("Frame buffer FB-%c bit %d is wrong %.0f%% of the time when FB-%c bit %d\n"
                  "     holds a different value, and %.1f%% when both are equal.\n",
                  'A' + a, b, R.ia_rd[v] * 100, 'A' + c, d, R.ia_rs[v] * 100);
                if (a != c)
                    out("     Data stored in ONE chip cannot depend on another chip, so the two\n"
                        "     data lines leak into each other: %s I/O%d <-> %s I/O%d\n",
                        fbchip(a), fb_io(a, b), fbchip(c), fb_io(c, d));
                else
                    out("     Two data lines of the SAME chip leak into each other:\n"
                        "     %s I/O%d <-> I/O%d (pins, traces or vias next to each other?)\n",
                        fbchip(a), fb_io(a, b), fb_io(c, d));
                if (card_traced() < 2)
                    out("     (assuming the bits are wired to the same I/O numbers; confirm with\n"
                        "     scope menu S -> 0).\n");
                out("     With the card OUT: resistance between those two pins (compare with\n"
                    "     the same pair of a healthy chip), look for residue / bridges along\n"
                    "     both traces and their vias, reflow both joints.\n");
                if (!fbchip_sure(a)) out("     Chip names: choose the card in menu C (W), or find the chips with scope\n"
                                        "     menu S -> 4 and store them with S -> L.\n");
                break;
            }
    }

    /* errors in one buffer of one DRAM = a part of that chip */
    if (R.fbaddr.ran && R.fb_err && !inter && !g_pciw && !g_pcic && !g_ramp) {
        int bbest = 0, pbest = 0;
        if (fb_part_of_chip(&pbest, &bbest)) {
            char bl[24];
            bits16(bl, R.fb_bufmask[bbest][pbest]);
            onechip = 1;
            D("Frame buffer: the errors are all in ONE DRAM, %s, and only in\n"
              "     the %s buffer, bits %s. The other buffer uses the same\n"
              "     chip and the same data lines without errors, so the FBI, the lines and\n"
              "     the data pins are OK: a part of that DRAM is bad.\n",
              fb_name(pbest), bbest ? "back" : "front", bl);
            out("     Next: replace that DRAM. Before that, look at its address, RAS and CAS\n"
                "     pins (a bad joint there can hit a part of the chip only) and use the\n"
                "     live monitor (scope menu S -> 9) with freeze spray / hot air on it.\n");
            if (R.tmuconst.ran && !R.tmuconst.pass && (R.const_wrong & ~R.fb_bufmask[bbest][pbest]) == 0)
                out("     The TMU 'wrong bits' and the texture errors are the SAME bit: TMU\n"
                    "     output is drawn into that buffer and read back from it. The TMU\n"
                    "     and texture memory are not proven faulty.\n");
        }
    }

    /* one CPU->Voodoo data line explains several failures? */
    if (!onechip && !inter && !g_pciw && !g_pcic && !g_ramp && !rp_readpath()) {
        int va = -1, dr = -1, why = 0;
        if (R.pcibus.ran && !R.pcibus.pass && R.pci_ka >= 0) { va = R.pci_ka; dr = R.pci_jb; why = 1; }
        else if (R.fb_ka >= 0 && R.fb_ka == R.tx_ka && R.fb_jb == R.tx_jb) { va = R.fb_ka; dr = R.fb_jb; why = 2; }
        else if (R.fb_ka >= 0 && R.tx_ka < 0 && R.texaddr.pass) { va = -1; }
        if (va >= 0) {
            common = 1;
            D("ONE data line explains the memory, texture and dither failures:\n"
              "     bit %d of every 32-bit word written by the CPU takes the value of\n"
              "     bit %d (%s).\n"
              "     That is PCI AD%d being pulled by AD%d: a leaky bridge (corrosion\n"
              "     residue, flux, a cracked via) between the two lines.\n",
              va, dr, why == 1 ? "seen directly in the PCI register test"
                              : "same in frame buffer AND texture memory",
              va, dr);
            out("     The DRAM chips and the TMU are probably fine: everything the CPU writes\n"
                "     (pixels, texels, colour registers) passes these lines first. That is\n"
                "     also why the dither table and the TMU config readback fail.\n"
                "     Where: edge fingers AD%d = %s, AD%d = %s, their traces/vias to the\n"
                "     FBI and the FBI pins. With the card OUT, measure resistance between\n"
                "     the two fingers (should be open / many MOhm), compare with other pairs.\n"
                "     Also try another PCI slot to rule out the motherboard.\n",
                va, pci_pin(va), dr, pci_pin(dr));
            if (va >= 16)
                out("     (In pixels: bit %d of the ODD pixel, FB-B + FB-D, in 565 colour %s.)\n",
                    va - 16, va - 16 >= 11 ? "red" : va - 16 >= 5 ? "green" : "blue");
            else
                out("     (In pixels: bit %d of the EVEN pixel, FB-A + FB-C.)\n", va);
        }
    }

    /* 2.7: nearly every bit of every chip wrong = the whole memory bus */
    if (!sel && R.wpath.ran && R.wp_class == WPC_WHOLEBUS) {
        int v, up = 0, dn = 0;
        for (v = 0; v < R.ia_n; v++) {
            if (R.ia_r0[v] > 5 * R.ia_r1[v] + 0.02) up++;
            if (R.ia_r1[v] > 5 * R.ia_r0[v] + 0.02) dn++;
        }
        D("Nearly every frame buffer bit fails in every chip, for CPU-written and\n"
          "     FBI-drawn data: the whole memory bus, not one line or chip.%s\n",
          up && !dn ? "\n     Only 0s come back as 1 (FFFF writes are clean): something else\n"
                      "     drives 1s onto the bus while a word is read - typical of a second\n"
                      "     DRAM bank or chip answering a read meant for another one." : "");
        if (R.fb_mb_3dfx == 4)
            out("     This is a 4 MB board (two banks)%s. Compare a run with\n"
                "     /NOBANK, check the upper-bank RAS / CAS / OE wiring (add-on boards and\n"
                "     mods), and run once with the upper bank removed if you can.\n",
                g_fb_banked ? ", tested with DRAM banking on like games" : ", tested with banking OFF");
        sprintf(g_dsum[g_dn - 1], "Whole memory bus fails (nearly every bit, every chip)%s",
                R.fb_mb_3dfx == 4 ? " - 4 MB board: check the second bank" : "");
        common = 1;
    }
    /* 2.8: section 4d - memory beyond section 4 */
    if (R.fbfull.ran && !R.fbfull.pass && !common) {
        int k, first = -1, last = -1;
        for (k = 0; k < R.fm_nreg; k++) if (R.fm_reg_e[k]) { if (first < 0) first = k; last = k; }
        D("Whole frame buffer test (4d): %lu of %lu cells wrong, in %d-%d KB of the\n"
          "     address range (bits FB-A..D %04x %04x %04x %04x)%s.\n",
          R.fm_err, R.fm_n, first * 512, last * 512 + 511,
          R.fm_xor[0], R.fm_xor[1], R.fm_xor[2], R.fm_xor[3],
          fm_aliasing() ? "; cells hold other cells' data (aliasing)" : "");
        if (R.fbaddr.pass && R.fbdata.pass)
            out("     Section 4 (lower 1.83 MB) is clean: %s\n",
                R.fm_mb == 4 ? "look at the second bank (upper chips or\n"
                               "     add-on) and its RAS / CAS lines. With DRAM banking on both banks are\n"
                               "     interleaved, so the KB range does not tell which bank by itself." :
                               "the fault is in the part of the memory\n     only 4d reaches.");
        if (R.fbaddr.pass && R.fbdata.pass) common = 1;
    }
    /* frame buffer */
    for (l = 0; l < 4; l++) m[l] = (FxU16)(R.fb_s0[l] | R.fb_s1[l]);
    if (common || onechip) fbad = 1;
    if (onechip) common = 1;
    if (R.fbdata.ran && !R.fbdata.pass && !common) {
        fbad = 1;
        if (one_chip(m, &chip))
        {
            if (fbchip_sure(chip))
                D("Frame buffer DRAM %s (or its data traces): bits %04x wrong.\n",
                  fb_name(chip), m[chip]);
            else
                D("Frame buffer DRAM %s (or its data traces): bits %04x wrong.\n"
                  "     Which chip that is: choose the card in menu C (W), or find it with a\n"
                  "     multimeter (scope menu S -> C).\n", fb_name(chip), m[chip]);
        }
        else
            D("Frame buffer data lines wrong in several chips (%04x %04x %04x %04x),\n"
              "     see the per-bit classification in section 4.\n", m[0], m[1], m[2], m[3]);
    }
    if (R.fbaddr.ran && !R.fbaddr.pass && (R.fbdata.pass || fb_aliasing()) && !common) {
        fbad = 1;
        if (fb_aliasing())
            D("Frame buffer address fault: cells hold the data of other cells (aliasing,\n"
              "     see the bit list in section 4). An address or select line of the\n"
              "     frame buffer memory has no effect: MA lines, RAS/CAS and their series\n"
              "     resistors (RP17/RP18 on a Monster 3D), the FBI's address pins.\n"
              "     Every data bit looks wrong then; the data lines are not the problem.\n");
        else D("Frame buffer cell errors without a clear line pattern: weak DRAM or noise.\n");
    }
    if (R.fbirender.ran && !R.fbirender.pass && !fbad) {
        if (R.dither_dup)
            D("The FBI dither table is not unique. 3dfx's code needs this table to read the\n"
              "     TMU, so a perfectly good TMU looks dead then. FBI side!\n");
        else
            D("FBI rendering is wrong although its memory is fine: FBI core, FBI power,\n"
              "     or the FBI clock.\n");
    }

    /* TMU */
    if (R.tmuresp.ran && !R.tmuresp.pass) {
        D("The TMU does not deliver pixels to the FBI (%d timeouts, %d pixels\n"
          "     untouched). Check in this order: TMU clock pin 186 (16 MHz while MOJO2\n"
          "     runs, scope menu 'clock idle'), TMU reset pin 208, all TMU VCC pins\n"
          "     (15 27 31 43 58 73 78 96 109 116 128 140 143 153 163 173 183 187 203)\n"
          "     and GND, then the FT bus (FBI -> TMU commands) and the TF FIFO\n"
          "     handshake lines.\n",
          R.tmu_timeouts, R.tmu_untouched);
        out((g_reworked & RW_TMUPINS)
            ? "     Clock, reset and power are there? The TMU pins were already reflowed\n"
              "     (MOJO2.CFG), so what is left is the FBI side of the bus (FBI pins\n"
              "     131-179), a broken trace, or the TMU itself (swap from a donor).\n"
            : "     Clock, reset and power are there? Then reflow the TMU with fresh flux:\n"
              "     first the pins above, then the bus to the FBI (TMU pins 2-50).\n");
    } else if (R.tmuconst.ran && !R.tmuconst.pass && !common) {
        char b[24];
        bits16(b, R.const_wrong);
        D("The TMU answers, but even all-0 / all-1 arrive with wrong bits:\n"
          "     RRRRR GGGGGG BBBBB = %s\n"
          "     A bit that is always wrong = one open or shorted TF line (TMU -> FBI),\n"
          "     or the matching FT line if the TMU misreads its mode register.\n", b);
        link_reflow();
    } else if (R.tmucfg.ran && !R.tmucfg.pass && !common) {
        if (R.tf.ran && !R.tf.pass) {
            char a[10], b2[10], c[10], d[10];
            bits8(a, R.tf_c0); bits8(b2, R.tf_c1); bits8(c, R.tf_a0); bits8(d, R.tf_a1);
            D("The 8-bit TF path has errors (colour 0:%s 1:%s, alpha 0:%s 1:%s).\n"
              "     That is exactly why the config readback fails.\n", a, b2, c, d);
            link_reflow();
        } else if (R.cfg_ok_runs) {
            D("The config readback is unstable: marginal FBI<->TMU link (clock edge,\n"
              "     decoupling near the TMU, a cracked joint). See the delay sweep.\n");
            link_reflow();
        } else
            D("Config readback fails while constants pass: TMU strap pins / TF lines that\n"
              "     only matter for non-constant values. Check the TF walking test.\n");
    }

    /* 2.10: shorted texture DRAM data pins, named by pin */
    if (R.tsh_n && R.tmuresp.pass && !common && !tex_explained_by_fb()) {
        int i;
        for (i = 0; i < R.tsh_n; i++) {
            int pa = tex_dq_pin(R.tsh_bank[i], R.tsh_bit[i]), pb = tex_dq_pin(R.tsh_pbank[i], R.tsh_pbit[i]);
            int ia = tex_io(R.tsh_bank[i], R.tsh_bit[i]), ib = tex_io(R.tsh_pbank[i], R.tsh_pbit[i]);
            const char *kind = R.tsh_kind[i] == TSH_OR ? "both read 1 (1 wins)" :
                               R.tsh_kind[i] == TSH_AND ? "both read 0 (0 wins)" :
                               R.tsh_kind[i] == TSH_FOLLOW ? "one copies the other" : "mixed results";
            if (R.tsh_pbank[i] == R.tsh_bank[i])
            {
                int sure = txchip_sure(R.tsh_bank[i]);
                D("SHORTED PINS: %s, I/O%d and I/O%d (pins %d and %d) shorted.\n"
                  "     Texture DRAM %s.\n"
                  "     When the two are written differently, %s\n"
                  "     (%lu of %lu checked texels wrong).\n",
                  txchip(R.tsh_bank[i]), ia, ib, pa, pb, tex_bank_name(R.tsh_bank[i]), kind,
                  R.tsh_fail[i], R.tsh_diff[i]);
                if (sure == 2)
                    out("     Card OUT: ohms between pins %d and %d of %s, low = confirmed.\n", pa, pb,
                        txchip(R.tsh_bank[i]));
                else
                    out("     Card OUT: ohms between pins %d and %d on each texture DRAM; the chip\n"
                        "     that reads low is it.\n", pa, pb);
                out((pa - pb == 1 || pb - pa == 1) ? "     Neighbouring pins: look for a solder bridge or a lifted pad UNDER it.\n"
                                                     "     A reflow with fresh flux clears a bridge. If they still read low, lift\n"
                                                     "     the chip: a lifted pad does not go away with a reflow.\n"
                                                   : "     Not neighbours: two traces / vias that touch.\n");
            }
            else
                D("SHORTED LINES between two texture DRAMs: %s I/O%d (pin %d)\n"
                  "     and %s I/O%d (pin %d): %s. Card OUT: ohms\n"
                  "     between those pins on every pair of texture DRAMs.\n",
                  tex_bank_name(R.tsh_bank[i]), ia, pa,
                  tex_bank_name(R.tsh_pbank[i]), ib, pb, kind);
        }
    }
    if (R.texdata.ran && !R.texdata.pass && R.tmuresp.pass && !common && !tex_explained_by_fb() && !R.tsh_n) {
        for (l = 0; l < 4; l++) m[l] = (FxU16)(R.tb_s0[l] | R.tb_s1[l]);
        if (one_chip(m, &chip)) {
            D("Texture DRAM %s: bits %04x wrong.\n"
              "     The chip, its joints or its data traces to the TMU.%s\n",
              tex_bank_name(chip), m[chip],
              txchip_sure(chip) == 2 ? "" : " Which chip it is:\n"
              "     scope menu S -> 5 (scope) or S -> B (multimeter).");
            tex_reflow(chip, m[chip]);
        }
        else if (!(m[0] & (m[1] | m[3])) && !(m[2] & (m[1] | m[3])) && m[0] == m[2] && m[1] == m[3]) {
            int b;
            for (b = 0; b < 16; b++) {
                if (m[0] & (1u << b))
                    D("Texture bit %d wrong in every texel with s even (banks 0+2) = bit %d of\n"
                      "     the 32-bit CPU write: PCI AD%d or the FBI's texture write path\n"
                      "     (not the 16-bit FT bus: it carries both halves). Not a DRAM chip.\n", b, b, b);
                if (m[1] & (1u << b))
                    D("Texture bit %d wrong in every texel with s odd (banks 1+3) = bit %d of\n"
                      "     the 32-bit CPU write: PCI AD%d or the FBI's texture write path\n"
                      "     (not the 16-bit FT bus: it carries both halves). Not a DRAM chip.\n", b, b + 16, b + 16);
            }
        }
        else if ((m[0] & m[1] & m[2] & m[3]) != 0) {
            D("Texture bits %04x wrong in ALL banks: not a DRAM chip but the common path\n"
              "     (FT bus, TF bus) or the TMU itself.\n", m[0] & m[1] & m[2] & m[3]);
            if (R.tmuconst.pass && R.tmucfg.pass) link_reflow();       /* else said above */
        }
        else
            D("Texture data errors in several banks (%04x %04x %04x %04x), see section 7.\n",
              m[0], m[1], m[2], m[3]);
    }
    if (R.texaddr.ran && !R.texaddr.pass && R.texdata.pass && R.tmuresp.pass && !common) {
        int b, al = 0;
        for (b = 1; b < 22; b++) if (R.tx_alias[b] > 64) al = 1;
        if (al) {
            D("Texture DRAM address fault (aliasing, see bit list in section 7).\n");
            if (!(g_reworked & RW_TXDRAMPINS))
                out("     Reflow the address pins of the texture DRAMs (16-19 and 22-26) with\n"
                    "     fresh flux%s\n", (g_reworked & RW_TMUPINS) ? "." : ", then the TMU side (TMU pins 129-182).");
            else if (!(g_reworked & RW_TMUPINS))
                out("     The memory chip pins were already reflowed (MOJO2.CFG). Next: the TMU\n"
                    "     side of the address lines (TMU pins 129-182).\n");
        }
        else D("Texture memory cell errors without a line pattern: weak DRAM / refresh.\n");
    }
    if ((common || tex_explained_by_fb()) &&
        ((R.texdata.ran && !R.texdata.pass) || (R.tmuconst.ran && !R.tmuconst.pass)))
        D("The texture / TMU failures show the SAME bits in the same places as the\n"
          "     frame buffer: one common cause (%s).\n     %s\n", rp_readpath()
              ? "the LFB read path: the TMU output\n"
                "     is read back through it"
              : "the CPU write path, or the\n"
                "     frame buffer the TMU output is read back through",
          R.texgood.ran && R.texgood.pass
              ? "Read back through the good frame buffer bits only, all texture\n"
                "     memory is clean."
              : "TMU and texture memory are not proven faulty.");
    if (R.texgood.ran && !R.texgood.pass)
        D("Texture memory is wrong even where it is read back through GOOD frame\n"
          "     buffer bits (%lu texels; bits per texture bank %04x %04x %04x %04x): a\n"
          "     texture-side fault of its own, besides the frame buffer one.\n",
          R.txg_err, R.txg_xor[0], R.txg_xor[1], R.txg_xor[2], R.txg_xor[3]);
    if (R.tx_up == TXU_WORKS || R.tx_up == TXU_MOSTLY)
        D("3dfx texture sizing says %d MB, but set up for 4 MB the upper 2 MB answer\n"
          "     (%s). 3dfx's check writes one texel at 2 MB and reads it back through\n"
          "     pixel 0,0 of the frame buffer; games trust that result. Section 7 tested\n"
          "     all 4 MB. SET SST_TMUMEM_SIZE=4 makes Glide use them.\n",
          R.tex_mb ? R.tex_mb : 2, R.tx_up == TXU_WORKS ? "every probe texel right" : "with errors");
    if ((common || tex_explained_by_fb()) && R.texsize.ran)
        D("The 3dfx texture sizing result (%d MB) is not trustworthy until that\n"
          "     fault is fixed: it reads a texel back through the same path.\n", R.tex_mb);
    if (R.texsize.ran && !R.texsize.pass && R.texdata.pass && R.texaddr.pass)
        D("3dfx's texture sizing failed although the full test passed: timing related.\n");

    if (tex_slow_line(&bank, &bits)) {
        D("Texture DRAM %s: bits %04x\n"
          "     wrong at 50 MHz, right at 16 MHz. This line is too slow: a bad joint,\n"
          "     pad or trace (even if the meter says 0 ohm), or a weak output of the\n"
          "     chip. Not the clock: all other texture lines work at 50 MHz.\n",
          tex_bank_name(bank), bits);
        tex_reflow(bank, bits);
    }
    if (tex_slow_cas(&bank, &cas_hi)) {
        D("Texture memory: bits %s of bank%s wrong at 50 MHz, right at 16 MHz.\n"
          "     All of them hang on one line, the %s of %s. It is too slow.\n"
          "     Not the clock and not the data lines: the other byte works at 50 MHz.\n",
          cas_hi ? "8-15" : "0-7", bank == 3 ? "s 0 and 1" : bank == 12 ? "s 2 and 3" :
          bank == 1 ? " 0" : bank == 2 ? " 1" : bank == 4 ? " 2" : " 3", cas_hi ? "UCAS" : "LCAS",
          bank == 3 || bank == 12 ? "these two chips" : "this chip");
        tex_cas_text();
    }
    if (R.clk.ran && !R.clk.pass && R.clk_n > 1 && R.clk_kind != CLK_LOW &&
        R.clk_kind != CLK_TEXMEM && R.clk_kind != CLK_TEXLINE) {
        int i;
        char fl[100];
        fl[0] = 0;
        for (i = 0; i < R.clk_n && strlen(fl) < 80; i++)
            if (!(R.clk_cfg[i] == 3 && !R.clk_tex[i] && !R.clk_fb[i]) ||
                (R.clk_mhz[i] > 16 && R.clk_marg[i] < 1))
                sprintf(fl + strlen(fl), " %d", R.clk_mhz[i]);
        (void)fl;
        if (R.clk_kind == CLK_DELAY)
            D("At 50 MHz (what games use) 3dfx's FT/TF delay is at or past the edge of\n"
              "     this card's working window (section 10): FBI <-> TMU link timing.\n"
              "     Workaround: SST_FT_CLK_DEL / SST_TF0_CLK_DEL from the retry column;\n"
              "     check the TMU clock (pin 186) and decoupling near the TMU.\n");
        else if (R.clk_kind == CLK_FBMEM)
            D("The frame buffer fails at%s MHz (the FBI <-> DRAM side, which does\n"
              "     not use FT/TF delays): DRAM speed/joints, FBI memory pins, decoupling\n"
              "     near the DRAMs. Freeze spray / hot air with menu 8 to find the part.\n", fl);
        else
            D("Clock sweep fails at%s MHz while 16 MHz works. Marginal: heat,\n"
              "     decoupling capacitors, clock signal quality, cracked or corroded\n"
              "     joints. Try freeze spray / hot air on suspects with menu 8.\n", fl);
    }
    if (R.warm_s && (R.warm_fb | R.warm_tex | R.warm_pic))
        D("Warm-up test: the first error came after %ld:%02ld minutes, in %ld:%02ld\n"
          "     minutes %lu frame buffer pixels, %lu texels and %lu pictures were wrong.\n%s",
          R.warm_first / 60, R.warm_first % 60, R.warm_s / 60, R.warm_s % 60, R.warm_fb, R.warm_tex, R.warm_pic,
          R.warm_tex && (tex_slow_line(&bank, &bits) || tex_slow_cas(&bank, &cas_hi)) ? "     The wrong texels are all in the line named above.\n" :
          tests_failed() ? "" :
          "     The tests before it passed: a fault that needs time or heat. Start the\n"
          "     live monitor (S -> 9) on the warm card and cool one chip after the other:\n"
          "     the errors stop when the right one is cold.\n");
    if (!n && tests_failed())
        D("Some tests failed, but not in a pattern MOJO2 knows: see SUMMARY and the\n"
          "     sections of those tests.\n");
    if (!n && test_names(1))
        D("No test failed, but not every test was run to the end (SUMMARY: [ -- ]).\n"
          "     Run all tests (A) for a complete picture.\n");
    if (!n) {
        D("All tests passed. If games still fail: menu V shows test patterns on the\n"
          "     monitor (DAC, video output, pass-through cable) and the TMU picture.\n");
    }

    ranked(inter, onechip);
#undef D
}

static char g_simsec[4];         /* /SIM:hang:<section> */

/* ===================================================================== */
/* Every test is started through run_test(). Its results are cleared first:
   a test that ends early must not keep the PASS of an earlier run. */
typedef struct { char key; const char *sec, *name; void (*fn)(void); TR *t[4]; } Test;
static const Test g_tests[] = {
    { '1', "3", "DAC bus", t_dacbus, { &R.dacbus } },
    { 'P', "3b", "PCI lines", t_pcibus, { &R.pcibus } },
    { '2', "4", "frame buffer", t_fb, { &R.fbdata, &R.fbaddr } },
    { 'W', "4b", "write path", t_wpath, { &R.wpath } },
    { 'O', "4c", "read path", t_rpath, { &R.rpath } },
    { 'F', "4d", "whole frame buffer", t_fbfull, { &R.fbfull } },
    { '3', "5", "FBI rendering", t_fbi_render, { &R.fbirender } },
    { '4', "6", "TMU link", t_tmu_link, { &R.tmuresp, &R.tmuconst, &R.tmucfg } },
    { '5', "7", "texture memory", t_tex, { &R.texsize, &R.texdata, &R.texaddr, &R.texgood } },
    { '6', "8", "TF bus", t_tf_bus, { &R.tf } },
    { '7', "9", "delay sweep", t_sweep_delays, { &R.ftsweep } },
    { '8', "10", "clock sweep", t_clock_sweep, { &R.clk } },
};
#define NTESTS ((int)(sizeof(g_tests) / sizeof(g_tests[0])))

static void after_test(void);
static void warm_up(void) { live_monitor(7, opt.warm * 60L); }
static void hung_report(int kind, const char *sec, const char *name)
{
    g_scan = 0;
    log_sync(0);
    R.hung = kind; R.hung_sec = sec; R.hung_name = name; R.hung_stat = g_last_status;
    out("\n");
    if (kind == HANG_DEAD)
        res(0, "THE CARD STOPPED ANSWERING: it stays busy, also after a reset.\n         ");
    else
        res(0, "THE CARD HANGS AGAIN AND AGAIN: %.0f s spent waiting for it.\n         ", g_waited);
    print_status(g_last_status);
    out("         MOJO2 stops testing here.\n");
}

static void run_test(const Test *t)
{
    static Results before;
    int i, kind;
    for (i = 0; i < 4 && t->t[i]; i++) t->t[i]->ran = t->t[i]->pass = 0;
    if (!R.init.pass || g_dead) { t->fn(); return; }           /* says "skipped" */
    before = R;
    g_scan = g_step = 0;
    g_need_tmu = atoi(t->sec) >= 6;
    if (opt.sim == SIM_HANG && !g_simhang && !strcmp(t->sec, g_simsec)) g_simhang = 1;
    kind = setjmp(g_guard_jmp);
    if (!kind) {
        g_guard = 1;
        t->fn();
        g_guard = 0;
        g_need_tmu = 1;                         /* menus V and S */
        return;
    }
    /* hang_stop() got us here from the middle of the test: whatever it had
       measured on a card that does not answer is worth nothing */
    R = before;
    hung_report(kind, t->sec, t->name);
}

/* the card hung in an earlier test: try once more with a full 3dfx init */
static void revive(void)
{
    if (!g_dead) return;
    out("  The card had stopped answering. Trying 3dfx's init again...\n");
    g_dead = 0;
    if (hw_reinit() && idle_to(0.25)) { R.hung = 0; out("  It answers again.\n"); return; }
    g_dead = 1;
    out("  No change: switch the PC off and on (a reset is not enough).\n");
}

/* the results after sections 1 and 2: "Run all" starts from them, so a second
   run in one session cannot show anything of the first */
static Results g_r0;
static void revive(void);

/* 2.18: menus V and S run inside the same guard as the tests. A card that
   stops answering in a test picture or a loop froze the PC up to 2.17. */
static void guarded_menu(void (*menu)(void), const char *sec, const char *name)
{
    static Results before;
    int kind;
    before = R;
    g_scan = g_step = 0;
    g_need_tmu = 1;
    g_waited = 0;
    if (opt.sim == SIM_HANG && !g_simhang && !strcmp(sec, g_simsec)) g_simhang = 1;
    kind = setjmp(g_guard_jmp);
    if (!kind) {
        g_guard = g_menuloop = 1;
        menu();
        con_showcursor(1);
        g_guard = g_menuloop = 0;
        return;
    }
    R = before;
    g_menuloop = 0;
    con_showcursor(1);
    spk(0);
    if (g_video_on) { sst1InitVgaPassCtrl(sstbase, 1); g_video_on = 0; }
    con_cls(A_NORM);
    res(0, "THE CARD STOPPED ANSWERING in %s:\n         ", name);
    print_status(g_last_status);
    out(kind == HANG_DEAD ? "         It stays busy, also after a reset. Switch the PC off and on before the\n"
                            "         next run.\n"
                          : "         A reset brings it back, but it hangs again and again.\n");
    if (opt.warm) { R.hung = kind; R.hung_sec = "W"; R.hung_name = name; R.hung_stat = g_last_status; }
    if (opt.hold || opt.warm) return;
    out("         The results of the tests before are still good (menu R).\n");
    after_test();
}

void run_all(void)
{
    clock_t t0 = clock();
    int i;
    R = g_r0;
    g_timeouts = 0;
    g_timeout_reported = 0;
    g_waited = 0;
    revive();
    if (g_dead) { R.hung = HANG_DEAD; R.hung_sec = "2"; R.hung_name = "init"; R.hung_stat = rdstat(); }
    for (i = 0; i < NTESTS; i++) run_test(&g_tests[i]);
    if (opt.warm && R.init.pass && !g_dead) guarded_menu(warm_up, "W", "the warm-up test");
    t_pci_after();
    verdict();
    result_page((long)((clock() - t0) / CLOCKS_PER_SEC));
    result_file((long)((clock() - t0) / CLOCKS_PER_SEC));
}

/* ===================================================================== */
/*  Visual test patterns on the monitor                                  */
/* ===================================================================== */
static const unsigned char font5x7[59][5] = {
 {0x00,0x00,0x00,0x00,0x00},{0x00,0x00,0x5F,0x00,0x00},{0x00,0x07,0x00,0x07,0x00},
 {0x14,0x7F,0x14,0x7F,0x14},{0x24,0x2A,0x7F,0x2A,0x12},{0x23,0x13,0x08,0x64,0x62},
 {0x36,0x49,0x55,0x22,0x50},{0x00,0x05,0x03,0x00,0x00},{0x00,0x1C,0x22,0x41,0x00},
 {0x00,0x41,0x22,0x1C,0x00},{0x08,0x2A,0x1C,0x2A,0x08},{0x08,0x08,0x3E,0x08,0x08},
 {0x00,0x50,0x30,0x00,0x00},{0x08,0x08,0x08,0x08,0x08},{0x00,0x60,0x60,0x00,0x00},
 {0x20,0x10,0x08,0x04,0x02},{0x3E,0x51,0x49,0x45,0x3E},{0x00,0x42,0x7F,0x40,0x00},
 {0x42,0x61,0x51,0x49,0x46},{0x21,0x41,0x45,0x4B,0x31},{0x18,0x14,0x12,0x7F,0x10},
 {0x27,0x45,0x45,0x45,0x39},{0x3C,0x4A,0x49,0x49,0x30},{0x01,0x71,0x09,0x05,0x03},
 {0x36,0x49,0x49,0x49,0x36},{0x06,0x49,0x49,0x29,0x1E},{0x00,0x36,0x36,0x00,0x00},
 {0x00,0x56,0x36,0x00,0x00},{0x00,0x08,0x14,0x22,0x41},{0x14,0x14,0x14,0x14,0x14},
 {0x41,0x22,0x14,0x08,0x00},{0x02,0x01,0x51,0x09,0x06},{0x32,0x49,0x79,0x41,0x3E},
 {0x7E,0x11,0x11,0x11,0x7E},{0x7F,0x49,0x49,0x49,0x36},{0x3E,0x41,0x41,0x41,0x22},
 {0x7F,0x41,0x41,0x22,0x1C},{0x7F,0x49,0x49,0x49,0x41},{0x7F,0x09,0x09,0x01,0x01},
 {0x3E,0x41,0x41,0x51,0x32},{0x7F,0x08,0x08,0x08,0x7F},{0x00,0x41,0x7F,0x41,0x00},
 {0x20,0x40,0x41,0x3F,0x01},{0x7F,0x08,0x14,0x22,0x41},{0x7F,0x40,0x40,0x40,0x40},
 {0x7F,0x02,0x04,0x02,0x7F},{0x7F,0x04,0x08,0x10,0x7F},{0x3E,0x41,0x41,0x41,0x3E},
 {0x7F,0x09,0x09,0x09,0x06},{0x3E,0x41,0x51,0x21,0x5E},{0x7F,0x09,0x19,0x29,0x46},
 {0x46,0x49,0x49,0x49,0x31},{0x01,0x01,0x7F,0x01,0x01},{0x3F,0x40,0x40,0x40,0x3F},
 {0x1F,0x20,0x40,0x20,0x1F},{0x7F,0x20,0x18,0x20,0x7F},{0x63,0x14,0x08,0x14,0x63},
 {0x03,0x04,0x78,0x04,0x03},{0x61,0x51,0x49,0x45,0x43}
};

#define VW 640
#define VH 480
#define LFB16(x, y) (*(volatile FxU16 *)((char *)sstbase + SST_LFB_ADDR + (y) * 2048 + (x) * 2))

/* shadow of what the CPU drew, to read the screen back and compare */
static FxU16 sh_px[VH][VW];
static unsigned char sh_ok[VH][VW];

static void vpix(int x, int y, FxU16 c)
{
    if (x >= 0 && x < VW && y >= 0 && y < VH) {
        static int n = 0;
        if (!(++n & 31)) { g_fifo_stuck = 0; fifo_wait(40); }     /* see loop_room() in hw.c */
        LFB16(x, y) = c; sh_px[y][x] = c; sh_ok[y][x] = 1; }
}

/* two pixels x, x+1 (x even) in one 32-bit write */
static void vw32(int x, int y, FxU32 v)
{
    lfb_wr32(x, y, v);
    if (x >= 0 && x + 1 < VW && y >= 0 && y < VH) {
        sh_px[y][x] = (FxU16)v; sh_px[y][x + 1] = (FxU16)(v >> 16);
        sh_ok[y][x] = sh_ok[y][x + 1] = 1;
    }
}

static void vinvalid(int x0, int y0, int x1, int y1)
{
    int x, y;
    for (y = y0; y < y1 && y < VH; y++) for (x = x0; x < x1 && x < VW; x++) if (x >= 0 && y >= 0) sh_ok[y][x] = 0;
}

static void vrect(int x, int y, int w, int h, FxU16 c)
{
    int i, j;
    FxU32 cc = (FxU32)c | ((FxU32)c << 16);
    if (x < 0) { w += x; x = 0; }
    if (x + w > VW) w = VW - x;
    if (w <= 0) return;
    for (j = y; j < y + h; j++) {
        i = x;
        if (i & 1) { vpix(i, j, c); i++; }
        for (; i + 1 < x + w; i += 2) vw32(i, j, cc);
        if (i < x + w) vpix(i, j, c);
    }
}

static void vtext(int x, int y, int sc, FxU16 fg, FxU16 bg, const char *s)
{
    for (; *s; s++, x += 6 * sc) {
        int ch = *s, cx, cy;
        if (ch >= 'a' && ch <= 'z') ch -= 32;
        if (ch < 32 || ch > 90) ch = '?';
        vrect(x, y, 6 * sc, 9 * sc, bg);
        for (cx = 0; cx < 5; cx++)
            for (cy = 0; cy < 7; cy++)
                if (font5x7[ch - 32][cx] & (1 << cy))
                    vrect(x + cx * sc, y + sc + cy * sc, sc, sc, fg);
    }
}

/* video interface settings that can be changed live (3dfx env vars) */
/* video output to the RAMDAC is always 16 bpp (2.2): the frame buffer is
   16-bit, and the FBI's '24 bpp' output mode looked wrong even on good cards */
static int vs_24 = 0, vs_vin = 0, vs_vout = 2, vs_filt = 1, vs_mfifo = 1;
/* 2.9: graphics (= memory) clock for menu V. sst1InitVideo() picks the
   clock AND the FT/TF delays itself: clock = 40 + TMU config bits + FBI
   strap (50 MHz on a normal card), delays from FBI/TMU revision and clock.
   MOJO2 skips 3dfx's TMU detection, so before section 6 ran, tmuConfig and
   tmuRevision were 0xdead: wrong clock (62 MHz) and wrong delays. And the
   clock was set only on the FIRST video start of a session (initGrxClkDone),
   later starts ran at whatever was left (16 MHz after hw_reinit).
   Now: TMU config read before the video starts, SST_GRXCLK set, and
   initGrxClkDone cleared on every start. Always 50 MHz like games (2.9b
   dropped the G key: at 16 MHz the stripes looked like a fault). */
static int vs_clk = 50;

static void vlabel(const char *title, int idx, int n)
{
    char buf[100];
    vrect(0, 0, VW, 24, 0x0000);
    sprintf(buf, "MOJO2  %d/%d  %s", idx, n, title);
    vtext(6, 4, 2, 0xFFFF, 0x0000, buf);
    vrect(0, VH - 14, VW, 14, 0x0000);
    sprintf(buf, "SPC NEXT 1-7 ESC - 16BPP %dMHZ  I VIN%d  O VOUT%d  F FILT %s  Q MEMFIFO %s",
            g_grxclk, vs_vin, vs_vout, vs_filt ? "ON" : "OFF", vs_mfifo ? "ON" : "OFF");
    vtext(6, VH - 12, 1, 0xFFE0, 0x0000, buf);
}

static int video_start(void)
{
    static char e1[32], e2[32], e3[32], e4[40], e5[24];
    sprintf(e1, "SST_VIDEO_24BPP=%d", vs_24);
    sprintf(e2, "SST_VIN_CLKDEL=%d", vs_vin);
    sprintf(e3, "SST_VOUT_CLKDEL=%d", vs_vout);
    putenv(e1); putenv(e2); putenv(e3);
    sprintf(e5, "SST_MEMFIFO=%d", vs_mfifo);
    putenv(e5);
    if (vs_filt) putenv("SST_VIDEO_FILTER_DISABLE=");
    else { strcpy(e4, "SST_VIDEO_FILTER_DISABLE=1"); putenv(e4); }
    {   /* sst1InitVideo sets clock + delays itself: tell it the clock, and
           make it really set it (not only on the first start) */
        static char e6[24];
        sprintf(e6, "SST_GRXCLK=%d", vs_clk);
        putenv(e6);
        sst1CurrentBoard->initGrxClkDone = 0;
    }
    if (logf) {
        fprintf(logf, "-- video: %s VIN_CLKDEL=%d VOUT_CLKDEL=%d filter %s memfifo %s graphics clock %d MHz\n",
                vs_24 ? "24bpp" : "16bpp", vs_vin, vs_vout, vs_filt ? "on" : "off",
                vs_mfifo ? "on" : "off", vs_clk);
        fflush(logf);
    }
    if (!sst1InitVideo(sstbase, GR_RESOLUTION_640x480, GR_REFRESH_60Hz, NULL)) return 0;
    if (!vs_mfifo) {        /* SST_MEMFIFO=0 only leaves it as it is, and the first start had enabled it */
        sst1InitIdle(sstbase);
        ISET(sst->fbiInit0, IGET(sst->fbiInit0) & ~SST_MEM_FIFO_EN);
        sst1InitIdle(sstbase);
    }
    g_video_on = 1;
    g_grxclk = (int)sst1CurrentBoard->grxClkFreq;
    g_tmuInit1 = sst1CurrentBoard->tmuInit1[0];
    if (logf) {
        fprintf(logf, "   3dfx video init: graphics clock %d MHz, FT delay %lx, TF delay %lx"
                " (TMU rev %lx, FBI rev %d)\n", g_grxclk,
                (unsigned long)((IGET(sst->fbiInit3) & SST_FT_CLK_DEL_ADJ) >> SST_FT_CLK_DEL_ADJ_SHIFT),
                (unsigned long)((g_tmuInit1 & SST_TEX_TF_CLK_DEL_ADJ) >> SST_TEX_TF_CLK_DEL_ADJ_SHIFT),
                (unsigned long)sst1CurrentBoard->tmuRevision, R.fbi_rev);
        fflush(logf);
    }
    r_reset_state();
    return 1;
}

static FxU16 vis_tex(FxU32 addr, int s, int t, void *ctx)
{
    FxU16 r, g, b;
    (void)addr; (void)ctx;
    if ((s & 31) == 0 || (t & 31) == 0) return 0xFFFF;
    r = (FxU16)(s >> 3); g = (FxU16)(t >> 2); b = (FxU16)(((s ^ t) & 0x40) ? 31 : 6);
    if (s >= 96 && s < 160 && t >= 96 && t < 160) { r = 31; g = (FxU16)((s ^ t) & 8 ? 63 : 0); b = 0; }
    return (FxU16)((r << 11) | (g << 5) | b);
}

static void pattern(int p)
{
    int x, y, i;
    static const FxU32 bars[8] = { 0xFFFFFF, 0xFFFF00, 0x00FFFF, 0x00FF00,
                                   0xFF00FF, 0xFF0000, 0x0000FF, 0x000000 };
    static const char *bitn[16] = { "R4","R3","R2","R1","R0","G5","G4","G3","G2","G1","G0",
                                    "B4","B3","B2","B1","B0" };
    lfb_mode_rw(0, 0);
    ISET(sst->fbzMode, SST_RGBWRMASK | SST_DRAWBUFFER_FRONT);
    sst1InitIdle(sstbase);
    memset(sh_ok, 0, sizeof(sh_ok));
    vrect(0, 0, VW, VH, 0x0000);
    switch (p) {
    case 1:
        for (i = 0; i < 8; i++) vrect(i * 80, 24, 80, VH - 38, rgb565(bars[i]));
        vlabel("COLOUR BARS (DAC, RGB, CABLE)", 1, 7);
        break;
    case 2:
        for (i = 0; i < 16; i++) {
            vrect(i * 40, 40, 40, 190, (FxU16)(1u << (15 - i)));
            vrect(i * 40, 250, 40, 190, (FxU16)~(1u << (15 - i)));
            vtext(i * 40 + 8, 232, 1, 0xFFFF, 0x0000, bitn[i]);
        }
        vlabel("ONE BIT PER STRIPE / ALL BUT ONE", 2, 7);
        break;
    case 3:
        for (x = 0; x < VW; x++) {
            int v5 = x * 32 / VW, v6 = x * 64 / VW;
            vrect(x, 30, 1, 100, (FxU16)(v5 << 11));
            vrect(x, 135, 1, 100, (FxU16)(v6 << 5));
            vrect(x, 240, 1, 100, (FxU16)v5);
            vrect(x, 345, 1, 100, (FxU16)((v5 << 11) | (v6 << 5) | v5));
        }
        vlabel("RAMPS R G B GREY: EVEN STEPS?", 3, 7);
        break;
    case 4:
        for (y = 24; y < VH - 14; y++)
            for (x = 0; x < VW; x += 2) {
                FxU16 c0 = (((x >> 3) ^ (y >> 3)) & 1) ? 0xFFFF : 0x0000;
                FxU16 c1 = ((((x + 1) >> 3) ^ (y >> 3)) & 1) ? 0xFFFF : 0x0000;
                if (y >= 240) { c0 = (x & 2) ? 0x5555 : 0xAAAA; c1 = c0; }
                vw32(x, y, (FxU32)c0 | ((FxU32)c1 << 16));
            }
        vlabel("CHECKERBOARD + 5555/AAAA", 4, 7);
        break;
    case 5:
        for (x = 0; x < VW; x += 32) vrect(x, 24, 1, VH - 38, 0xFFFF);
        for (y = 24; y < VH - 14; y += 32) vrect(0, y, VW, 1, 0xFFFF);
        vrect(0, 24, VW, 2, 0xF800); vrect(0, VH - 16, VW, 2, 0xF800);
        vrect(0, 24, 2, VH - 38, 0xF800); vrect(VW - 2, 24, 2, VH - 38, 0xF800);
        vlabel("GRID: GEOMETRY, SYNC, SHARPNESS", 5, 7);
        break;
    case 6:
        vlabel("TMU OUTPUT VS CPU DRAWN", 6, 7);
        vtext(48, 120, 2, 0x07FF, 0x0000, "TMU OUTPUT");
        vtext(336, 120, 2, 0x07FF, 0x0000, "EXPECTED");
        for (y = 0; y < 256; y++)
            for (x = 0; x < 256; x += 2)
                vw32(336 + x, 150 + y, (FxU32)vis_tex(0, x, y, NULL) | ((FxU32)vis_tex(0, x + 1, y, NULL) << 16));
        tex_cfg_mem(R.tex_mb ? R.tex_mb : 2);
        if (tex_write_block(0, 0, 0, 256, 256, vis_tex, NULL)) {
            g_tex_fbz = 0;
            tex_render_block(0, SST_RGB565 | SST_TC_REPLACE | SST_TCA_REPLACE, 48, 150, 256, 256);
            /* the TMU half must show exactly the texture (one extra edge pixel
               is drawn right and below: not checked) */
            vinvalid(48, 150, 306, 408);
            for (y = 0; y < 256; y++)
                for (x = 0; x < 256; x++) { sh_px[150 + y][48 + x] = vis_tex(0, x, y, NULL); sh_ok[150 + y][48 + x] = 1; }
        } else vtext(48, 260, 2, 0xF800, 0x0000, "TEXTURE WRITES STALL");
        r_noclip();
        break;
    case 7:
        fifo_wait(40);
        ISET(sst->fbzColorPath, SST_RGBSEL_RGBA | SST_CC_PASS);
        ISET(sst->fbzMode, SST_DRAWBUFFER_FRONT | SST_RGBWRMASK | SST_ENDITHER);
        /* A (320,40) red, B (600,440) green, C (40,440) blue */
        ISET(sst->r, 250L << 12); ISET(sst->g, 2L << 12); ISET(sst->b, 2L << 12);
        ISET(sst->drdx, 0);                   ISET(sst->drdy, -(248L << 12) / 400);
        ISET(sst->dgdx, (248L << 12) / 560);  ISET(sst->dgdy, (248L << 12) / 800);
        ISET(sst->dbdx, -(248L << 12) / 560); ISET(sst->dbdy, (248L << 12) / 800);
        ISET(sst->vA.x, 320 * XY_ONE); ISET(sst->vA.y, 40 * XY_ONE);
        ISET(sst->vB.x, 600 * XY_ONE); ISET(sst->vB.y, 440 * XY_ONE);
        ISET(sst->vC.x, 40 * XY_ONE); ISET(sst->vC.y, 440 * XY_ONE);
        ISET(sst->triangleCMD, 0);
        wait_render("gouraud");
        vinvalid(0, 24, VW, VH - 14);   /* FBI-drawn with dither: no exact value */
        vlabel("GOURAUD TRIANGLE (FBI ITERATORS)", 7, 7);
        break;
    }
    sst1InitIdle(sstbase);
}

static const char *pat_name[8] = { "", "colour bars", "one bit per stripe", "ramps R G B grey",
                                   "checkerboard + 5555/AAAA", "grid", "TMU output vs CPU drawn",
                                   "Gouraud triangle (FBI)" };

/* read the screen back and compare with what was drawn (shadow) */
static void vcheck(int p)
{
    int x, y, l;
    unsigned long n = 0, e = 0;
    FxU16 xm[4] = { 0, 0, 0, 0 };
    char b[60];
    sst1InitIdle(sstbase);
    lfb_mode_rw(0, 0);
    for (y = 0; y < VH; y++)
        for (x = 0; x < VW; x += 2) {
            FxU32 d;
            if (!sh_ok[y][x] && !sh_ok[y][x + 1]) continue;
            d = lfb_rd32(x, y);
            for (l = 0; l < 2; l++) {
                FxU16 g = (FxU16)(l ? d >> 16 : d), w = sh_px[y][x + l];
                if (!sh_ok[y][x + l]) continue;
                n++;
                if (g != w) { e++; xm[px_chip(0, x + l, y)] |= (FxU16)(g ^ w); }
            }
        }
    if (logf) {
        fprintf(logf, "-- pattern %d (%s): ", p, pat_name[p]);
        if (p == 7) fprintf(logf, "triangle not checked (FBI-drawn, dithered); labels: ");
        fprintf(logf, "read back %lu of %lu pixels wrong", e, n);
        if (e) fprintf(logf, ", wrong bits FB-A..D %04x %04x %04x %04x", xm[0], xm[1], xm[2], xm[3]);
        fprintf(logf, "\n");
        fflush(logf);
    }
    if (e) sprintf(b, "READBACK %lu BAD", e); else strcpy(b, "READBACK OK");
    vtext(VW - 6 - 6 * (int)strlen(b), VH - 26, 1, e ? 0xF800 : 0x07E0, 0x0000, b);
}

void visual_menu(void)
{
    int p = 1, k;
    con_cls(A_NORM);
    out("Switching the monitor to the Voodoo (640x480, 60 Hz)...\n"
        "Keys on the Voodoo screen: SPACE/arrows next, 1-7 select, ESC back.\n"
        "Video output is 16 bpp. I / O = video clock in/out delay 0-3,\n"
        "F = video filter on/off, Q = memory FIFO on/off (it lives in frame buffer\n"
        "DRAM). Graphics clock 50 MHz like games. Each change restarts the video\n"
        "with 3dfx init.\n");
    if (!R.init.pass) { out("Init failed, cannot start video.\n"); wait_key(); return; }
    if (R.tmucfg.pass) {
        sst1CurrentBoard->tmuConfig = R.cfg_val;
        sst1CurrentBoard->tmuRevision = R.cfg_val & 7;
    } else {
        /* 2.9: 3dfx video init needs the TMU config (clock + delays); read
           it now, exactly like section 6 / mojo, if no test has done so */
        FxU32 cfg = 0;
        FxU16 px[16];
        int r;
        r_reset_state();
        ensure_sums();
        r = read_tmu_config(g_tmuInit1, &cfg, px, 0);
        if (r == 1) {
            sst1CurrentBoard->tmuConfig = cfg;
            sst1CurrentBoard->tmuRevision = cfg & 7;
        }
        if (logf) {
            if (r == 1) fprintf(logf, "-- menu V: TMU config read for the video init: 0x%06lx\n", (unsigned long)cfg);
            else fprintf(logf, "-- menu V: TMU config NOT readable - 3dfx video init guesses clock and delays\n");
        }
    }
    sst1CurrentBoard->fbiMemSize = R.fb_mb_3dfx ? R.fb_mb_3dfx : 2;
    if (logf) {
        fprintf(logf, "\n-- menu V at %lu s: run before in this session: memory test %s, write path map %s,\n"
                "   clock sweep %s, timeouts %lu; 3dfx FB sizing %d MB%s; fbiInit0-4 %08lx %08lx %08lx %08lx %08lx\n"
                "   (each pattern is read back: clean read-back but a wrong picture = video output\n"
                "    path - FBI video unit, RAMDAC, VIN/VOUT delays, cable; wrong read-back =\n"
                "    memory or write path)\n",
                (unsigned long)(clock() / CLOCKS_PER_SEC), R.fbaddr.ran ? "yes" : "no",
                R.wpath.ran ? "yes" : "no", R.clk.ran ? "yes" : "no", g_timeouts, R.fb_mb_3dfx,
                R.fb_sizing_mixed ? " (changed between tries)" : "",
                (unsigned long)IGET(sst->fbiInit0), (unsigned long)IGET(sst->fbiInit1),
                (unsigned long)IGET(sst->fbiInit2), (unsigned long)IGET(sst->fbiInit3),
                (unsigned long)IGET(sst->fbiInit4));
        fflush(logf);
    }
    if (!video_start()) {
        out("sst1InitVideo failed (see M2INIT.LOG). Press a key.\n");
        wait_key();
        hw_reinit();
        return;
    }
    for (;;) {
        int restart = 0;
        pattern(p);
        vcheck(p);
        k = wait_key();
        if (k == 27) break;
        if (k >= 'a' && k <= 'z') k -= 32;
        if (k >= '1' && k <= '7') p = k - '0';
        else if (k == 'I') { vs_vin = (vs_vin + 1) & 3; restart = 1; }
        else if (k == 'O') { vs_vout = (vs_vout + 1) & 3; restart = 1; }
        else if (k == 'F') { vs_filt = !vs_filt; restart = 1; }
        else if (k == 'Q') { vs_mfifo = !vs_mfifo; restart = 1; }
        else if (k == 0x14B || k == 0x148) p = p == 1 ? 7 : p - 1;
        else p = p == 7 ? 1 : p + 1;
        if (restart && !video_start()) break;
    }
    sst1InitVgaPassCtrl(sstbase, 1);
    g_video_on = 0;
    hw_reinit();
    tex_cfg_mem(R.tex_mb ? R.tex_mb : 2);
}

/* ===================================================================== */
/*  Scope / logic analyser loops                                         */
/* ===================================================================== */
static void loop_banner(const char *what, const char *probe)
{
    con_cls(A_NORM);
    outa(A_TITLE, "%s\n\n", what);
    out("%s\n\nRunning until a key is pressed...\n", probe);
}

static void loop_count(unsigned long n)
{
    char b[40];
    sprintf(b, "loops: %lu   clock %d MHz   ", n, g_grxclk);
    con_text(0, con_rows() - 1, A_INFO, b);
}

static FxU16 g_bank_val[4];
static FxU16 gen_bank(FxU32 addr, int s, int t, void *ctx)
{
    (void)addr; (void)ctx;
    return g_bank_val[tex_bank(s, t)];            /* 2.10: banks, not s mod 4 */
}

/* 2.13: which texture DRAM is bank N, with a multimeter instead of a scope.
   One bank is filled with FFFF, the three others with 0000, then the TMU reads
   the texture without a pause: the data pins of that one chip stay high most
   of the time, those of the others low. Keys 0-3 change the bank while the
   probe stays where it is. */
static void tex_bank_level(void)
{
    static FxU16 px[256 * 16];
    int bank = 0, k;
    char b[90];
    loop_banner("TEX bank level (multimeter, DC volts)",
        "All texels of ONE texture bank are 1, all others are 0, and the TMU reads\n"
        "them without a pause. Black probe on GND, red probe on a DATA pin of a\n"
        "texture DRAM: the chip that reads clearly higher is the bank shown below.\n\n"
        "Safest pins: 3, 4, 8 or 9 (their neighbours are data pins of the same level).\n"
        "NOT 1, 6 or 20: they are +5 V. Leave the probe where it is and press\n"
        "0, 1, 2, 3 to change the bank; any other key ends.");
    tex_cfg_mem(R.tex_mb ? R.tex_mb : 2);
    for (;;) {
        unsigned long n = 0;
        int i, bad = 0;
        memset(g_bank_val, 0, sizeof(g_bank_val));
        g_bank_val[bank] = 0xFFFF;
        if (!tex_write_block(0, 0, 0, 256, 256, gen_bank, NULL)) {
            out("FIFO stuck - TMU not accepting writes.\n"); recover(); return;
        }
        tex_render_block(0, SST_RGB565 | SST_TC_REPLACE | SST_TCA_REPLACE, 0, 0, 256, 256);
        read_block(0, 0, 256, 16, px);
        for (i = 0; i < 256 * 16; i++) if (px[i] != g_bank_val[tex_bank(i & 255, i >> 8)]) bad++;
        sprintf(b, "  bank %d is HIGH now  (%s)", bank, txchip(bank));
        con_fill(0, 13, 80, A_NORM, ' '); con_fill(0, 14, 80, A_NORM, ' ');
        con_text(0, 13, A_TITLE, b);
        if (bad) sprintf(b, "  check: %d of 4096 texels read back wrong - do not trust the levels", bad);
        else strcpy(b, "  check: the picture reads back as it should");
        con_text(0, 14, bad ? A_FAIL : A_PASS, b);
        while (!kbhit()) {
            tex_render_block(0, SST_RGB565 | SST_TC_REPLACE | SST_TCA_REPLACE, 0, 0, 256, 256);
            if ((++n & 63) == 0) loop_count(n);
            if (g_fifo_stuck) { out("TMU stopped answering.\n"); recover(); return; }
        }
        k = wait_key();
        if (k < '0' || k > '3') return;
        bank = k - '0';
    }
}

/* 2.17: which frame buffer DRAM is FB-A, B, C or D, with a multimeter. The
   pixels of one chip in ONE tile (64 x 16 pixels) are FFFF, the other chip's
   0000, and the FBI reads and rewrites only that tile without a pause. The
   data pins of that one chip are high then, all others low. Keys A-D change
   the chip while the probe stays where it is. (CPU reads are no use here: the
   FBI is idle most of the time then, and so are the lines.) */
static void fb_chip_level(void)
{
    int chip = 0, k, x, y, x0;
    char b[90];
    loop_banner("FB chip level (multimeter, DC volts)",
        "All pixels of ONE frame buffer DRAM are 1, all others 0, and the FBI reads and\n"
        "rewrites them without a pause. Black probe on GND, red probe on a DATA pin of\n"
        "a frame buffer DRAM: the chip that reads clearly higher is the one shown below\n"
        "(measured on one card: about 4.6 V, the others below 0.4 V).\n"
        "Safest pins: 3, 4, 8 or 9 (their neighbours are data pins of the same level).\n"
        "NOT 1, 6 or 20: they are +5 V. Leave the probe where it is and press\n"
        "A, B, C, D to change the chip, 0 = all chips low; ESC ends.\n"
        "Then store the names with S -> L, or choose the card in menu C (W).");
    layout_800();
    for (;;) {
        unsigned long n = 0;
        int bad = 0, pass;
        FxU32 v = chip == 4 ? 0 : (chip & 1) ? 0xFFFF0000UL : 0xFFFFUL;
        x0 = 0;
        if (chip < 4 && (px_chip(0, 0, 0) ^ chip) & 2) x0 = 64;
        lfb_mode_rw(0, 0);
        for (y = 0; y < 16; y++)
            for (x = x0; x < x0 + 64; x += 2) lfb_wr32(x, y, v);
        for (pass = 0; pass < 2; pass++) {              /* before and after rewriting */
            if (pass) r_rewrite_block(0, x0, 0, 64, 16, 200);
            lfb_mode_rw(0, 0);
            for (y = 0; y < 16; y++)
                for (x = x0; x < x0 + 64; x += 2) if (lfb_rd32(x, y) != v) bad++;
        }
        if (chip < 4) sprintf(b, "  %s is HIGH now", fb_name(chip));
        else strcpy(b, "  all chips are LOW now");
        con_fill(0, 14, 80, A_NORM, ' '); con_fill(0, 15, 80, A_NORM, ' ');
        con_text(0, 14, A_TITLE, b);
        if (bad) sprintf(b, "  check: %d words read back wrong - do not trust the levels", bad);
        else strcpy(b, "  check: the pixels read back as they should, before and after");
        con_text(0, 15, bad ? A_FAIL : A_PASS, b);
        while (!kbhit()) {
            r_rewrite_block(0, x0, 0, 64, 16, 500);
            if ((++n & 15) == 0) loop_count(n);
            if (R.hung) break;
        }
        if (R.hung) break;
        k = wait_key();
        if (k >= 'a' && k <= 'd') chip = k - 'a';
        else if (k >= 'A' && k <= 'D') chip = k - 'A';
        else if (k == '0') chip = 4;
        else break;
    }
    hw_reinit();
}

/* a key A-D = frame buffer DRAM 0-3, -1 = another key */
static int ask_fb_chip(void)
{
    int k;
    out("\n  Which frame buffer DRAM: A, B, C or D (FB-A = FB_DATA 0-15 ...) ? ");
    k = wait_key() | 32;
    return k >= 'a' && k <= 'd' ? k - 'a' : -1;
}

void scope_menu(void)
{
    for (;;) {
        int k, sel = 0;
        unsigned long n = 0;
        FxU32 cfg;
        FxU16 px[16];
        con_cls(A_NORM);
        outa(A_TITLE, "Scope / logic analyser helpers  (graphics clock now %d MHz)\n\n", g_grxclk);
        out("  1  TMU render loop     - FT + TF bus and TMU clock busy (config readback)\n"
            "  2  Texture write loop  - FT bus + texture DRAM data toggling 5555/AAAA\n"
            "  3  Frame buffer loop   - FB DRAM data + address lines toggling\n"
            "  4  FB chip identify    - only one frame buffer chip toggles: find it (scope)\n"
            "  5  TEX bank identify   - only one texture bank toggles: find the chip\n"
            "  B  TEX bank level      - one texture bank all 1s, the rest 0: multimeter\n"
            "  C  FB chip level       - one frame buffer chip all 1s, the rest 0: multimeter\n"
            "  6  Clock idle          - just hold the clock (measure TMU pin 186)\n"
            "  7  Set clock 16 MHz    8  Set clock 50 MHz\n"
            "  9  LIVE MONITOR: frame buffer, texture memory, drawing (beeps on errors)\n"
            "  0  Single-bit toggle: one data line of one frame buffer chip only (scope)\n"
            "  H  HOLD ONE LINE high or low: what a multimeter should read, and where\n"
            "  L  Store which chip is FB-A .. FB-D (unknown cards), saved in MOJO2.CFG\n"
            "  ESC  back\n");
        k = wait_key();
        if (k == 27) return;
        if (!R.init.pass) continue;
        if (k == '7') { go_clock(16); continue; }
        if (k == '8') { go_clock(50); continue; }
        if (k == '9') { live_monitor(7, 0); continue; }
        if (k == 'h' || k == 'H') { hold_menu(); continue; }
        if (k == 'l' || k == 'L') {
            int l2;
            out("\n  Physical position (1-9) of the frame buffer chips FB-A .. FB-D,\n"
                "  counted the way you count them on the board (0 = unknown):\n");
            for (l2 = 0; l2 < 4; l2++) {
                int ch;
                out("  FB-%c = chip ? ", 'A' + l2);
                ch = wait_key();
                g_fbname[l2][0] = (char)((ch >= '1' && ch <= '9') ? ch : 0);
                g_fbname[l2][1] = 0;
                out("%s\n", g_fbname[l2][0] ? g_fbname[l2] : "unknown");
            }
            if (card_traced())
                out("  Note: the reports use the names of the %s\n"
                    "  (menu C, W). These numbers count only for another card.\n", card_name());
            cfg_save();
            out("  saved to MOJO2.CFG. Press a key.");
            wait_key();
            continue;
        }
        if (k == '0') {
            int chip, bit;
            char nm[80];
            chip = ask_fb_chip();
            if (chip < 0) continue;
            out("%c\n  Bit 0-15 (type two digits, e.g. 07) ? ", 'A' + chip);
            bit = (wait_key() - '0') * 10; bit += wait_key() - '0';
            if (bit < 0 || bit > 15) continue;
            loop_banner("Single-bit toggle", "Only this data line toggles 0/1; every other data bit stays 0.\n"
                        "Its FBI pin and its DRAM pin should both show the square wave. A pin\n"
                        "that stays flat or shows a weak/odd level is the broken joint.");
            fb_dq_name(chip, bit, nm);
            out("\n  %s\n", nm);
            bit_toggle(chip, bit);
            continue;
        }
        if (k == '4' && (sel = ask_fb_chip()) < 0) continue;
        if (k == '5') {
            out("\n  Which bank (0-3)? ");
            sel = wait_key() - '0';
            if (sel < 0 || sel > 3) continue;
        }
        r_reset_state();
        switch (k) {
        case '1':
            loop_banner("TMU render loop", "Probe: TMU clock pin 186, FT and TF bus lines on FBI and TMU.");
            ensure_sums();
            while (!kbhit()) { read_tmu_config(g_tmuInit1, &cfg, px, 0); if ((++n & 63) == 0) loop_count(n); }
            break;
        case '2':
            loop_banner("Texture write loop", "Probe: FT bus, TMU DRAM data pins (all banks 5555/AAAA).");
            tex_cfg_mem(R.tex_mb ? R.tex_mb : 2);
            while (!kbhit()) {
                g_bank_val[0] = g_bank_val[2] = 0x5555; g_bank_val[1] = g_bank_val[3] = 0xAAAA;
                tex_write_block(0, 0, 0, 256, 2, gen_bank, NULL);
                g_bank_val[0] = g_bank_val[2] = 0xAAAA; g_bank_val[1] = g_bank_val[3] = 0x5555;
                tex_write_block(0, 0, 0, 256, 2, gen_bank, NULL);
                if ((++n & 15) == 0) loop_count(n);
                if (g_fifo_stuck) { out("FIFO stuck - TMU not accepting writes.\n"); recover(); break; }
            }
            break;
        case '3':
            loop_banner("Frame buffer loop", "Probe: FB DRAM data and MA/RAS/CAS pins.");
            lfb_mode_rw(0, 0);
            ISET(sst->fbzMode, SST_RGBWRMASK | SST_DRAWBUFFER_FRONT);
            while (!kbhit()) {
                int x, y;
                for (y = 0; y < 480; y += 7)
                    for (x = 0; x < 640; x += 2) {
                        lfb_wr32(x, y, (n & 1) ? 0xAAAA5555UL : 0x5555AAAAUL);
                        (void)lfb_rd32(x, y);
                    }
                if ((++n & 3) == 0) loop_count(n);
            }
            break;
        case '4':
            loop_banner("FB chip identify", "Only the pixels of one frame buffer DRAM toggle 0000/FFFF, the others\n"
                        "stay 0000. The DRAM whose data pins toggle is the one you chose.\n"
                        "(With a multimeter instead of a scope: S -> C.)");
            out("\n  %s\n", fb_name(sel));
            r_fill(0, 0, 640, 480, 0x000000, 0);
            lfb_mode_rw(0, 0);
            ISET(sst->fbzMode, SST_RGBWRMASK | SST_DRAWBUFFER_FRONT);
            while (!kbhit()) {
                int x, y, tx;
                FxU32 v = (n & 1) ? ((sel & 1) ? 0xFFFF0000UL : 0xFFFFUL) : 0;
                for (y = 0; y < 480; y += 3)
                    for (tx = 0; tx < 640; tx += 64) {
                        if ((px_chip(0, tx, y) ^ sel) & 2) continue;
                        for (x = tx; x < tx + 64; x += 2) lfb_wr32(x, y, v);
                    }
                if ((++n & 3) == 0) loop_count(n);
            }
            break;
        case '5':
            loop_banner("TEX bank identify", "Only texture bank N (N = s odd + 2 x t odd) toggles 0000/FFFF,\n"
                        "the others stay 0000. The texture DRAM whose data pins toggle is bank N:\n"
                        "put its U-number into MOJO2.CFG, TEXCHIP=b0,b1,b2,b3 (e.g. U1,U2,U3,U4).");
            tex_cfg_mem(R.tex_mb ? R.tex_mb : 2);
            while (!kbhit()) {
                memset(g_bank_val, 0, sizeof(g_bank_val));
                g_bank_val[sel] = (n & 1) ? 0xFFFF : 0x0000;
                tex_write_block(0, 0, 0, 256, 4, gen_bank, NULL);
                if ((++n & 15) == 0) loop_count(n);
                if (g_fifo_stuck) { out("FIFO stuck - TMU not accepting writes.\n"); recover(); break; }
            }
            break;
        case 'b': case 'B':
            tex_bank_level();
            continue;
        case 'c': case 'C':
            fb_chip_level();
            continue;
        case '6':
            loop_banner("Clock idle", "The graphics clock keeps running. TMU pin 186 should show it.");
            while (!kbhit()) loop_count(n);
            break;
        default:
            continue;
        }
        if (kbhit()) wait_key();
    }
}

/* ===================================================================== */
/* texture memory for the menu header: known once section 7 ran */
static const char *tex_mb_text(void)
{
    static char t[16];
    int mb = R.texsize.ran ? R.tex_mb : R.tex_mb_start;
    if (!mb) return "? MB";
    sprintf(t, "%d MB", mb);
    return t;
}

static void draw_menu(void)
{
    char b[100];
    int y = 3;
    con_cls(A_NORM);
    con_fill(0, 0, 80, A_HEAD, ' ');
    con_text(1, 0, A_HEAD, "MOJO2 " MOJO2_VERSION "  -  Voodoo Graphics (SST-1) diagnostics       based on 3dfx sst1init");
    if (pci_bus >= 0)
        sprintf(b, " Voodoo1 FBI rev %d  bus %d dev %d  DAC %s  FB %d MB  TEX %s  clock %d MHz",
                R.fbi_rev, pci_bus, pci_dev,
                R.dac_type == 0 ? "ATT20C409" : R.dac_type == 1 ? "ICS5342" : R.dac_type == 2 ? "TVP3409" : "?",
                R.fb_mb_3dfx, tex_mb_text(), g_grxclk);
    else sprintf(b, " No Voodoo Graphics board found");
    con_text(0, 1, R.init.pass ? A_INFO : A_FAIL, b);
    con_text(2, y++, A_KEY, "A"); con_text(6, y - 1, A_MENU, "Run all tests (recommended, under a minute)");
#define MI(key, sec, txt, tr, ok) do { con_text(2, y, A_KEY, key); con_text(6, y, A_DIM, sec); \
        con_text(11, y, A_MENU, txt); sprintf(b, "[%s]", st(tr)); \
        con_text(66, y++, (tr)->ran ? ((ok) ? A_PASS : A_FAIL) : A_DIM, b); } while (0)
    {
        char t2[64], t3[64];
        int fbm = R.fb_mb_3dfx ? R.fb_mb_3dfx : 2;
        MI("1", "3", "DAC data bus (FBI <-> RAMDAC)", &R.dacbus, R.dacbus.pass);
        MI("P", "3b", "PCI data lines (register test, no memory)", &R.pcibus, R.pcibus.pass);
        MI("2", "4", "Frame buffer: data lines, 800x600 layout (1.83 MB)", &R.fbaddr, R.fbaddr.pass && R.fbdata.pass);
        MI("W", "4b", "Frame buffer write path map (formats, FIFO, FBI)", &R.wpath, R.wpath.pass);
        MI("O", "4c", "Frame buffer read path: stored or read wrong?", &R.rpath, R.rpath.pass);
        sprintf(t2, "Frame buffer: every cell of all %d MB", fbm);
        MI("F", "4d", t2, &R.fbfull, R.fbfull.pass);
        MI("3", "5", "FBI rendering + dither table", &R.fbirender, R.fbirender.pass);
        MI("4", "6", "TMU link: answers / constants / config readback", &R.tmucfg, R.tmucfg.pass && R.tmuconst.pass);
        sprintf(t3, "Texture memory: data lines + every texel of all %s", tex_mb_text());
        MI("5", "7", t3, &R.texaddr, R.texaddr.pass && R.texdata.pass);
        MI("6", "8", "TF bus 8-bit walking test (TMU -> FBI)", &R.tf, R.tf.pass);
        MI("7", "9", "FT / TF clock delay sweep", &R.ftsweep, R.ftsweep.pass);
        MI("8", "10", "Graphics clock sweep 16-55 MHz", &R.clk, R.clk.pass);
    }
#undef MI
    con_text(2, y, A_KEY, "V"); con_text(6, y++, A_MENU, "Visual test patterns on the monitor (DAC, video, TMU picture)");
    con_text(2, y, A_KEY, "S"); con_text(6, y++, A_MENU, "Scope / meter loops, find a memory chip, clock");
    con_text(2, y, A_KEY, "R"); con_text(6, y++, A_MENU, "Summary and diagnosis");
    con_text(2, y, A_KEY, "L");
    if (log_ok()) con_text(6, y++, A_MENU, "View MOJO2.LOG");
    else con_text(6, y++, A_WARN, "View MOJO2.LOG (there is none: this disk cannot be written)");
    sprintf(b, "This card: %s, replaced %.24s%s", card_known() ? card_name() : "wiring not chosen",
            replaced_nice(), (g_reworked || g_cold) ? ", + rework" : "");
    b[72] = 0;
    con_text(2, y, A_KEY, "C"); con_text(6, y++, (g_replaced || g_reworked || g_cold) ? A_WARN : A_MENU, b);
    sprintf(b, "Long mode (4 memory passes): %s", opt.longmode ? "ON" : "off");
    con_text(2, y, A_KEY, "M"); con_text(6, y, A_MENU, b);
    sprintf(b, "Verbose: %s", opt.verbose ? "ON" : "off");
    con_text(42, y, A_KEY, "D"); con_text(46, y++, A_MENU, b);
    con_text(2, y, A_KEY, "Q"); con_text(6, y, A_MENU, "Quit (monitor back to the VGA card)");
    sprintf(b, "Step trace (test 8): %s", opt.trace ? "ON" : "off");
    con_text(42, y, A_KEY, "T"); con_text(46, y++, opt.trace ? A_WARN : A_MENU, b);
    if (opt.sim) { sprintf(b, "SIMULATED FAULT ACTIVE (/SIM) - results are not real"); con_text(2, y, A_FAIL, b); }
    con_fill(0, con_rows() - 1, 80, A_BAR, ' ');
    con_text(1, con_rows() - 1, A_BAR, log_ok()
             ? "Select a key.  Results are appended to MOJO2.LOG.  ESC stops long tests."
             : "Select a key.  NO LOG: this disk cannot be written.  ESC stops long tests.");
    con_goto(0, con_rows() - 1);
}

static void after_test(void)
{
    outa(A_KEY, "\n  -- press a key for the menu --");
    wait_key();
}

/* 1 = understood. A mistyped name used to run a real test without a word. */
static int parse_sim(const char *s)
{
    /* np parameters, each 0 .. max (texaddr from 17 on) */
    static const struct { const char *n; int id, np, max[3]; } t[] = {
        { "tmudead", SIM_TMUDEAD, 0 }, { "cfgnoise", SIM_CFGNOISE, 0 },
        { "tfbit", SIM_TFBIT, 1, { 15 } }, { "ftbit", SIM_FTBIT, 1, { 31 } },
        { "texlane", SIM_TEXLANE, 2, { 3, 15 } }, { "texaddr", SIM_TEXADDR, 1, { 20 } },
        { "texshort", SIM_TEXSHORT, 3, { 3, 15, 15 } }, { "texweak", SIM_TEXWEAK, 3, { 3, 15, 1 } },
        { "texcas", SIM_TEXCAS, 1, { 3 } },
        { "fbchip", SIM_FBCHIP, 2, { 3, 15 } }, { "fbaddr", SIM_FBADDR, 1, { 9 } },
        { "bridge", SIM_BRIDGE, 2, { 31, 31 } }, { "fbstuck", SIM_FBSTUCK, 1, { 15 } },
        { "chipbridge", SIM_CHIPBRIDGE, 3, { 1, 1, 15 } }, { "pciwr", SIM_PCIWR, 1, { 31 } },
        { "fbiwr", SIM_FBIWR, 3, { 31, 31, 2 } }, { "rdpath", SIM_RDPATH, 2, { 31, 31 } },
        { "dqleak", SIM_DQLEAK, 3, { 15, 15, 15 } }, { "dqdet", SIM_DQDET, 3, { 15, 15, 15 } },
        { "fbopen", SIM_FBOPEN, 2, { 3, 15 } }, { "fbsel", SIM_FBSEL, 2, { 15, 3 } },
        { "hang", SIM_HANG, 1, { 10 } } };
    int v[3] = { 0, 0, 0 }, i, n = 0, len = (int)strcspn(s, ":");
    const char *p = s + len;
    for (i = 0; i < (int)(sizeof(t) / sizeof(t[0])); i++)
        if ((int)strlen(t[i].n) == len && !strnicmp(s, t[i].n, len)) break;
    if (i == (int)(sizeof(t) / sizeof(t[0]))) return 0;
    if (t[i].id == SIM_HANG) {                  /* a section name: 4, 4b ... 10 */
        int k;
        if (*p != ':') return 0;
        if (!stricmp(p + 1, "V") || !stricmp(p + 1, "S")) {       /* the menus */
            strcpy(g_simsec, stricmp(p + 1, "V") ? "S" : "V");
            opt.sim = SIM_HANG; opt.simA = 0;
            return 1;
        }
        for (k = 0; k < NTESTS && stricmp(g_tests[k].sec, p + 1); k++) ;
        if (k == NTESTS || atoi(p + 1) < 4) return 0;
        strcpy(g_simsec, g_tests[k].sec);
        v[0] = atoi(p + 1);
    } else {
        while (*p == ':') {
            char *e;
            long x = strtol(p + 1, &e, 10);
            if (n >= t[i].np || e == p + 1 || x < 0 || x > t[i].max[n]) return 0;
            v[n++] = (int)x;
            p = e;
        }
        if (*p || n != t[i].np || (t[i].id == SIM_TEXADDR && v[0] < 17)) return 0;
    }
    opt.sim = t[i].id; opt.simA = v[0]; opt.simB = v[1]; opt.simC = v[2];
    return 1;
}

static void usage(void)
{
    printf("MOJO2 " MOJO2_VERSION " - Voodoo Graphics (SST-1) diagnostics\n\n"
           "usage: MOJO2 [/AUTO] [/LONG] [/V] [/TRACE] [/NOBANK]\n"
           "  (no option)  interactive menu\n"
           "  /AUTO        run all tests, write MOJO2.LOG, exit\n"
           "  /LONG        4 memory passes instead of 2\n"
           "  /V           verbose (every pattern)\n"
           "  /NOBANK      4 MB frame buffer: test with DRAM banking off (as 2.6 did)\n"
           "  /WARM:<minutes>  /AUTO, then the same checks again and again at 50 MHz:\n"
           "               finds faults that come after minutes or on a warm card\n"
           "  /HOLD:<A-D|T0-T3>:<bit|ALL>:<1|0>[:W|R][:<seconds>]  hold one memory line\n"
           "               for the multimeter, the screen says where to measure\n"
           "  /TRACE       clock sweep writes every step to MOJO2.LOG and commits it\n"
           "               to disk (slow); the last '~' line shows where a PC froze\n"
           "  /SIM:name[:a[:b]]  simulate a fault to see what MOJO2 reports:\n"
           "     tmudead, tfbit:<bit>, ftbit:<bit>, texlane:<bank>:<bit>,\n"
           "     texweak:<bank>:<bit>:<0|1>, texshort:<bank>:<bit>:<bit>,\n"
           "     texcas:<0-3>, texaddr:<17-20>, fbchip:<0-3>:<bit>, fbopen:<0-3>:<bit>,\n"
           "     fbaddr:<ybit>, cfgnoise,\n"
           "     fbsel:<chipmask>:<0 dead|1 low byte|2 high byte|3 address>,\n"
           "     bridge:<ad>:<ad>, fbstuck:<bit>, pciwr:<ad>,\n"
           "     chipbridge:<0 FB-A+B|1 FB-C+D>:<0 leak|1 short>:<bit>,\n"
           "     fbiwr:<ad>:<ad>:<0 lfb+tex|1 16-bit only|2 all fifo>,\n"
           "     dqleak:<chipmask>:<bit>:<bit>, dqdet:<chipmask>:<bit>:<bit>,\n"
           "     rdpath:<ad>:<ad>, hang:<section 4-10, V, S> (it stops answering)\n\n"
           "Run from plain DOS (no EMM386, no Windows). MOJO2.EXE needs no other file.\n");
}

/* 3dfx's licence (section 3.2 g) asks interactive programs built on its code
   to show this announcement, word for word, when they start. Sections 1 and 2
   scroll it away at once, so it stays up for 3 s or until a key is pressed. */
static void notice_3dfx(void)
{
    clock_t t0;
    outa(A_DIM,
         "Contains 3dfx's open-source SST-1 init code:\n"
         "COPYRIGHT 3DFX INTERACTIVE, INC. 1999, ALL RIGHTS RESERVED THIS SOFTWARE IS\n"
         "FREE AND PROVIDED \"AS IS,\" WITHOUT WARRANTY OF ANY KIND, EITHER EXPRESSED OR\n"
         "IMPLIED. THERE IS NO RIGHT TO USE THE GLIDE TRADEMARK WITHOUT PRIOR WRITTEN\n"
         "PERMISSION OF 3DFX INTERACTIVE, INC. SEE THE 3DFX GLIDE GENERAL PUBLIC LICENSE\n"
         "FOR A FULL TEXT OF THE DISTRIBUTION AND NON-WARRANTY PROVISIONS (REQUEST COPY\n"
         "FROM INFO@3DFX.COM).\n"
         "This product uses DOS/32 Advanced DOS Extender technology.\n"
         "Licence texts: LICENSE.TXT\n");
    t0 = clock();
    while (!kbhit() && clock() - t0 < 3 * CLOCKS_PER_SEC) ;
    if (kbhit()) wait_key();
}

int main(int argc, char **argv)
{
    int i;
    memset(&opt, 0, sizeof(opt));
    memset(&R, 0, sizeof(R));
    /* -1 = no bridge found. With 0 the reports of the frame buffer and texture
       tests "agreed" on bit 0 before either had run (menu P, then R). */
    R.pci_ka = R.pci_jb = R.fb_ka = R.fb_jb = R.tx_ka = R.tx_jb = R.wp_ka = R.wp_jb = -1;
    for (i = 1; i < argc; i++) {
        if (!stricmp(argv[i], "/AUTO")) opt.autorun = 1;
        else if (!stricmp(argv[i], "/LONG")) opt.longmode = 1;
        else if (!stricmp(argv[i], "/V")) opt.verbose = 1;
        else if (!stricmp(argv[i], "/TRACE")) opt.trace = 1;
        else if (!stricmp(argv[i], "/NOBANK")) opt.nobank = 1;
        else if (!strnicmp(argv[i], "/WARM:", 6) && atoi(argv[i] + 6) > 0 && atoi(argv[i] + 6) <= 1440) {
            opt.warm = atoi(argv[i] + 6);
            opt.autorun = 1;
        }
        else if (!strnicmp(argv[i], "/HOLD", 5)) {
            if (hold_parse(argv[i] + 5)) { opt.hold = 1; continue; }
            usage();
            printf("\n%s: not understood. Example: /HOLD:B:7:1 holds bit 7 of frame buffer\n"
                   "chip FB-B high, /HOLD:T0:12:0 bit 12 of texture bank 0 low.\n", argv[i]);
            return 2;
        }
        else if (!strnicmp(argv[i], "/SIM:", 5) && parse_sim(argv[i] + 5)) ;
        else if (!strnicmp(argv[i], "/SIM", 4)) {
            usage();
            printf("\n%s: no such simulated fault, or a number is missing or too big.\n"
                   "The list is above. Nothing was tested.\n", argv[i]);
            return 2;
        }
        else { usage(); return 0; }
    }
    /* Ctrl-C and Ctrl-Break ended MOJO2 on the spot, at the next DOS call:
       no hw_close(), and in menu V the monitor stayed switched to the Voodoo
       with the DOS prompt behind it. ESC is the key that stops things. */
    signal(SIGINT, SIG_IGN);
#ifdef SIGBREAK
    signal(SIGBREAK, SIG_IGN);
#endif
    con_init();
    cfg_load();
    log_open("MOJO2.LOG");
    if (opt.autorun) con_cls(A_NORM);
    outa(A_TITLE, "MOJO2 " MOJO2_VERSION " - Voodoo Graphics (SST-1) diagnostics, based on 3dfx sst1init\n");
    /* Up to 2.15 nothing said so: the tests ran, "Log: MOJO2.LOG" stood on
       the screen and menu L did nothing. */
    if (!log_ok())
        warnl("MOJO2.LOG cannot be written in this folder (write-protected disk, CD,\n"
              "         full disk): the results are on the screen only.\n");
    if (!opt.autorun) notice_3dfx();
    if (opt.sim) outa(A_FAIL, "*** SIMULATED FAULT %d (%d,%d) - results are NOT real ***\n", opt.sim, opt.simA, opt.simB);
    t_pci();
    i = setjmp(g_guard_jmp);
    if (!i) t_init_info();
    else hung_report(i, "2", "init");
    g_r0 = R;
    if (opt.hold) {                             /* /HOLD: one line for the multimeter */
        i = 1;
        if (!R.init.pass) out("  The card could not be started: no line to hold.\n");
        else { guarded_menu(hold_cmdline, "S", "/HOLD"); i = g_dead; }
        if (!g_dead) hw_close();
        log_close();
        return i;
    }
    if (opt.autorun) {
        run_all();
        hw_close();
        log_close();
        return (R.tmucfg.pass && R.fbaddr.pass && R.texaddr.pass && !R.hung &&
                !(R.warm_fb | R.warm_tex | R.warm_pic)) ? 0 : 1;
    }
    out("\n  -- press a key for the menu --");
    wait_key();
    for (;;) {
        int k;
        draw_menu();
        k = wait_key();
        if (k >= 'a' && k <= 'z') k -= 32;
        if (k == 'Q' || k == 27) break;
        con_cls(A_NORM);
        for (i = 0; i < NTESTS && g_tests[i].key != k; i++) ;
        if (i < NTESTS) { g_waited = 0; revive(); run_test(&g_tests[i]); after_test(); continue; }
        if (k == 'V' || k == 'S') {
            revive();
            /* not on a card that already stopped answering: the tests say
               "skipped" then, and so do these */
            if (g_dead) {
                outa(A_WARN, "  %s need a card that answers: not started.\n",
                     k == 'V' ? "The test pictures" : "The scope / meter loops");
                after_test();
                continue;
            }
        }
        switch (k) {
        case 'A': run_all(); after_test(); break;
        case 'C': replaced_menu(); break;
        case 'V': guarded_menu(visual_menu, "V", "the test pictures"); break;
        case 'S': guarded_menu(scope_menu, "S", "a scope / meter loop"); break;
        case 'R': t_pci_after(); verdict(); result_page(-1); after_test(); break;
        /* the viewer opens the log a second time: commit it first, or DOS shows
           the file only as long as it was at the last commit (see log_sync) */
        case 'L':
            /* no log of this session: an old MOJO2.LOG that is still on the
               (write-protected) disk is not shown as if it were this run's */
            if (log_ok()) { log_sync(g_logsync); pager("MOJO2.LOG"); }
            break;
        case 'M': opt.longmode = !opt.longmode; break;
        case 'D': opt.verbose = !opt.verbose; break;
        case 'T': opt.trace = !opt.trace; break;
        }
    }
    hw_close();
    log_close();
    con_cls(A_NORM);
    printf("MOJO2: monitor returned to the VGA card. %s\n",
           log_ok() ? "Log: MOJO2.LOG" : "No log: MOJO2.LOG could not be written.");
    return 0;
}
