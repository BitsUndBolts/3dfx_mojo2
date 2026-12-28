/*
 * MOJO2 - hardware access helpers
 */
#include "mojo2.h"

FxU32 *sstbase = NULL;
volatile Sstregs *sst = NULL;
int pci_bus = -1, pci_dev = -1;
FxU32 g_tmuInit0 = SST_TREX0INIT0_DEFAULT, g_tmuInit1 = SST_TREX0INIT1_DEFAULT;
int g_inited = 0;
unsigned long g_timeouts = 0;
int g_timeout_reported = 0;
FxU32 g_last_status = 0;
int g_fifo_stuck = 0;
int g_grxclk = 16;
int g_video_on = 0;
FxU32 g_pre[6];
int g_lfb_rbuf = 0;
int g_s_off = 1L << (SST_ST_FRACBITS - 2);   /* 0.25 texel */
static FxU32 g_fbz_extra = 0;
FxU32 g_tex_fbz = 0;      /* extra fbzMode bits for textured rects (dither) */
static double g_tmo = 1.0;

/* ---- a card that hangs ----
   A good card is through all tests in 15 to 30 s, and no single wait takes
   more than 0.03 s. Up to 2.14 MOJO2 sat out every wait of every test on a
   chip that had stopped for good: minutes, and then a diagnosis made from
   what a dead chip returns.
   Rule: once a reset does not bring the chip back, NOTHING more is written
   to it by the test that is running. Drawing commands, texels or a new clock
   delay sent to a chip that does not take them freeze the whole PC (PCI bus
   hang, seen on a real card while this was written).
   - run_test() (mojo2.c) sets g_guard. Still busy after three resets, or
     more than HANG_LIMIT seconds lost in waits: hang_stop() leaves the test.
   - The delay and clock sweeps (g_scan > 0) try settings that cannot work.
     Each try sets g_step; a reset that fails ends that try only, and the
     sweep goes back to working delays before it looks again. */
#define HANG_LIMIT 15.0
int g_dead = 0;               /* 1 = the card stopped answering            */
int g_scan = 0;
double g_waited = 0;          /* seconds lost in waits that timed out      */
jmp_buf g_guard_jmp, g_step_jmp;
int g_guard = 0, g_step = 0;
int g_need_tmu = 0;           /* sections 6-10: a busy TMU counts too      */
static int g_tmu_stuck = 0;   /* the TMU never goes idle, the FBI does     */

static void hang_stop(int kind)
{
    if (!g_guard) return;
    g_guard = g_step = 0;
    g_dead = 1;
    longjmp(g_guard_jmp, kind);
}

/* reset, then: is the chip idle? */
int card_alive(void)
{
    FxU32 st = g_last_status;
    recover();
    if (idle_to(0.1)) { g_last_status = st; return 1; }
    if (!g_need_tmu && (g_last_status & (SST_FBI_BUSY | SST_TMU_BUSY)) == SST_TMU_BUSY) {
        g_tmu_stuck = 1;      /* sections 3-5 do not need the TMU          */
        return 1;
    }
    return 0;
}

/* only at delays and a clock that work */
void must_be_alive(void)
{
    if (!card_alive() && !card_alive() && !card_alive()) hang_stop(HANG_DEAD);
}

/* a wait has timed out: reset, and leave when that does not help */
static void after_timeout(void)
{
    if (g_step) {
        if (card_alive()) return;
        g_step = 0;
        longjmp(g_step_jmp, 1);
    }
    must_be_alive();
    if (!g_scan && g_waited > HANG_LIMIT) hang_stop(HANG_SLOW);
}

/* called by 3dfx's idle loops (sst1/util.c) after each one that gave up */
static void idle_hook(void)
{
    if (g_guard) after_timeout();
}

/* after a delay sweep, back at working delays: did the card survive it? */
void scan_end(void)
{
    if (--g_scan > 0) return;
    must_be_alive();
}

/* ---------------- PCI config mechanism #1 ---------------- */
FxU32 pci_rd(int bus, int dev, int fn, int reg)
{
    outpd(0xCF8, 0x80000000UL | ((FxU32)bus << 16) | ((FxU32)dev << 11) |
                 ((FxU32)fn << 8) | (reg & 0xFC));
    return inpd(0xCFC);
}

void pci_wr(int bus, int dev, int fn, int reg, FxU32 v)
{
    outpd(0xCF8, 0x80000000UL | ((FxU32)bus << 16) | ((FxU32)dev << 11) |
                 ((FxU32)fn << 8) | (reg & 0xFC));
    outpd(0xCFC, v);
}

static const char *dev3dfx(FxU32 id)
{
    switch (id >> 16) {
    case 1: return "Voodoo Graphics (SST-1)  <- supported";
    case 2: return "Voodoo2 (not supported)";
    case 3: case 4: return "Banshee (not supported)";
    case 5: case 0x57: return "Voodoo3 (not supported)";
    case 9: return "Voodoo4/5 (not supported)";
    }
    return "unknown 3dfx device";
}

/* Another 3dfx card, not a Voodoo1. Their IDs are 1-2 bits off the Voodoo1's
   121A:0001 as well (Voodoo2 0002, Banshee 0003, Voodoo3 0005, Voodoo4/5
   0009; the IDs are those of the pci.ids list), so up to 2.15 the owner of
   a healthy Voodoo2 or Voodoo3 was told that PCI AD lines of "the Voodoo"
   were broken, with fingers and FBI pins.
   - 121A:0002 is a Voodoo2: a Voodoo1 would need two AD lines broken in
     opposite directions to read like that.
   - The later cards are display devices (class 03). A Voodoo1 whose AD16-19
     line is broken still reads class 04, and stays a "near ID". */
static int other_3dfx(FxU32 id, FxU32 cls)
{
    if ((id & 0xFFFF) != 0x121A || (id >> 16) == 1) return 0;
    return (id >> 16) == 2 || (cls >> 24) == 0x03;
}

const char *pci_other_name(void)
{
    switch (R.pci_other_id >> 16) {
    case 2: return "Voodoo2";
    case 3: case 4: return "Voodoo Banshee";
    case 5: case 0x57: return "Voodoo3";
    case 9: return "Voodoo4 or Voodoo5";
    }
    return "newer 3dfx card";
}

static int popcount32(FxU32 v)
{
    int n = 0;
    for (; v; v &= v - 1) n++;
    return n;
}

static const char *pci_class(FxU32 cls)
{
    switch ((int)(cls >> 24)) {
    case 0x00: return "pre-2.0 device";
    case 0x01: return "storage";
    case 0x02: return "network";
    case 0x03: return "display";
    case 0x04: return "multimedia";
    case 0x05: return "memory";
    case 0x06: return "bridge";
    case 0x07: return "communication";
    case 0x08: return "system";
    case 0x0C: return "serial bus (USB...)";
    }
    return "other";
}

/* 2.9c: list every device on the bus, not only 3dfx ones. If nothing answers
   at all, MOJO2 cannot reach config space (EMM386, Windows DOS box) and that
   says nothing about the card. A device whose ID is 1-2 bits off the Voodoo's
   121A:0001 is most likely the Voodoo with a broken AD line. */
int pci_find_3dfx(void)
{
    int bus, dev, n = 0;
    pci_bus = pci_dev = -1;
    R.pci_ndev = 0;
    R.pci_near_bus = R.pci_near_dev = -1;
    R.pci_near_bits = 0; R.pci_near_id = 0;
    R.pci_other_id = 0; R.pci_other_bus = R.pci_other_dev = -1;
    out("  devices answering (bus:dev  vendor:device  class):\n");
    for (bus = 0; bus < 8; bus++)
        for (dev = 0; dev < 32; dev++) {
            FxU32 id = pci_rd(bus, dev, 0, 0), cls;
            int d;
            if (id == 0xFFFFFFFFUL) continue;
            R.pci_ndev++;
            cls = pci_rd(bus, dev, 0, 0x08);
            out("    %d:%02d  %04lx:%04lx  %06lx %s", bus, dev, (unsigned long)(id & 0xFFFF),
                (unsigned long)(id >> 16), (unsigned long)(cls >> 8), pci_class(cls));
            if ((id & 0xFFFF) == 0x121A) {
                out("  %s", dev3dfx(id));
                n++;
                if ((id >> 16) == 1 && pci_bus < 0) { pci_bus = bus; pci_dev = dev; }
            }
            out("\n");
            if (other_3dfx(id, cls)) {
                if (!R.pci_other_id) { R.pci_other_id = id; R.pci_other_bus = bus; R.pci_other_dev = dev; }
                continue;
            }
            d = popcount32(id ^ 0x0001121AUL);
            if (d >= 1 && d <= 2 && (!R.pci_near_bits || d < R.pci_near_bits)) {
                R.pci_near_bits = d; R.pci_near_id = id;
                R.pci_near_bus = bus; R.pci_near_dev = dev;
            }
        }
    if (!R.pci_ndev) out("    (none)\n");
    if (pci_bus >= 0) R.pci_near_bits = 0;      /* the real Voodoo is there */
    return n;
}

/* ---------------- status / idle ---------------- */
int g_simhang = 0;             /* /SIM:hang: run_test() has reached that section */

FxU32 rdstat(void)
{
    FxU32 s = sst1InitReturnStatus(sstbase);
    if (g_simhang) {
        if (g_simhang < 20) g_simhang++;             /* a while into the test */
        else s |= SST_BUSY | SST_FBI_BUSY;
    }
    return s;
}

void print_status(FxU32 s)
{
    out("status=%08lx [PCI FIFO free=%lu  FBI_BUSY=%d  TMU_BUSY=%d  SST_BUSY=%d]\n",
        (unsigned long)s, (unsigned long)(s & SST_FIFOLEVEL),
        (s & SST_FBI_BUSY) ? 1 : 0, (s & SST_TMU_BUSY) ? 1 : 0,
        (s & SST_BUSY) ? 1 : 0);
}

int idle_to(double seconds)
{
    clock_t t0 = clock();
    int cntr = 0;
    unsigned long loops = 0;
    FxU32 s = 0, busy = g_tmu_stuck && !g_need_tmu ? SST_FBI_BUSY : SST_BUSY;
    if (g_dead) return 0;
    ISET(sst->nopCMD, 0x0);
    for (;;) {
        s = rdstat();
        if (!(s & busy)) { if (++cntr >= 3) break; }
        else cntr = 0;
        if ((++loops & 0xFF) == 0 &&
            (double)(clock() - t0) / CLOCKS_PER_SEC > seconds) {
            g_last_status = s;
            if (!g_scan) g_waited += seconds;
            return 0;
        }
    }
    g_last_status = s;
    return 1;
}

/* waits get shorter with every timeout: 1 s, 0.25, 0.2, 0.15, then 0.1 s */
static void shorter_waits(void) { g_tmo = g_tmo > 0.9 ? 0.25 : g_tmo > 0.16 ? g_tmo - 0.05 : 0.1; }

int fifo_wait(int entries)
{
    clock_t t0 = clock();
    unsigned long loops = 0;
    double tmo = g_scan ? 0.1 : g_tmo;
    if (g_fifo_stuck || g_dead) return 0;
    for (;;) {
        FxU32 s = rdstat();
        if ((int)(s & SST_FIFOLEVEL) >= entries) return 1;
        if ((++loops & 0xFF) == 0 &&
            (double)(clock() - t0) / CLOCKS_PER_SEC > tmo) {
            g_last_status = s;
            if (!g_scan) { g_waited += tmo; shorter_waits(); }
            after_timeout();            /* empties the FIFO: the caller may not look */
            g_fifo_stuck = 1;           /* "texture writes stall" */
            return 0;
        }
    }
}

void init_enable(int fifo)
{
    pci_wr(pci_bus, pci_dev, 0, 0x40,
           SST_INITWR_EN | (fifo ? SST_PCI_FIFOWR_EN : 0));
}

static void stall(int n) { while (n-- > 0) rdstat(); }

/* Reset FBI graphics + PCI FIFO and the TMU, the same way sst1InitRegisters()
   does it (init writes bypass the PCI FIFO while the reset is applied). */
void recover(void)
{
    init_enable(0);
    stall(8);
    ISET(sst->fbiInit0, IGET(sst->fbiInit0) | (SST_GRX_RESET | SST_PCI_FIFO_RESET));
    stall(16);
    ISET(sst->fbiInit0, IGET(sst->fbiInit0) & ~SST_PCI_FIFO_RESET);
    stall(16);
    ISET(sst->fbiInit0, IGET(sst->fbiInit0) & ~SST_GRX_RESET);
    stall(16);
    init_enable(1);
    stall(8);
    ISET(SST_TREX(sst, 0)->trexInit1, g_tmuInit1 | SST_TEX_RESET_FIFO | SST_TEX_RESET_GRX);
    stall(16);
    ISET(SST_TREX(sst, 0)->trexInit1, g_tmuInit1);
    stall(16);
    g_fifo_stuck = 0;
    if (sst1HangRun > 2) sst1HangRun = 2;     /* waits of a useful length again */
}

int wait_render(const char *what)
{
    if (g_dead) return 0;
    if (idle_to(g_scan ? 0.1 : g_tmo)) return 1;
    g_timeouts++;
    if (!g_scan) shorter_waits();
    if (!g_timeout_reported) {
        warnl("%s: pipeline did not go idle\n         ", what);
        print_status(g_last_status);
        if (g_last_status & SST_TMU_BUSY)
            out("         TMU_BUSY stays set -> FBI is waiting for the TMU\n");
        out("         (further timeouts are only counted; pipeline is reset after each)\n");
        g_timeout_reported = 1;
    }
    after_timeout();
    return 0;
}

/* ---------------- open / init ---------------- */
/* SST_BOARDS replaces 3dfx's own count of the cards on the bus. With 0 a
   good card failed with "could not map the board"; a negative number, or
   one above 16, sent 3dfx's search through its board table out of bounds
   and MOJO2 hung at start. MOJO2 tests what is on the bus: the variable is
   taken out of MOJO2's own environment (DOS keeps it). */
static void drop_sst_boards(void)
{
    if (!getenv("SST_BOARDS")) return;
    warnl("SST_BOARDS is set (it replaces 3dfx's own count of the cards):\n"
          "         MOJO2 ignores it.\n");
#ifdef __WATCOMC__
    putenv("SST_BOARDS=");          /* Watcom: an empty value removes it */
#else
    unsetenv("SST_BOARDS");
#endif
}

int hw_open(void)
{
    FxU32 n;
    int ok;
    drop_sst_boards();
    putenv("SST_NODEVICEINFO=1");
    /* Where MOJO2.LOG could not be created, M2INIT.LOG cannot either, and
       3dfx's code would write its complaint about that across the screen. */
    if (log_ok()) {
        putenv("SST_INITDEBUG=1");
        putenv("SST_INITDEBUG_FILE=M2INIT.LOG");
    }
    n = sst1InitNumBoardsInSystem();
    out("  boards found by 3dfx init: %lu\n", (unsigned long)n);
    if (!n) return 0;
    sstbase = sst1InitMapBoard(0);
    if (!sstbase) { out("  sst1InitMapBoard failed\n"); return 0; }
    sst = (volatile Sstregs *)sstbase;
    out("  mapped at %p\n", (void *)sstbase);
    /* what the previous program (or power-on) left in the FBI */
    g_pre[0] = IGET(sst->fbiInit0); g_pre[1] = IGET(sst->fbiInit1);
    g_pre[2] = IGET(sst->fbiInit2); g_pre[3] = IGET(sst->fbiInit3);
    g_pre[4] = IGET(sst->fbiInit4); g_pre[5] = IGET(sst->status);
    sst1HangCount = 0;
    sst1HangHook = idle_hook;
    ok = sst1InitRegisters(sstbase);
    if (sst1CurrentBoard) {
        if (sst1CurrentBoard->tmuInit0[0] != 0xdead) g_tmuInit0 = sst1CurrentBoard->tmuInit0[0];
        if (sst1CurrentBoard->tmuInit1[0] != 0xdead) g_tmuInit1 = sst1CurrentBoard->tmuInit1[0];
    }
    g_grxclk = 16;
    g_inited = ok;
    g_video_on = 0;
    return ok;
}

int hw_reinit(void)
{
    int ok;
    if (!sstbase) return 0;
    g_tmu_stuck = 0;
    if (g_video_on) {
        sst1InitVgaPassCtrl(sstbase, 1);
        g_video_on = 0;
    }
    ok = sst1InitRegisters(sstbase);
    if (sst1CurrentBoard) {
        if (sst1CurrentBoard->tmuInit0[0] != 0xdead) g_tmuInit0 = sst1CurrentBoard->tmuInit0[0];
        if (sst1CurrentBoard->tmuInit1[0] != 0xdead) g_tmuInit1 = sst1CurrentBoard->tmuInit1[0];
    }
    g_grxclk = 16;
    g_tmo = 1.0;
    g_fifo_stuck = 0;
    /* 2.9b: sst1InitRegisters() leaves a 640x480 layout WITHOUT DRAM banking.
       On a 4 MB frame buffer every test that reads back through the frame
       buffer (5, 6, 7, 8, sweeps) then got garbage when run on its own from
       the menu - only "Run all" was fine, because section 4 set the banked
       layout first. */
    if (ok && g_fb_banked) layout_640();
    return ok;
}

void hw_close(void)
{
    if (sstbase) sst1InitShutdown(sstbase);
}

int default_delay_for(int mhz)
{
    /* What 3dfx sst1InitVideo() would use on THIS card. Only FBI rev 2 +
       TMU rev 1 get frequency-dependent delays; other revisions keep fixed
       values at every clock. Below 20 MHz: the bring-up values of
       sst1InitRegisters() (FT 8 / TF F). */
    int fbi = R.fbi_rev, tmu = R.tmucfg.pass ? (int)(R.cfg_val & 7) : 1;
    if (mhz <= 20) return 0x8F;
    if (fbi == 2 && tmu == 1) {
        if (mhz >= 55) return 0x44;
        if (mhz >= 50) return 0x55;
        if (mhz >= 48) return 0x66;
        if (mhz >= 45) return 0x77;
        if (mhz >= 43) return 0x88;
        return 0x99;
    }
    {
        int ft = fbi == 2 ? SST_FT_CLK_DEL_ADJ_DEFAULT_R20 : SST_FT_CLK_DEL_ADJ_DEFAULT_R10;
        int tf = tmu == 1 ? (fbi == 2 ? SST_TEX_TF_CLK_DEL_ADJ_DEFAULT_R21 : SST_TEX_TF_CLK_DEL_ADJ_DEFAULT_R11)
                          : (fbi == 2 ? SST_TEX_TF_CLK_DEL_ADJ_DEFAULT_R20 : SST_TEX_TF_CLK_DEL_ADJ_DEFAULT_R10);
        if (fbi != 2 && tmu == 1) ft = SST_FT_CLK_DEL_ADJ_DEFAULT_R11;
        return (ft << 4) | tf;
    }
}

void set_delays(int ftdel, int tfdel)
{
    ISET(sst->fbiInit3, (IGET(sst->fbiInit3) & ~SST_FT_CLK_DEL_ADJ) |
         ((FxU32)ftdel << SST_FT_CLK_DEL_ADJ_SHIFT));
    stall(100);
    g_tmuInit1 = (g_tmuInit1 & ~SST_TEX_TF_CLK_DEL_ADJ) |
                 ((FxU32)tfdel << SST_TEX_TF_CLK_DEL_ADJ_SHIFT);
    sst1CurrentBoard->tmuInit1[0] = g_tmuInit1;
    ISET(SST_TREX(sst, 0)->trexInit1, g_tmuInit1);
    stall(100);
}

int set_grxclk(int mhz, int ftdel, int tfdel)
{
    sst1ClkTimingStruct clk;
    if (!sst1InitComputeClkParams((float)mhz, &clk)) return 0;
    if (!sst1InitSetGrxClk(sstbase, &clk)) return 0;
    set_delays(ftdel, tfdel);
    sst1CurrentBoard->grxClkFreq = mhz;
    g_grxclk = mhz;
    recover();
    return 1;
}

/* 2.7: a 4 MB frame buffer is two DRAM banks. 3dfx's video init
   (sst1InitVideo) turns DRAM banking on for it; up to 2.6 MOJO2 tested such
   boards with banking off, a mode no game uses. g_fb_banked is set after
   the 3dfx sizing (4 MB and no /NOBANK). sst1InitSetResolution(.., 0) does
   not clear the banking bits, so they are cleared here explicitly. */
int g_fb_banked = 0;

/* 2.17: which of the four frame buffer DRAMs holds a pixel. The memory is
   made of tiles of 64 x 16 pixels (2 KB). A tile lives in TWO chips: even
   pixels in one, odd pixels in the other. The next tile lives in the other
   two chips. The Z/aux buffer has the two pairs swapped, so that the FBI can
   work on the colour and the depth of the same pixel at the same time.
     chip n carries FB_DATA 16n .. 16n+15
   Up to 2.16 MOJO2 took x mod 4 for the chip: wrong, x and x+2 are always in
   the SAME chip. Measured with a multimeter (scope menu S -> C), and for the
   Z buffer by reading its memory back as colour. Not measured with the DRAM
   banking of a 4 MB board. */
static int g_tiles_x = 10;                      /* tiles per row: 10 at 640, 13 at 800 */

int px_chip(int buf, int x, int y)
{
    int tile = (y >> 4) * g_tiles_x + (x >> 6) + (buf == 2);
    return (x & 1) + 2 * (tile & 1);
}

/* tell px_chip the layout, for code that calls sst1InitSetResolution itself */
void px_layout(sst1VideoTimingStruct *rez) { g_tiles_x = (int)rez->tilesInX_Over2; }

static void set_layout(sst1VideoTimingStruct *rez)
{
    px_layout(rez);
    sst1InitSetResolution(sstbase, rez, g_fb_banked ? 1 : 0);
    if (!g_fb_banked)
        ISET(sst->fbiInit2, IGET(sst->fbiInit2) & ~(SST_DRAM_BANKING_CONFIG | SST_EN_DRAM_BANKED));
    sst1InitIdleFBINoNOP(sstbase);
}

void layout_640(void) { set_layout(&SST_VREZ_640X480_60); }

/* 2.8 (B6): 800x600 tiling (832 pixels = 13 tiles of 64 x 16 per tile row,
   two tiles = one 4 KB page) with the buffer offset chosen by the caller, so front, back
   and Z/aux buffer together span the whole frame buffer */
void layout_full(int pages)
{
    sst1VideoTimingStruct t = SST_VREZ_800X600_60;
    t.memOffset = (FxU32)pages;
    set_layout(&t);
}
void layout_800(void) { set_layout(&SST_VREZ_800X600_60); }

/* ---------------- rendering ---------------- */
void r_reset_state(void)
{
    ISET(sst->fbzColorPath, 0);
    ISET(sst->fogMode, 0);
    ISET(sst->alphaMode, 0);
    ISET(sst->fbzMode, SST_DRAWBUFFER_FRONT | SST_RGBWRMASK);
    ISET(sst->lfbMode, 0);
    ISET(sst->textureMode, 0);
    ISET(sst->tLOD, 0);
    ISET(sst->texBaseAddr, 0);
    ISET(sst->c0, 0);
    ISET(sst->c1, 0);
    ISET(sst->zaColor, 0);
    g_fbz_extra = 0;
    wait_render("state reset");
}

void r_clip(int x0, int y0, int x1, int y1)
{
    ISET(sst->clipLeftRight, ((FxU32)x0 << 16) | (FxU32)x1);
    ISET(sst->clipBottomTop, ((FxU32)y0 << 16) | (FxU32)y1);
    g_fbz_extra = SST_ENRECTCLIP;
}

void r_noclip(void)
{
    g_fbz_extra = 0;
}

FxU16 rgb565(FxU32 rgb)
{
    return (FxU16)((((rgb >> 16) & 0xFF) >> 3) << 11 |
                   (((rgb >> 8) & 0xFF) >> 2) << 5 |
                   ((rgb & 0xFF) >> 3));
}

FxU32 rgb888(FxU16 p)
{
    FxU32 r = (p >> 11) & 0x1F, g = (p >> 5) & 0x3F, b = p & 0x1F;
    r = (r << 3) | (r >> 2); g = (g << 2) | (g >> 4); b = (b << 3) | (b >> 2);
    return (r << 16) | (g << 8) | b;
}

void r_fill(int x, int y, int w, int h, FxU32 rgb, int dither)
{
    fifo_wait(8);
    ISET(sst->clipLeftRight, ((FxU32)x << 16) | (FxU32)(x + w));
    ISET(sst->clipBottomTop, ((FxU32)y << 16) | (FxU32)(y + h));
    ISET(sst->c1, rgb);
    ISET(sst->fbzMode, SST_DRAWBUFFER_FRONT | SST_RGBWRMASK | (dither ? SST_ENDITHER : 0));
    ISET(sst->fastfillCMD, 0);
    wait_render("fast fill");
    g_fbz_extra = 0;
}

/* 2.18: the FBI fills one block with one 565 value, n times without a pause:
   only the FBI drives the frame buffer data lines (the DRAMs are not read) */
void r_fill_loop(int x, int y, int w, int h, FxU16 c, int n)
{
    fifo_wait(8);
    ISET(sst->clipLeftRight, ((FxU32)x << 16) | (FxU32)(x + w));
    ISET(sst->clipBottomTop, ((FxU32)y << 16) | (FxU32)(y + h));
    ISET(sst->c1, rgb888(c));
    ISET(sst->fbzMode, SST_DRAWBUFFER_FRONT | SST_RGBWRMASK);
    while (n-- > 0) { fifo_wait(1); ISET(sst->fastfillCMD, 0); }
    wait_render("fill loop");
}

static void tri_regs(int x, int y, int size, int s0, int t0)
{
    fifo_wait(20);
    ISET(sst->vA.x, x * XY_ONE);
    ISET(sst->vA.y, y * XY_ONE);
    ISET(sst->vB.x, (x + size) * XY_ONE);
    ISET(sst->vB.y, y * XY_ONE);
    ISET(sst->vC.x, x * XY_ONE);
    ISET(sst->vC.y, (y + size) * XY_ONE);
    ISET(sst->s, (long)s0 * ST_ONE + g_s_off);
    ISET(sst->t, (long)t0 * ST_ONE + g_s_off);
    ISET(sst->w, 0);
    ISET(sst->dsdx, ST_ONE);
    ISET(sst->dtdx, 0);
    ISET(sst->dwdx, 0);
    ISET(sst->dsdy, 0);
    ISET(sst->dtdy, ST_ONE);
    ISET(sst->dwdy, 0);
    ISET(sst->triangleCMD, 0);
}

void r_tri_flat(int x, int y, int size, FxU32 rgb, int dither)
{
    fifo_wait(8);
    ISET(sst->fbzColorPath, SST_RGBSEL_C1 | SST_CC_PASS);
    ISET(sst->fbzMode, SST_DRAWBUFFER_FRONT | SST_RGBWRMASK | g_fbz_extra |
         (dither ? SST_ENDITHER : 0));
    ISET(sst->c1, rgb);
    tri_regs(x, y, size, 0, 0);
    wait_render("FBI triangle");
}

/* 2.17: the FBI reads one block and writes it back unchanged (blending with
   source x 0 + destination x 1), n times without a pause: the frame buffer
   data lines carry the block's own pixels nearly all the time. */
void r_rewrite_block(int buf, int x, int y, int w, int h, int n)
{
    fifo_wait(8);
    ISET(sst->clipLeftRight, ((FxU32)x << 16) | (FxU32)(x + w));
    ISET(sst->clipBottomTop, ((FxU32)y << 16) | (FxU32)(y + h));
    ISET(sst->fbzColorPath, SST_RGBSEL_C1 | SST_CC_PASS);
    ISET(sst->alphaMode, SST_ENALPHABLEND | (SST_A_ZERO << SST_RGBSRCFACT_SHIFT) |
         (SST_A_ONE << SST_RGBDSTFACT_SHIFT));
    ISET(sst->fbzMode, (buf ? SST_DRAWBUFFER_BACK : SST_DRAWBUFFER_FRONT) | SST_RGBWRMASK | SST_ENRECTCLIP);
    tri_regs(x, y, w + h + 2, 0, 0);
    while (--n > 0) { fifo_wait(1); ISET(sst->triangleCMD, 0); }
    wait_render("block rewrite");
    ISET(sst->alphaMode, 0);
}

void r_tri_tex(int x, int y, int size)
{
    tri_regs(x, y, size, 0, 0);
}

void r_tex_rect(int x, int y, int w, int h, int s0, int t0)
{
    r_clip(x, y, x + w + 1, y + h + 1);   /* emulated + real clip edge differ: draw 1 extra */
    fifo_wait(4);
    ISET(sst->fbzMode, SST_DRAWBUFFER_FRONT | SST_RGBWRMASK | SST_ENRECTCLIP | g_tex_fbz);
    tri_regs(x, y, w + h + 2, s0, t0);
    g_fbz_extra = 0;
}

/* ---------------- LFB ---------------- */
#define LFBP(x, y) ((volatile FxU32 *)((char *)sstbase + SST_LFB_ADDR + (y) * 2048 + (x) * 2))

FxU32 lfb_rd32_raw(int x, int y) { return *LFBP(x & ~1, y); }
/* 2.18: the loops of menus V and S write to the card without a pause. Sent to
   a chip that takes nothing in, such writes freeze the whole PC. So they look
   every 32 accesses: is there room, and before reads: is the chip idle? The
   tests do not need it, they wait between their writes and reads. */
int g_menuloop = 0;
static int g_accesses = 0;
static void loop_room(void)
{
    if (++g_accesses & 31) return;
    g_fifo_stuck = 0;                       /* look again, do not believe the last time */
    fifo_wait(40);
}

FxU32 lfb_rd32(int x, int y)
{
    if (g_menuloop && !(++g_accesses & 63)) wait_render("read loop");
    return sim_rd(sim_dram(g_lfb_rbuf, x & ~1, y, *LFBP(x & ~1, y)));
}

FxU16 lfb_pix(int x, int y)
{
    FxU32 d = lfb_rd32(x, y);
    return (FxU16)((x & 1) ? (d >> 16) : (d & 0xFFFF));
}

void lfb_wr32(int x, int y, FxU32 v)
{
    if (g_menuloop) loop_room();
    *LFBP(x & ~1, y) = v;
}

void lfb_mode_rw(int wbuf, int rbuf)
{
    g_lfb_rbuf = rbuf;
    ISET(sst->lfbMode, SST_LFB_565 | ((FxU32)wbuf << SST_LFB_WRITEBUFSELECT_SHIFT) |
         ((FxU32)rbuf << SST_LFB_READBUFSELECT_SHIFT));
    wait_render("lfbMode");
}

void lfb_read_front(void)
{
    g_lfb_rbuf = 0;
    ISET(sst->lfbMode, SST_LFB_RGBALANES_ARGB | SST_LFB_READFRONTBUFFER);
}

void read_block(int x, int y, int w, int h, FxU16 *dst)
{
    int i, j;
    lfb_read_front();
    wait_render("lfb read");
    for (j = 0; j < h; j++) {
        volatile FxU32 *p = LFBP(x & ~1, y + j);
        int xx = x & ~1, k = 0;
        for (i = 0; i < w + (x & 1); i += 2) {
            FxU32 d = sim_rd(sim_dram(0, xx + i, y + j, p[i >> 1]));
            if (xx + i >= x) dst[j * w + k++] = (FxU16)(d & 0xFFFF);
            if (xx + i + 1 >= x && k < w) dst[j * w + k++] = (FxU16)(d >> 16);
        }
    }
    if (opt.sim == SIM_TMUDEAD || opt.sim == SIM_TFBIT || opt.sim == SIM_CFGNOISE) {
        /* nothing here; TMU sims are applied where TMU output is read */
    }
}

/* ---------------- texture ---------------- */
void tex_cfg_mem(int mb)
{
    g_tmuInit0 = (g_tmuInit0 & ~0x7000UL) | (mb >= 4 ? 0x5000UL : 0x2000UL);
    sst1InitIdle(sstbase);
    ISET(SST_TREX(sst, 0)->trexInit0, g_tmuInit0);
    sst1InitIdle(sstbase);
}

void tex_mode(FxU32 m)
{
    fifo_wait(4);
    ISET(sst->textureMode, m);
    ISET(sst->tLOD, 0);
}

FxU32 sim_tex_addr(FxU32 base)
{
    if (opt.sim == SIM_TEXADDR) base &= ~(1UL << opt.simA);
    return base;
}

/* 2.10: the TMU reads the four texels of a bilinear 2x2 footprint in one
   cycle, so texture memory is 4-way interleaved by texel PARITY: texels with
   s even / t even are in one DRAM chip, s odd / t even in the next ... It is
   NOT s mod 4 (what MOJO2 up to 2.9c called a "lane"). Learned on a card
   whose texels (s even, t even) had I/O12 and I/O13 shorted: every one of
   them failed, no other texel did. */
int tex_bank(int s, int t) { return (s & 1) | ((t & 1) << 1); }

/* every texture block MOJO2 writes is 256 texels wide: address bit 1 = s & 1,
   bit 9 = t & 1 */
static int addr_bank(FxU32 addr) { return (int)(((addr >> 1) & 1) | (((addr >> 9) & 1) << 1)); }

FxU16 sim_tex_texel(FxU32 addr, int s, FxU16 v)
{
    if (opt.sim == SIM_TEXLANE && addr_bank(addr) == opt.simA) v |= (FxU16)(1u << opt.simB);
    if (opt.sim == SIM_TEXWEAK && addr_bank(addr) == opt.simA &&
        (opt.simC ? g_grxclk > 36 : g_grxclk > 16 || addr < 0x10000UL))
        v |= (FxU16)(1u << opt.simB);
    if (opt.sim == SIM_TEXCAS && (addr_bank(addr) >> 1) == (opt.simA >> 1) && g_grxclk > 25)
        v = (FxU16)((opt.simA & 1) ? (v & 0x00FF) | ((sim_rand() & 0xFF) << 8) : (v & 0xFF00) | (sim_rand() & 0xFF));
    if (opt.sim == SIM_TEXSHORT && addr_bank(addr) == opt.simA) {
        FxU16 a = (FxU16)(1u << (opt.simB & 15)), b = (FxU16)(1u << (opt.simC & 15));
        if (v & (a | b)) v |= (FxU16)(a | b);
    }
    if (opt.sim == SIM_FTBIT) {
        int b = opt.simA;
        if (b < 16 && !(s & 1)) v &= (FxU16)~(1u << b);
        if (b >= 16 && (s & 1)) v &= (FxU16)~(1u << (b - 16));
    }
    (void)addr;
    return v;
}

/* random numbers for the fault simulation. Not the C library rand(): its
   low bits repeat (and invert) with a short period, which made two passes
   of 32768 coin flips exact opposites of each other. */
int sim_rand(void)
{
    static FxU32 s = 0x2545F491UL;
    s ^= s << 13; s ^= s >> 17; s ^= s << 5;
    return (int)((s >> 9) & 0x7FFF);
}

int g_wrws = 0;   /* 1 while MOJO2 runs writes with a PCI write wait state */

FxU32 sim_bus_w(FxU32 v)
{
    if (opt.sim == SIM_PCIWR && !g_wrws && (v >> opt.simA) & 1 && (sim_rand() % 100) < 45)
        v &= ~(1UL << opt.simA);   /* AD line too slow to rise at 0 wait states */
    if (opt.sim == SIM_BRIDGE) {
        FxU32 a = 1UL << opt.simA, b = 1UL << opt.simB;
        if (((v & a) != 0) != ((v & b) != 0) && (sim_rand() & 1))
            v = (v & ~a) | ((v & b) ? a : 0);
    }
    return v;
}

/* Every CPU write goes through here with the path it takes. PCI-level
   faults (sim_bus_w) hit every path; SIM_FBIWR models a fault INSIDE the
   FBI, behind the PCI pins, so the init-register path (section 3b) stays
   clean while pixel/texel data (and with simC = 2 also FIFO'd registers)
   is corrupted. */
FxU32 sim_wr(FxU32 v, int path)
{
    v = sim_bus_w(v);
    if (opt.sim == SIM_FBIWR && path != WP_INIT) {
        int on;
        if (opt.simC == 0) on = path == WP_LFB16 || path == WP_LFB32 || path == WP_TEX;
        else if (opt.simC == 1) on = path == WP_LFB16 || path == WP_TEX;
        else on = 1;
        if (on) {
            FxU32 a = 1UL << (opt.simA & 31), b = 1UL << (opt.simB & 31);
            if (((v & a) != 0) != ((v & b) != 0) && (sim_rand() & 1))
                v = (v & ~a) | ((v & b) ? a : 0);
        }
    }
    return v;
}

/* one pixel as it comes out of DRAM chip c (faults of a single chip) */
static FxU16 sim_chip(int buf, int c, FxU16 v)
{
    if (opt.sim == SIM_FBCHIP && c == opt.simA) v &= (FxU16)~(1u << opt.simB);
    if (opt.sim == SIM_FBSTUCK && buf == 0 && c == 1) v |= (FxU16)(1u << opt.simA);
    if (opt.sim == SIM_DQLEAK && ((opt.simA >> c) & 1)) {
        FxU16 a = (FxU16)(1u << (opt.simB & 15)), b = (FxU16)(1u << (opt.simC & 15));
        if (((v & a) != 0) != ((v & b) != 0) && (sim_rand() & 1))
            v = (FxU16)((v & ~a) | ((v & b) ? a : 0));
    }
    if (opt.sim == SIM_DQDET && ((opt.simA >> c) & 1)) {
        FxU16 a = (FxU16)(1u << (opt.simB & 15)), b = (FxU16)(1u << (opt.simC & 15)), o = (FxU16)(v & ~a & ~b);
        int ones = 0;
        while (o) { ones += o & 1; o >>= 1; }
        if (((v & a) != 0) != ((v & b) != 0) && ones >= 7)
            v = (FxU16)((v & ~a) | ((v & b) ? a : 0));
    }
    return v;
}

/* DRAM-side faults, applied to the pixels x (even) and x+1 of buffer buf as
   they are read: these two are one 32-bit word in two chips. */
FxU32 sim_dram(int buf, int x, int y, FxU32 d)
{
    int c;
    FxU16 p0, p1;
    if (opt.sim != SIM_FBCHIP && opt.sim != SIM_FBSTUCK && opt.sim != SIM_DQLEAK &&
        opt.sim != SIM_DQDET && opt.sim != SIM_CHIPBRIDGE && opt.sim != SIM_FBOPEN && opt.sim != SIM_FBSEL) return d;
    c = px_chip(buf, x, y);
    p0 = sim_chip(buf, c, (FxU16)d);
    p1 = sim_chip(buf, c + 1, (FxU16)(d >> 16));
    if (opt.sim == SIM_FBSEL && opt.simB < 3) {       /* nobody drives the lines: FF */
        FxU16 m = opt.simB == 0 ? 0xFFFF : opt.simB == 1 ? 0x00FF : 0xFF00;
        if ((opt.simA >> c) & 1) p0 |= m;
        if ((opt.simA >> (c + 1)) & 1) p1 |= m;
    }
    if (opt.sim == SIM_FBOPEN && (c >> 1) == (opt.simA >> 1)) {
        int b = opt.simB & 15;
        FxU16 near3 = (FxU16)((1u << ((b + 15) & 15)) | (1u << b) | (1u << ((b + 1) & 15)));
        FxU16 *own = (opt.simA & 1) ? &p1 : &p0, oth = (opt.simA & 1) ? p0 : p1;
        *own = (FxU16)((*own & ~(1u << b)) | ((oth & near3) == near3 ? 1u << b : 0));
    }
    if (opt.sim == SIM_CHIPBRIDGE && (c >> 1) == opt.simA) {
        FxU16 m = (FxU16)(1u << opt.simC), o0 = p0, o1 = p1;
        if ((p0 ^ p1) & m) {
            if (opt.simB) {                         /* wired AND: a short, 0 wins */
                if ((sim_rand() % 100) < 85) { p0 &= (FxU16)~m; p1 &= (FxU16)~m; }
            } else {
                if (sim_rand() & 1) p0 = (FxU16)((p0 & ~m) | (o1 & m));
                if (sim_rand() & 1) p1 = (FxU16)((p1 & ~m) | (o0 & m));
            }
        } else if ((sim_rand() % 100) < 4) p1 &= (FxU16)~m;
    }
    return (FxU32)p0 | ((FxU32)p1 << 16);
}

/* inside the FBI, on the way OUT: every LFB read (after the FBI's own
   word swap / byte swizzle), never register reads */
FxU32 sim_rd(FxU32 v)
{
    if (opt.sim == SIM_RDPATH) {
        FxU32 a = 1UL << (opt.simA & 31), b = 1UL << (opt.simB & 31);
        if (((v & a) != 0) != ((v & b) != 0) && (sim_rand() & 1))
            v = (v & ~a) | ((v & b) ? a : 0);
    }
    return v;
}

FxU16 sim_tmu_pixel(FxU16 v)
{
    if (opt.sim == SIM_TFBIT) v &= (FxU16)~(1u << opt.simA);
    if (opt.sim == SIM_CFGNOISE) v ^= (FxU16)(sim_rand() & 0x0821);
    return v;
}

int tex_write_block(FxU32 base, int s0, int t0, int w, int h,
                    FxU16 (*gen)(FxU32 addr, int s, int t, void *ctx), void *ctx)
{
    volatile FxU32 *tex = (volatile FxU32 *)SST_TEX_ADDRESS(sst);
    int s, t, n = 0;
    FxU32 wbase = sim_tex_addr(base);
    if (!fifo_wait(8)) return 0;
    ISET(sst->textureMode, SST_RGB565 | SST_TC_REPLACE | SST_TCA_REPLACE);
    ISET(sst->tLOD, 0);
    ISET(sst->texBaseAddr, wbase >> 3);
    for (t = t0; t < t0 + h; t++) {
        for (s = s0 & ~1; s < s0 + w; s += 2) {
            FxU32 a = base + ((FxU32)t << 9) + ((FxU32)s << 1);
            FxU16 v0 = sim_tex_texel(a, s, gen(a, s, t, ctx));
            FxU16 v1 = sim_tex_texel(a + 2, s + 1, gen(a + 2, s + 1, t, ctx));
            if ((n++ & 31) == 0 && !fifo_wait(34)) return 0;
            tex[((FxU32)t << 7) + (s >> 1)] = sim_wr((FxU32)v0 | ((FxU32)v1 << 16), WP_TEX);
        }
    }
    return wait_render("texture write");
}

void tex_render_block(FxU32 base, FxU32 texmode, int x, int y, int w, int h)
{
    fifo_wait(10);
    ISET(sst->fbzColorPath, SST_RGBSEL_TREXOUT | SST_CC_PASS | SST_ENTEXTUREMAP);
    ISET(sst->textureMode, texmode);
    ISET(sst->tLOD, 0);
    ISET(sst->texBaseAddr, sim_tex_addr(base) >> 3);
    if (opt.sim == SIM_TMUDEAD) { r_clip(x, y, x + w, y + h); return; }
    r_tex_rect(x, y, w, h, 0, 0);
    wait_render("texture render");
}

/* ---------------- dither-sum colour recovery (3dfx info.c method) ------- */
static FxI32 rb_tbl[0x1000], g_tbl[0x1000];
static int sum_ok = 0;
int sum_built = 0;
static int sum_dup = 0;
int g_dup_rb = 0, g_dup_g = 0;   /* duplicates: red != blue sum / green collision */

static void sum4x4(FxU16 *px, FxU32 *r, FxU32 *g, FxU32 *b)
{
    int i;
    *r = *g = *b = 0;
    for (i = 0; i < 16; i++) {
        *r += ((px[i] >> 11) & 0x1F) << 3;
        *g += ((px[i] >> 5) & 0x3F) << 2;
        *b += ((px[i] >> 0) & 0x1F) << 3;
    }
}

int build_sum_tables(void)
{
    FxU32 c, r, g, b;
    FxU16 px[16];
    int i, dup = 0;
    for (i = 0; i < 0x1000; i++) rb_tbl[i] = g_tbl[i] = -1;
    g_dup_rb = g_dup_g = 0;
    r_noclip();
    for (c = 0; c <= 255; c++) {
        r_tri_flat(0, 0, 36, (c << 16) | (c << 8) | c, 1);
        read_block(0, 0, 4, 4, px);
        sum4x4(px, &r, &g, &b);
        if (r != b) { dup++; g_dup_rb++; }
        else if (rb_tbl[r] != -1 || g_tbl[g] != -1) { dup++; if (g_tbl[g] != -1) g_dup_g++; }
        else { rb_tbl[r] = (FxI32)c; g_tbl[g] = (FxI32)c; }
    }
    sum_ok = (dup == 0);
    sum_built = 1;
    sum_dup = dup;
    return dup;
}

int ensure_sums(void)
{
    if (!sum_built) return build_sum_tables();
    return sum_dup;
}

/* decode a dithered 4x4 block at x,y (already rendered) to 8:8:8 */
int read_color8(int x, int y, FxU32 *rgb, FxU16 px[16])
{
    FxU32 r, g, b;
    FxU16 tmp[16];
    int i;
    if (!px) px = tmp;
    read_block(x, y, 4, 4, px);
    for (i = 0; i < 16; i++) px[i] = sim_tmu_pixel(px[i]);
    sum4x4(px, &r, &g, &b);
    if (r > 0xFFF || g > 0xFFF || b > 0xFFF) return 0;
    if (rb_tbl[r] < 0 || g_tbl[g] < 0 || rb_tbl[b] < 0) return 0;
    *rgb = ((FxU32)rb_tbl[r] << 16) | ((FxU32)g_tbl[g] << 8) | (FxU32)rb_tbl[b];
    return 1;
}
