/*
 * MOJO2 - measure one data line with a multimeter (menu S -> H, /HOLD)
 *
 * Copyright (c) 2026 BitsUndBolts, MIT License (see LICENSE).
 *
 * The tests end at "bit 7 of FB-B". This holds exactly that line at 1 or 0
 * and says where to put the probe, so that a multimeter can tell the rest:
 * does the level arrive at the DRAM pin?
 *
 * Frame buffer lines have two ways to be driven:
 *   W  the FBI fills one memory tile again and again: only the FBI drives the
 *      line. Good level at the DRAM = FBI, trace and resistor are fine.
 *   R  the FBI reads the tile and writes it back: the DRAM drives the line
 *      half of the time (the loop of S -> C, 2.17).
 * Texture lines are held by letting the TMU read: the DRAM drives them.
 *
 * Levels, measured with a multimeter on the 3dfx reference board at 16 MHz:
 *   frame buffer  4.6 V HIGH, 0 V LOW: one line held, W and R alike (all lines
 *                 of a chip held with R: 4.6 V and 0.36 V)
 *   texture       4.2 - 4.3 V HIGH, 0 V LOW: one line or all lines of a chip
 *   control pins of U9, average of fast pulses, 4.6 V when nothing is drawn:
 *                 RAS 3.15 V with R, CAS 3.9 V with R, WE 3.9 - 4 V with R and
 *                 0.2 - 0.4 V with W. The FBI strobes the RAS lines of both
 *                 pairs together, whichever pair works.
 */
#include "mojo2.h"

typedef struct { int tex, chip, bit; } Line;       /* bit -1 = all 16 */

/* SOJ-40, 256K x 16: what is on a pin */
static const char *pin_what(int pin)
{
    static const char *t[41] = { "", "+5 V", "I/O0", "I/O1", "I/O2", "I/O3", "+5 V", "I/O4", "I/O5", "I/O6",
        "I/O7", "not used", "not used", "WE", "RAS", "not used", "A0", "A1", "A2", "A3", "+5 V", "GND",
        "A4", "A5", "A6", "A7", "A8", "OE", "UCAS", "LCAS", "not used", "I/O8", "I/O9", "I/O10", "I/O11",
        "GND", "I/O12", "I/O13", "I/O14", "I/O15", "GND" };
    return pin >= 1 && pin <= 40 ? t[pin] : "";
}

static int line_pin(const Line *l)
{
    int b = l->bit < 0 ? 1 : l->bit;               /* all lines: pin 3, between two of them */
    return l->tex ? tex_dq_pin(l->chip, b) : fb_dq_pin(l->chip, b);
}

/* the lines the tests found bad: frame buffer first, then texture memory */
static int bad_lines(Line *o, int max)
{
    int l, b, n = 0, m;
    if (!fb_select_fault(&m))
        for (l = 0; l < 4; l++) {
            FxU16 x = (FxU16)(R.fb_s0[l] | R.fb_s1[l] | R.fb_xor[l]);
            for (b = 0; b < 16 && n < max; b++)
                if ((x >> b) & 1) { o[n].tex = 0; o[n].chip = l; o[n++].bit = b; }
        }
    if (!n)                                         /* else the texels came through a bad frame buffer */
        for (l = 0; l < 4; l++) {
            FxU16 x = (FxU16)(R.tb_s0[l] | R.tb_s1[l] | R.tb_xor[l]);
            for (b = 0; b < 16 && n < max; b++)
                if ((x >> b) & 1) { o[n].tex = 1; o[n].chip = l; o[n++].bit = b; }
        }
    return n;
}

/* the first bad line as a /HOLD option, "" = none. Not for a whole dead chip. */
const char *hold_option(void)
{
    static char b[20];
    Line l[17];
    int n = bad_lines(l, 17);
    b[0] = 0;
    if (n && n < 17) sprintf(b, l[0].tex ? "/HOLD:T%d:%d:1" : "/HOLD:%c:%d:1",
                             l[0].tex ? l[0].chip : 'A' + l[0].chip, l[0].bit);
    return b;
}

/* line i (0 ..) of the bad ones for MOJO2.RES, 0 = no more */
int bad_line_text(int i, char *buf)
{
    static const char *kind[] = { "", " OPEN", " LOW", " HIGH" };
    Line l[17];
    int v, n = bad_lines(l, 17), k = 0;
    if (n > 16 || i >= n) return 0;
    if (l[i].tex) sprintf(buf, "T%d:%d %s pin %d, TMU pin %s", l[i].chip, l[i].bit, txchip(l[i].chip),
                          line_pin(&l[i]), tex_tmu_pins(l[i].chip, l[i].bit, l[i].bit));
    else {
        for (v = 0; v < R.ia_n; v++) if (R.ia_v[v] == l[i].chip * 16 + l[i].bit) k = R.ia_line[v];
        sprintf(buf, "%c:%d %s pin %d, FBI pin %d%s", 'A' + l[i].chip, l[i].bit, fbchip(l[i].chip),
                line_pin(&l[i]), fb_fbi_pin(l[i].chip, l[i].bit), kind[k & 3]);
    }
    return 1;
}

static FxU16 g_hold_val[4];
static FxU16 gen_hold(FxU32 addr, int s, int t, void *ctx)
{
    (void)addr; (void)ctx;
    return g_hold_val[tex_bank(s, t)];
}

/* set up; the number of pixels that read back wrong on the held line(s) */
static int hold_setup(const Line *l, int level, int mode, int *x0, FxU16 *val, int *checked)
{
    FxU16 mask = l->bit < 0 ? 0xFFFF : (FxU16)(1u << l->bit);
    FxU16 v = level ? mask : (FxU16)~mask;         /* the other lines get the other level */
    int x, y, bad = 0;
    *checked = 0;
    *val = v;
    if (l->tex) {
        static FxU16 px[256 * 16];
        int i;
        for (i = 0; i < 4; i++) g_hold_val[i] = 0;
        g_hold_val[l->chip] = v;
        tex_cfg_mem(R.tex_mb ? R.tex_mb : 2);
        if (!tex_write_block(0, 0, 0, 256, 256, gen_hold, NULL)) { recover(); return -1; }
        tex_render_block(0, SST_RGB565 | SST_TC_REPLACE | SST_TCA_REPLACE, 0, 0, 256, 256);
        read_block(0, 0, 256, 16, px);
        for (i = 0; i < 256 * 16; i++)
            if (tex_bank(i & 255, i >> 8) == l->chip) { (*checked)++; if ((px[i] ^ v) & mask) bad++; }
        return bad;
    }
    *x0 = (px_chip(0, 0, 0) ^ l->chip) & 2 ? 64 : 0;
    if (mode == 'W') r_fill_loop(*x0, 0, 64, 16, v, 50);
    else {
        FxU32 d = (l->chip & 1) ? (FxU32)v << 16 : v;
        lfb_mode_rw(0, 0);
        for (y = 0; y < 16; y++)
            for (x = *x0; x < *x0 + 64; x += 2) lfb_wr32(x, y, d);
        r_rewrite_block(0, *x0, 0, 64, 16, 200);
    }
    lfb_mode_rw(0, 0);
    for (y = 0; y < 16; y++)
        for (x = *x0; x < *x0 + 64; x += 2) {
            FxU32 d = lfb_rd32(x, y);
            FxU16 g = (FxU16)((l->chip & 1) ? d >> 16 : d);
            (*checked)++;
            if ((g ^ v) & mask) bad++;
        }
    return bad;
}

static void hold_screen(const Line *l, int level, int mode, int bad, int checked, int nbad, int ibad)
{
    char b[120], bits[20], nb[60];
    FILE *lf = logf;
    int pin = line_pin(l), io = l->tex ? tex_io(l->chip, l->bit < 0 ? 1 : l->bit) : fb_io(l->chip, l->bit < 0 ? 1 : l->bit);
    const char *chip = l->tex ? txchip(l->chip) : fbchip(l->chip);
    logf = NULL;                                    /* hold() writes one line per step instead */
    con_cls(A_NORM);
    outa(A_TITLE, "Hold one line        (multimeter, DC volts, card running, black probe on GND)\n\n");
    if (l->bit < 0) strcpy(bits, "ALL 16 lines"); else sprintf(bits, "bit %d", l->bit);
    if (l->tex) sprintf(b, "%s of texture bank %d", bits, l->chip);
    else if (l->bit < 0) sprintf(b, "%s of FB-%c", bits, 'A' + l->chip);
    else fb_dq_name(l->chip, l->bit, b);
    out("  Line     %s\n", b);
    if (l->tex && l->bit >= 0) out("           TMU pin %s\n", tex_tmu_pins(l->chip, l->bit, l->bit));
    outa(A_INFO, "  Probe    %s pin %d (I/O%d)", chip, pin, io);
    nb[0] = 0;
    if (pin > 1) sprintf(nb, "pin %d %s", pin - 1, pin_what(pin - 1));
    if (pin < 40) sprintf(nb + strlen(nb), "%spin %d %s", nb[0] ? ", " : "", pin + 1, pin_what(pin + 1));
    out("   next to it: %s\n", nb);
    if (!strcmp(pin_what(pin - 1), "+5 V") || !strcmp(pin_what(pin + 1), "+5 V"))
        outa(A_FAIL, "           CAREFUL: do not slip, +5 V is right next to it.\n");
    outa(A_TITLE, "  Now      %s", level ? "HIGH" : "LOW");
    if (l->bit >= 0) out(level ? ", other lines LOW" : ", other lines HIGH");
    else if (l->tex || mode == 'R') out(", the other chips LOW");
    out(l->tex ? "   (the DRAM drives it)\n" : mode == 'W' ? "   (the FBI drives it, FB-%c + %c alike)\n" : "   (FBI and DRAM drive it)\n",
        'A' + (l->chip & 2), 'B' + (l->chip & 2));
    out("  Good     HIGH about %s V, LOW below 0.4 V (measured on one card)\n", l->tex ? "4.2" : "4.6");
    if (bad < 0) outa(A_FAIL, "  Check    the TMU takes no texels: do not trust the level\n");
    else if (bad) outa(A_WARN, "  Check    reads back wrong in %d of %d pixels\n", bad, checked);
    else outa(A_PASS, "  Check    reads back right (%d pixels)\n", checked);
    if (l->tex)
        out("\n  HIGH and LOW both good here: the DRAM is fine. Left: the way to the TMU.\n"
            "  HIGH too low:  short to GND, or the DRAM does not drive this pin\n"
            "  LOW too high:  short to +5 V or to another line\n");
    else if (mode == 'W')
        out("\n  HIGH and LOW both good here: FBI, trace and resistor are fine up to this pin.\n"
            "                 Left: the joint of this pin, or the DRAM itself.\n"
            "  HIGH too low:  open on the way from the FBI, short to GND, or a dead FBI pin\n"
            "  LOW too high:  short to +5 V or to another line\n");
    else
        out("\n  W good, R bad: the DRAM does not store or drive this line.\n"
            "  W bad:         the FBI's level does not arrive. Look between FBI and here.\n");
    if (!l->tex)
        out(mode == 'W'
            ? "  Control pins:  13 WE 0.3 V. Press R, it has to jump to 3.9 V\n"
            : "  Control pins:  14 RAS 3.2 V, 28 CAS 3.9 V, 13 WE 3.9 V (W: 0.3 V)\n"
              "                 A steady 4.6 V: the FBI's pulses do not get here\n");
    out("  Touch the pad as well as the pin: a difference = open joint.\n"
        "  Compare with the same pin of a good chip.\n\n");
    if (nbad) outa(A_WARN, "  The tests found %d bad line%s%s\n", nbad, nbad > 1 ? "s" : "",
                   ibad ? ": N = the next one." : ", this is the first one.");
    outa(A_KEY, "  1 0 level   + - bit   * all bits   A-D frame buffer   4-7 texture bank 0-3\n"
                "%s   ESC back\n", l->tex ? "  N next bad line" : "  N next bad line   W FBI drives   R FBI + DRAM");
    logf = lf;
}

/* seconds: 0 = until a key. Every step goes into the log, for the one who reads
   the numbers later. 0 = the card hung (does not come back then) */
static void hold(Line l, int level, int mode, long seconds)
{
    Line bl[64];
    int nb = bad_lines(bl, 64), ib = 0, k, x0 = 0, bad, checked;
    clock_t t0 = clock();
    FxU16 v;
    con_showcursor(0);
    if (nb > 32) nb = 0;                            /* a dead chip or bus: no line to follow */
    layout_800();
    for (;;) {
        unsigned long n = 0;
        layout_800();
        bad = hold_setup(&l, level, mode, &x0, &v, &checked);
        hold_screen(&l, level, mode, bad, checked, nb, ib);
        if (logf) {
            fprintf(logf, "-- hold %s%c bit %d %s, %s: %d of %d pixels read back wrong; probe %s pin %d\n",
                    l.tex ? "texture bank " : "FB-", l.tex ? '0' + l.chip : 'A' + l.chip, l.bit,
                    level ? "HIGH" : "LOW", l.tex ? "DRAM drives" : mode == 'W' ? "FBI drives" : "FBI + DRAM drive",
                    bad, checked, l.tex ? txchip(l.chip) : fbchip(l.chip), line_pin(&l));
            fflush(logf);
        }
        while (!kbhit()) {
            if (l.tex) tex_render_block(0, SST_RGB565 | SST_TC_REPLACE | SST_TCA_REPLACE, 0, 0, 256, 256);
            else if (mode == 'W') r_fill_loop(x0, 0, 64, 16, v, 500);
            else r_rewrite_block(0, x0, 0, 64, 16, 500);
            if ((++n & 15) == 0) {
                long s = (long)((clock() - t0) / CLOCKS_PER_SEC);
                char b[40];
                sprintf(b, "  %ld s   %d MHz   ", seconds ? seconds - s : s, g_grxclk);
                con_text(0, con_rows() - 1, A_INFO, b);
                if (seconds && s >= seconds) { hw_reinit(); return; }
            }
        }
        k = wait_key();
        if (k >= 'a' && k <= 'z') k -= 32;
        if (k == '1' || k == '0') level = k - '0';
        else if (k == ' ') level = !level;
        else if (k == '+' || k == '=') l.bit = (l.bit + 1) & 15;
        else if (k == '-') l.bit = l.bit <= 0 ? 15 : l.bit - 1;
        else if (k == '*') l.bit = -1;
        else if (k >= 'A' && k <= 'D') { l.tex = 0; l.chip = k - 'A'; }
        else if (k >= '4' && k <= '7') { l.tex = 1; l.chip = k - '4'; }
        else if (k == 'N' && nb) { ib = (ib + 1) % nb; l = bl[ib]; }
        else if (k == 'W' || k == 'R') mode = k;
        else if (k == 27) break;
    }
    hw_reinit();
}

/* menu S -> H: starts at the first line the tests found bad */
void hold_menu(void)
{
    Line l[17], first;
    int n = bad_lines(l, 17);
    first.tex = 0; first.chip = 0; first.bit = 0;
    hold(n && n < 17 ? l[0] : first, 1, 'W', 0);
}

/* /HOLD:<A-D or T0-T3>:<bit 0-15 or ALL>:<1|0>[:<W|R>][:<seconds>] */
static Line g_hl;
static int g_hlevel, g_hmode = 'W';
static long g_hsec = 0;
int hold_parse(const char *s)
{
    char *e;
    if (*s != ':') return 0;
    s++;
    if ((*s | 32) == 't') {
        g_hl.tex = 1; s++;
        if (*s < '0' || *s > '3') return 0;
        g_hl.chip = *s++ - '0';
    } else {
        g_hl.tex = 0;
        if ((*s | 32) < 'a' || (*s | 32) > 'd') return 0;
        g_hl.chip = (*s++ | 32) - 'a';
    }
    if (*s++ != ':') return 0;
    if (!strnicmp(s, "ALL", 3)) { g_hl.bit = -1; s += 3; }
    else {
        long b = strtol(s, &e, 10);
        if (e == s || b < 0 || b > 15) return 0;
        g_hl.bit = (int)b; s = e;
    }
    if (*s++ != ':' || (*s != '0' && *s != '1')) return 0;
    g_hlevel = *s++ - '0';
    if (*s == ':' && ((s[1] | 32) == 'w' || (s[1] | 32) == 'r')) { g_hmode = s[1] & ~32; s += 2; }
    if (*s == ':') {
        g_hsec = strtol(s + 1, &e, 10);
        if (e == s + 1 || g_hsec < 1 || g_hsec > 86400L) return 0;
        s = e;
    }
    return *s == 0;
}
void hold_cmdline(void) { hold(g_hl, g_hlevel, g_hmode, g_hsec); }
