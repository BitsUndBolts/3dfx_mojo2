/*
 * MOJO2 - which memory chip and which pin is it?
 *
 * Copyright (c) 2026 BitsUndBolts, MIT License (see LICENSE).
 *
 * MOJO2 measures chips (frame buffer) and banks (texture memory). This file
 * turns them into chip names and pins with the wiring table of the card that
 * was chosen (menu C, or CARD= in MOJO2.CFG). The tables are generated from
 * docs/wiring/ by docs/boardview/build.py.
 *
 * Where a name comes from, best first:
 *   1. the table, when the chips were measured on a card
 *   2. what the owner found with the scope menu (FBCHIP= / TEXCHIP=)
 *   3. the table, when it is only assumed: the name gets a '?' or "(likely)"
 *   4. no name: "FB-B", "bank-0 chip"
 */
#include "mojo2.h"

typedef struct {
    const char *key, *name;
    int traced;                      /* 2 = every data line measured on a real card, 1 = every
                                        chip (other lines assumed straight), 0 = assumed */
    const char *fb[4], *tx[4];       /* frame buffer DRAM 0-3 / TMU data group 0-3 */
    unsigned char fbpin[64], txpin[64];
} CardWiring;

#include "wiretab.h"

int g_card = 0;
char g_fbname[4][8], g_txname[4][8];         /* MOJO2.CFG FBCHIP= / TEXCHIP= */

/* ---------------- the card ---------------- */
int card_count(void) { return W_CARDS; }
const char *card_key(int c) { return w_card[c].key; }
const char *card_name(void) { return w_card[g_card].name; }
int card_known(void) { return g_card > 0; }
int card_traced(void) { return w_card[g_card].traced; }

int card_set(const char *key)
{
    int c;
    for (c = 0; c < W_CARDS; c++)
        if (!stricmp(key, w_card[c].key)) { g_card = c; return 1; }
    return 0;
}

/* results are strings in one of a few static buffers, so that several can be
   used in one out() call */
static char *slot(void)
{
    static char b[12][48];
    static int n = 0;
    n = (n + 1) % 12;
    b[n][0] = 0;
    return b[n];
}

static int digits(const char *s)
{
    if (!*s) return 0;
    for (; *s; s++) if (*s < '0' || *s > '9') return 0;
    return 1;
}

/* an owner's entry: a name (U9) or a position counted on the board (3) */
static void own_name(char *o, const char *s) { sprintf(o, digits(s) ? "chip %s" : "%s", s); }

/* ---------------- frame buffer: chip 0-3 = FB-A .. FB-D (px_chip) ---------------- */
int fb_fbi_pin(int chip, int bit) { return w_fbi_pin[(chip & 3) * 16 + (bit & 15)]; }
int fb_dq_pin(int chip, int bit) { return w_card[g_card].fbpin[(chip & 3) * 16 + (bit & 15)]; }

/* FB_CAS0-3: one per chip, drives its LCAS and UCAS. FB_RAS_A = FB-A + FB-B,
   FB_RAS_B = FB-C + FB-D, like the address lines. WE (FBI pin 123) and OE (130)
   go to all four chips. Pin numbers: FBI pinout. Who shares what: measured on
   the reference board, card out (docs/WIRING.md). */
int fb_cas_fbi_pin(int chip) { return 126 + (chip & 3); }
int fb_ras_fbi_pin(int chip) { return (chip & 2) ? 124 : 125; }

/* TEX_CAS0-3 (TMU pins 131, 132, 134, 135): low and high byte of banks 0 + 1,
   then of banks 2 + 3. Which chips share a line: measured on the reference board. */
int tex_cas_tmu_pin(int bank, int high) { return ((bank & 2) ? 134 : 131) + (high ? 1 : 0); }

static int io_of_pin(int pin)                /* SOJ-40 256K x 16: pin -> I/O number */
{
    static const unsigned char dq[16] = { 2, 3, 4, 5, 7, 8, 9, 10, 31, 32, 33, 34, 36, 37, 38, 39 };
    int i;
    for (i = 0; i < 16; i++) if (dq[i] == pin) return i;
    return -1;
}
int fb_io(int chip, int bit) { return io_of_pin(fb_dq_pin(chip, bit)); }

/* 0 = the chip has no name yet, 1 = a name that is only assumed, 2 = sure */
int fbchip_sure(int chip)
{
    chip &= 3;
    if (card_traced() || g_fbname[chip][0]) return 2;
    return card_known() ? 1 : 0;
}

const char *fbchip(int chip)
{
    char *b = slot();
    chip &= 3;
    if (card_traced()) strcpy(b, w_card[g_card].fb[chip]);
    else if (g_fbname[chip][0]) own_name(b, g_fbname[chip]);
    else if (card_known()) sprintf(b, "%s?", w_card[g_card].fb[chip]);
    else sprintf(b, "FB-%c", 'A' + chip);
    return b;
}

/* "FB-A (U9)", or "FB-A" while the chip has no name */
const char *fb_name(int chip)
{
    char *b = slot();
    chip &= 3;
    sprintf(b, "FB-%c", 'A' + chip);
    if (fbchip_sure(chip)) sprintf(b + 4, " (%s)", fbchip(chip));
    return b;
}

/* "FB_DATA_23: FBI pin 53, DRAM FB-B (U10) pin 10 = I/O7"; FB-A..D is the
   chip's name in NETLIST.TXT and in the board view */
void fb_dq_name(int chip, int bit, char *buf)
{
    chip &= 3; bit &= 15;
    sprintf(buf, "FB_DATA_%d: FBI pin %d, DRAM FB-%c", chip * 16 + bit, fb_fbi_pin(chip, bit), 'A' + chip);
    if (fbchip_sure(chip)) sprintf(buf + strlen(buf), " (%s)", fbchip(chip));
    sprintf(buf + strlen(buf), " pin %d = I/O%d", fb_dq_pin(chip, bit), fb_io(chip, bit));
}

void fb_dq_short(int chip, int bit, char *buf)
{
    chip &= 3;
    sprintf(buf, "%s bit %d = FBI pin %d / DRAM pin %d", fb_name(chip), bit, fb_fbi_pin(chip, bit),
            fb_dq_pin(chip, bit));
}

/* ---------------- texture memory: bank 0-3 ---------------- */
/* The TMU data groups that can be this bank, as a bit mask. Which group holds
   which texel parity is decided inside the TMU, the same on every card. */
static int bank_groups(int bank) { return w_bank_groups[bank & 3]; }
static int first_group(int bank)
{
    int g, m = bank_groups(bank);
    for (g = 0; g < 3; g++) if (m & (1 << g)) break;
    return g;
}

/* DRAM pin of a texel bit. While a bank is open between two groups this is the
   pin of the first one; every card known so far is wired the same in both. */
int tex_dq_pin(int bank, int bit) { return w_card[g_card].txpin[first_group(bank) * 16 + (bit & 15)]; }
int tex_io(int bank, int bit) { return io_of_pin(tex_dq_pin(bank, bit)); }

int txchip_sure(int bank)
{
    bank &= 3;
    if (card_traced() && w_bank_sure[bank] == 2) return 2;
    if (g_txname[bank][0]) return 2;
    return card_known() ? 1 : 0;
}

/* "U1", "U2 (likely)", "U3 or U4", "bank-0 chip" */
const char *txchip(int bank)
{
    char *b = slot();
    const CardWiring *w = &w_card[g_card];
    int g, m;
    bank &= 3;
    m = bank_groups(bank);
    if (txchip_sure(bank) == 2) {
        if (card_traced() && w_bank_sure[bank] == 2) strcpy(b, w->tx[first_group(bank)]);
        else own_name(b, g_txname[bank]);
    } else if (card_known()) {
        for (g = 0; g < 4; g++)
            if (m & (1 << g))
                sprintf(b + strlen(b), "%s%s%s", b[0] ? " or " : "", w->tx[g], card_traced() ? "" : "?");
        if (card_traced() && w_bank_sure[bank] == 1) strcat(b, " (likely)");
    } else sprintf(b, "bank-%d chip", bank);
    return b;
}

/* "bank 0 (s even, t even)", with " = U1" when the chip has a name */
const char *tex_bank_name(int bank)
{
    static char buf[4][72];
    bank &= 3;
    sprintf(buf[bank], "bank %d (s %s, t %s)%s%s", bank, (bank & 1) ? "odd" : "even",
            (bank & 2) ? "odd" : "even", txchip_sure(bank) ? " = " : "", txchip_sure(bank) ? txchip(bank) : "");
    return buf[bank];
}

/* TMU pins of two bits of one bank: "66/67", or "85/86 or 123/124" while it is
   open which group the bank is. b1 == b2: one pin. */
const char *tex_tmu_pins(int bank, int b1, int b2)
{
    char *b = slot();
    int g, m = bank_groups(bank);
    for (g = 0; g < 4; g++)
        if (m & (1 << g))
            sprintf(b + strlen(b), b1 == b2 ? "%s%d" : "%s%d/%d", b[0] ? " or " : "",
                    w_tmu_pin[g * 16 + (b1 & 15)], w_tmu_pin[g * 16 + (b2 & 15)]);
    return b;
}
