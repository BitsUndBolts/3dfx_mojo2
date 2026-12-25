/*
 * Native test build of MOJO2 (test/native/README.md): a fake Voodoo behind the
 * PCI / platform layer.
 * Not part of MOJO2. Lets the real source run under ASan/UBSan against
 * hardware that is dead, stuck or garbage - the cases no real card and no
 * emulator provides on demand.
 *
 * M2_FAKE selects the behaviour:
 *   ok        status idle, FIFO empty, registers = RAM, ICS5342 DAC answers,
 *             frame buffer = RAM with front, back and aux buffer of their own,
 *             texture window = RAM. Nothing renders, the TMU sends nothing.
 *   alias     like ok, but front, back and aux buffer share their cells
 *   busy      like ok, but the status register is always busy
 *   busylate  ok during init, busy from M2_LATE register reads on
 *   tmuhang   like ok, but every textured triangle leaves the TMU busy until
 *             the next reset (a TMU without a clock, for example)
 *   tmubusy   like ok, but the TMU is busy from power-on, also after a reset
 *   fifofull  PCI FIFO never has room
 *   ones      every register read gives FFFFFFFF, memory windows read FF
 *   zeros     every register read gives 0
 *   random    status random, registers RAM
 *   nodac     ok, but the DAC returns FF for everything
 *   nopci     no PCI device answers at all
 *   novoodoo  only a host bridge answers
 *   nearid    a device with ID 121A:0003 instead of 121A:0001 (one bit off),
 *             class 04 like a Voodoo1: a Voodoo1 with PCI AD17 stuck high
 *   voodoo2   a Voodoo2 (121A:0002) instead of a Voodoo1
 *   banshee, voodoo3, voodoo5
 *             121A:0003 / 0005 / 0009 with class 03 (display): the real cards
 *   nobar     Voodoo present, BAR0 = 0
 * M2_KEYS: keys for getch(), in order. \e = ESC, \r = Enter, \xNN = hex,
 *          \^ prefix = extended key (0 then code). A key after '~' is also
 *          offered through kbhit() once a "run until key" loop polls for it.
 *          \! is no key: it switches a /SIM fault off from there on (a fault
 *          that goes away during a session).
 * M2_FILL: byte the memory windows are filled with at start (default 00).
 */
#include "mojo2.h"
#include <stddef.h>
#include <sys/mman.h>
#include <signal.h>
#include <unistd.h>
#include "pcilib.h"

#define REGION 0x1000000UL
static unsigned char *mem;
static const char *pers = "ok";
static int is(const char *n) { return !strcmp(pers, n); }

/* ---------------- virtual time ---------------- */
static unsigned long long vt_us = 0;
unsigned long long fake_time_us(void) { return vt_us; }
#undef clock
clock_t m2_clock(void) { vt_us += 1; return (clock_t)vt_us; }

/* counters for the report at exit */
static unsigned long long n_regrd, n_regwr, n_statrd, n_kbhit, n_getch;
static unsigned long late_after = 0;

/* ---------------- registers ---------------- */
static FxU32 regs[16][256];
static FxU32 cfg[2][64];              /* PCI config: dev 0 = bridge, dev 1 = Voodoo */
static int voodoo_dev = 1;
static unsigned char dac[8], pll[16][2], dac_rd;
static int pll_rd_i, pll_rd_ph, pll_wr_i, pll_wr_ph;
static FxU32 rs = 0x1234567;
static FxU32 frand(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs; }

static int tmu_stuck = 0;
static FxU32 status_value(void)
{
    n_statrd++;
    if (is("ones")) return 0xFFFFFFFFUL;
    if (is("zeros")) return 0;
    if (is("random")) return frand();
    if (is("busy") || (is("busylate") && n_regrd > late_after))
        return 0x3F | SST_FBI_BUSY | SST_TMU_BUSY | SST_BUSY;
    if (is("fifofull")) return 0;
    if (tmu_stuck || is("tmubusy")) return 0x3F | SST_TMU_BUSY | SST_BUSY;
    return 0x0FFFF03FUL | ((n_statrd & 64) ? SST_VRETRACE : 0);
}

static void dac_write(FxU32 v)
{
    int addr = (int)((v >> SST_DACDATA_ADDR_SHIFT) & 7), data = (int)(v & 0xFF);
    if (v & SST_DACDATA_RD) {
        if (is("nodac")) { dac_rd = 0xFF; return; }
        if (addr == SST_DACREG_ICS_PLLADDR_DATA) {
            dac_rd = pll[pll_rd_i & 15][pll_rd_ph];
            if (++pll_rd_ph == 2) { pll_rd_ph = 0; pll_rd_i++; }
        } else dac_rd = dac[addr];
        return;
    }
    if (addr == SST_DACREG_ICS_PLLADDR_RD) { pll_rd_i = data; pll_rd_ph = 0; }
    else if (addr == SST_DACREG_ICS_PLLADDR_WR) { pll_wr_i = data; pll_wr_ph = 0; }
    else if (addr == SST_DACREG_ICS_PLLADDR_DATA) {
        pll[pll_wr_i & 15][pll_wr_ph] = (unsigned char)data;
        if (++pll_wr_ph == 2) { pll_wr_ph = 0; pll_wr_i++; }
    }
    dac[addr] = (unsigned char)data;
}

/* The LFB window is plain memory, so MOJO2's direct reads and writes cannot be
   caught. Each buffer (front, back, aux) has a copy of the window instead: when
   lfbMode selects another buffer to READ, the window is swapped. Cells written
   while the write buffer differed from the read buffer are moved to the write
   buffer at that moment (found by comparing with the copy taken at the swap). */
#define LFBSZ 0x400000UL
static unsigned char *fbuf[4], *fsnap;
static int f_rd = 0, f_wr = 0;
static void lfb_select(FxU32 mode)
{
    int rd = (int)((mode >> SST_LFB_READBUFSELECT_SHIFT) & 3), wr = (int)((mode >> SST_LFB_WRITEBUFSELECT_SHIFT) & 3);
    unsigned char *win = mem + 0x400000UL;
    unsigned long i;
    if ((mode & 15) == 15) wr = 2;               /* format ZZ writes the depth / aux buffer */
    if (is("alias") || is("ones")) return;
    if (!fsnap) {
        for (i = 0; i < 4; i++) { fbuf[i] = malloc(LFBSZ); memcpy(fbuf[i], win, LFBSZ); }
        fsnap = malloc(LFBSZ); memcpy(fsnap, win, LFBSZ);
    }
    if (rd == f_rd && wr == f_wr) return;
    if (f_wr != f_rd) {
        /* writes of the last period belong to the write buffer */
        for (i = 0; i < LFBSZ; i += 4)
            if (memcmp(win + i, fsnap + i, 4)) { memcpy(fbuf[f_wr] + i, win + i, 4); memcpy(win + i, fsnap + i, 4); }
    }
    memcpy(fbuf[f_rd], win, LFBSZ);
    memcpy(win, fbuf[rd], LFBSZ);
    memcpy(fsnap, win, LFBSZ);
    f_rd = rd; f_wr = wr;
}

static int in_region(void *p) { return (unsigned char *)p >= mem && (unsigned char *)p < mem + REGION; }

FxU32 sst1InitRead32(FxU32 *addr)
{
    unsigned long off;
    int chip, idx;
    vt_us += 1;
    if (!in_region(addr)) return *addr;
    off = (unsigned long)((unsigned char *)addr - mem);
    if (off >= 0x400000UL) return *addr;            /* LFB / texture window */
    n_regrd++;
    chip = (int)((off >> 10) & 15); idx = (int)((off & 0x3FF) >> 2);
    if (idx == 0) return status_value();
    if (is("ones")) return 0xFFFFFFFFUL;
    if (is("zeros")) return 0;
    if (off == offsetof(Sstregs, fbiInit2) && (cfg[voodoo_dev][0x40 >> 2] & SST_FBIINIT23_REMAP))
        return dac_rd;
    return regs[chip][idx];
}

void sst1InitWrite32(FxU32 *addr, FxU32 data)
{
    unsigned long off;
    vt_us += 1;
    if (!in_region(addr)) { *addr = data; return; }
    off = (unsigned long)((unsigned char *)addr - mem);
    if (off >= 0x400000UL) { *addr = data; return; }
    n_regwr++;
    if (off == offsetof(Sstregs, dacData)) { dac_write(data); return; }
    if (off == offsetof(Sstregs, lfbMode)) lfb_select(data);
    regs[(off >> 10) & 15][(off & 0x3FF) >> 2] = data;
    if (is("tmuhang")) {
        unsigned long reg = off & 0x3FF;
        if (reg == offsetof(Sstregs, triangleCMD) &&
            (regs[0][offsetof(Sstregs, fbzColorPath) >> 2] & SST_ENTEXTUREMAP)) tmu_stuck = 1;
        if (off == offsetof(Sstregs, fbiInit0) && (data & SST_GRX_RESET)) tmu_stuck = 0;
    }
}

/* ---------------- ports: PCI configuration mechanism #1 ---------------- */
static FxU32 cf8;
static FxU32 cfg_rd(void)
{
    int bus = (int)((cf8 >> 16) & 0xFF), dev = (int)((cf8 >> 11) & 31), fn = (int)((cf8 >> 8) & 7);
    int reg = (int)(cf8 & 0xFC);
    if (!(cf8 & 0x80000000UL) || bus || fn || is("nopci")) return 0xFFFFFFFFUL;
    if (dev == 0) return cfg[0][reg >> 2];
    if (dev == voodoo_dev && !is("novoodoo")) return cfg[1][reg >> 2];
    return 0xFFFFFFFFUL;
}
static void cfg_wr(FxU32 v)
{
    int bus = (int)((cf8 >> 16) & 0xFF), dev = (int)((cf8 >> 11) & 31), reg = (int)(cf8 & 0xFC);
    if (bus || dev != voodoo_dev || is("nopci") || is("novoodoo")) return;
    if (reg == 0x00 || reg == 0x08) return;                  /* read-only */
    if (reg == 0x04) { cfg[1][1] = (cfg[1][1] & 0xFFFF0000UL & ~(v & 0xF9000000UL)) | (v & 0xFFFF); return; }
    if (reg == 0x10) { if (v == 0xFFFFFFFFUL) cfg[1][4] = 0xFF000008UL; else cfg[1][4] = (v & 0xFF000000UL) | 8; return; }
    cfg[1][reg >> 2] = v;
}
unsigned long inpd(unsigned port) { vt_us += 1; if (port == 0xCF8) return cf8; if (port == 0xCFC) return cfg_rd(); return 0xFFFFFFFFUL; }
unsigned long outpd(unsigned port, unsigned long v) { vt_us += 1; if (port == 0xCF8) cf8 = (FxU32)v; else if (port == 0xCFC) cfg_wr((FxU32)v); return v; }
unsigned inp(unsigned port) { vt_us += 1; (void)port; return 0; }
unsigned outp(unsigned port, unsigned v) { vt_us += 1; (void)port; return v; }
unsigned inpw(unsigned port) { vt_us += 1; (void)port; return 0xFFFF; }
unsigned outpw(unsigned port, unsigned v) { vt_us += 1; (void)port; return v; }
int int386(int n, union REGS *in, union REGS *out) { (void)n; (void)in; (void)out; return 0; }
int int386x(int n, union REGS *in, union REGS *out, struct SREGS *s) { (void)n; (void)in; (void)out; (void)s; return 0; }

/* ---------------- 3dfx platform layer ---------------- */
static FxBool p_init(void) { return FXTRUE; }
static FxBool p_shut(void) { return FXTRUE; }
static const char *p_ident(void) { return "fake"; }
static FxU8 p_inb(FxU16 port) { (void)port; return 0xFF; }
static FxU16 p_inw(FxU16 port) { (void)port; return 0xFFFF; }
static FxU32 p_inl(FxU16 port) { return (FxU32)inpd(port); }
static FxBool p_outb(FxU16 port, FxU8 d) { (void)port; (void)d; return FXTRUE; }
static FxBool p_outw(FxU16 port, FxU16 d) { (void)port; (void)d; return FXTRUE; }
static FxBool p_outl(FxU16 port, FxU32 d) { outpd(port, d); return FXTRUE; }
static FxBool p_map(FxU32 bus, FxU32 phys, unsigned long *lin, FxU32 *len)
{
    (void)bus; (void)len;
    /* as fxdpmi2.c: below 1 MB the physical address is used as it is, so an
       unassigned BAR (0) comes back as address 0 = "not mapped" */
    *lin = phys < 0x100000UL ? phys : (unsigned long)mem;
    return FXTRUE;
}
static FxBool p_unmap(unsigned long lin, FxU32 len) { (void)lin; (void)len; return FXTRUE; }
static FxBool p_perm(const unsigned long a, const FxU32 l, const FxBool w) { (void)a; (void)l; (void)w; return FXTRUE; }
static FxBool p_msrget(MSRInfo *in, MSRInfo *out) { (void)in; out->msrLo = out->msrHi = 0; return FXFALSE; }
static FxBool p_msrset(MSRInfo *in, MSRInfo *out) { (void)in; (void)out; return FXFALSE; }
static FxBool p_outs(const char *m) { (void)m; return FXTRUE; }
static FxBool p_pass(FxU32 *b, FxU32 l) { (void)b; (void)l; return FXTRUE; }
static const FxPlatformIOProcs procs = { p_init, p_shut, p_ident, p_inb, p_inw, p_inl, p_outb, p_outw, p_outl,
                                         p_map, p_unmap, p_perm, p_msrget, p_msrset, p_outs, p_pass };
FxBool pciPlatformInit(void) { gCurPlatformIO = &procs; return FXTRUE; }

/* ---------------- keyboard ---------------- */
static int keys[4096], kasync[4096], nkeys = 0, kpos = 0, pend = -1;
static unsigned long polls = 0, tail_polls = 0;
static void parse_keys(const char *s)
{
    int as = 0;
    for (; s && *s && nkeys < 4090; s++) {
        if (*s == '~') { as = 1; continue; }
        if (*s == '\\' && s[1]) {
            s++;
            if (*s == 'e') keys[nkeys] = 27;
            else if (*s == 'r') keys[nkeys] = 13;
            else if (*s == 'x') { char h[3] = { s[1], s[2], 0 }; keys[nkeys] = (int)strtol(h, 0, 16); s += 2; }
            else if (*s == '^') { char h[3] = { s[1], s[2], 0 }; keys[nkeys] = 0x100 | (int)strtol(h, 0, 16); s += 2; }
            else if (*s == '!') keys[nkeys] = 0x1000;
            else keys[nkeys] = *s;
        } else keys[nkeys] = (unsigned char)*s;
        kasync[nkeys++] = as; as = 0;
    }
}
int kbhit(void)
{
    vt_us += 20; n_kbhit++;
    if (pend >= 0) return 1;
    if (kpos < nkeys) {
        if (kasync[kpos] && ++polls >= 3) return 1;
        return 0;
    }
    /* script finished: let "run until a key" loops end after a while */
    if (++tail_polls >= 400) return 1;
    return 0;
}
int getch(void)
{
    int k;
    n_getch++; polls = 0; tail_polls = 0;
    if (pend >= 0) { k = pend; pend = -1; return k; }
    while (kpos < nkeys && keys[kpos] == 0x1000) { opt.sim = 0; kpos++; }   /* \! */
    if (kpos < nkeys) k = keys[kpos++];
    else k = (n_getch & 1) ? 27 : 'Q';               /* script over: leave */
    if (k & 0x100) { pend = k & 0xFF; return 0; }
    return k;
}

char *strlwr(char *s) { char *p = s; for (; *p; p++) if (*p >= 'A' && *p <= 'Z') *p += 32; return s; }

/* fake text screen + BIOS data for console.c (patched copy) */
unsigned short fake_vram[132 * 60];
unsigned char fake_bda[0x100];

static void report(void)
{
    fprintf(stderr, "[fake] %s: virtual time %.1f s  reg reads %llu (status %llu)  reg writes %llu  kbhit %llu  getch %llu\n",
            pers, (double)vt_us / 1e6, n_regrd, n_statrd, n_regwr, n_kbhit, n_getch);
}

static void on_alarm(int s) { (void)s; fprintf(stderr, "[fake] WALL-CLOCK TIMEOUT (hang?) after virtual %.1f s\n", (double)vt_us / 1e6); _exit(97); }

__attribute__((constructor)) static void fake_init(void)
{
    const char *e = getenv("M2_FAKE"), *f = getenv("M2_FILL"), *l = getenv("M2_LATE"), *t = getenv("M2_WALL");
    if (e) pers = e;
    late_after = l ? strtoul(l, 0, 0) : 200000UL;
    mem = mmap((void *)0x40000000UL, REGION, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0);
    if (mem == MAP_FAILED) { perror("mmap"); _exit(98); }
    memset(mem + 0x400000UL, f ? (int)strtol(f, 0, 16) : (is("ones") ? 0xFF : 0), REGION - 0x400000UL);
    parse_keys(getenv("M2_KEYS"));
    /* host bridge */
    cfg[0][0] = 0x71908086UL; cfg[0][2] = 0x06000002UL;
    /* Voodoo Graphics */
    cfg[1][0] = is("nearid") ? 0x0003121AUL : 0x0001121AUL;
    cfg[1][1] = 0x00000002UL; cfg[1][2] = 0x04000002UL;
    if (is("voodoo2")) cfg[1][0] = 0x0002121AUL;
    if (is("banshee")) { cfg[1][0] = 0x0003121AUL; cfg[1][2] = 0x03000001UL; }
    if (is("voodoo3")) { cfg[1][0] = 0x0005121AUL; cfg[1][2] = 0x03000001UL; }
    if (is("voodoo5")) { cfg[1][0] = 0x0009121AUL; cfg[1][2] = 0x03000001UL; }
    cfg[1][4] = is("nobar") ? 0 : 0x40000008UL;
    cfg[1][0x3C >> 2] = 0x0000010BUL;
    pll[SST_DACREG_ICS_PLLADDR_GCLK1][0] = SST_DACREG_ICS_PLLADDR_GCLK1_DEFAULT;
    pll[SST_DACREG_ICS_PLLADDR_VCLK1][0] = SST_DACREG_ICS_PLLADDR_VCLK1_DEFAULT;
    pll[SST_DACREG_ICS_PLLADDR_VCLK7][0] = SST_DACREG_ICS_PLLADDR_VCLK7_DEFAULT;
    fake_bda[0x84] = 24; fake_bda[0x4A] = 80; fake_bda[0x49] = 3;
    atexit(report);
    signal(SIGALRM, on_alarm);
    alarm(t ? (unsigned)atoi(t) : 600);
}
