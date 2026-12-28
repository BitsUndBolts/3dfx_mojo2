/*
 * MOJO2 - Voodoo Graphics (SST-1) diagnostics
 * Shared declarations.
 *
 * Copyright (c) 2026 BitsUndBolts, MIT License (see LICENSE).
 *
 * Built on 3dfx's open-source SST-1 init code in sst1/ and inc/, which is under
 * the 3DFX GLIDE Source Code General Public License (licenses/3DFX-GLIDE.txt).
 */
#ifndef MOJO2_H
#define MOJO2_H

#undef FX_DLL_ENABLE
#include <stdio.h>
#include <setjmp.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <time.h>
#include <conio.h>
#include <sst.h>
#define FX_DLL_DEFINITION
#include <fxdll.h>
#include <sst1vid.h>
#include <sst1init.h>

#define MOJO2_VERSION "2.18"
#define XY_ONE (1 << SST_XY_FRACBITS)
#define ST_ONE (1L << SST_ST_FRACBITS)

/* ---------------- console / log (con.c) ---------------- */
#define A_NORM   0x07
#define A_DIM    0x08
#define A_HEAD   0x1F
#define A_TITLE  0x0F
#define A_PASS   0x0A
#define A_FAIL   0x0C
#define A_WARN   0x0E
#define A_INFO   0x0B
#define A_KEY    0x0E
#define A_MENU   0x07
#define A_BAR    0x70

void con_init(void);
void con_cls(unsigned char attr);
void con_goto(int x, int y);
void con_attr(unsigned char a);
void con_putc(int c);
void con_puts(const char *s);
void con_text(int x, int y, unsigned char attr, const char *s);
void con_fill(int x, int y, int w, unsigned char attr, int ch);
int  con_rows(void);
void con_showcursor(int on);

extern FILE *logf;
extern int quiet_console;
void log_open(const char *name);
int  log_ok(void);                             /* 0: MOJO2.LOG could not be created */
void log_close(void);
void log_sync(int on);                          /* commit log to disk     */
void mojo_trace(int code, const char *fmt, ...); /* port 80h + log step    */
extern int g_logsync;
void out(const char *fmt, ...);                 /* normal text            */
void outa(unsigned char a, const char *fmt, ...);/* coloured text          */
void hr(const char *title);                     /* section header         */
void sub(const char *title);                    /* sub header             */
void res(int ok, const char *fmt, ...);         /* [PASS]/[FAIL] line     */
void warnl(const char *fmt, ...);               /* [WARN] line            */
void infol(const char *fmt, ...);               /* [INFO] line            */
void bits16(char *buf, FxU16 v);
void bits8(char *buf, FxU8 v);
int  wait_key(void);
int  key_abort(void);                           /* ESC pressed?           */
void pager(const char *file);

/* ---------------- options ---------------- */
typedef struct {
    int verbose;
    int longmode;
    int autorun;
    int noscreen;        /* /NOVIS : skip visual test in /AUTO */
    int trace;           /* /TRACE or menu T: step trace of test 8 in the log */
    int warm;            /* /WARM:<minutes>: monitor after the tests, 0 = no  */
    int hold;            /* /HOLD: hold one line for the multimeter, no tests */
    int nobank;          /* /NOBANK: 4 MB frame buffer tested with banking off */
    int sim;             /* simulated fault (self-test)        */
    int simA, simB, simC;
} Opts;
extern Opts opt;

enum {
    SIM_NONE = 0,
    SIM_TMUDEAD,     /* TMU never delivers pixels                       */
    SIM_TFBIT,       /* TF line stuck 0, simA = 565 bit                 */
    SIM_FTBIT,       /* FT data line stuck 0 on texture writes, simA=bit*/
    SIM_TEXLANE,     /* TMU DRAM lane simA bit simB stuck 1             */
    SIM_TEXADDR,     /* TMU address bit simA stuck 0 (aliasing)         */
    SIM_FBCHIP,      /* FB DRAM chip simA bit simB stuck 0              */
    SIM_FBADDR,      /* FB address (y bit simA) stuck 0                 */
    SIM_CFGNOISE,    /* config readback noisy                           */
    SIM_BRIDGE,      /* write data bit simA follows bit simB (50%)      */
    SIM_FBSTUCK,     /* FB DRAM chip 1, front buffer only: bit simA reads 1 */
    SIM_CHIPBRIDGE,  /* bit simC of FB chips 0+1 (simA = 0) or 2+3 (1)
                        interfere; simB = 1: a short, 0 wins             */
    SIM_PCIWR,       /* PCI AD simA loses 1s on writes at 0 wait states  */
    SIM_FBIWR,       /* inside the FBI: CPU data bit simA follows bit simB
                        (50%) after the PCI pins; simC = 0 LFB + texture,
                        1 16-bit LFB pixel pairs + texture only, 2 every
                        write through the PCI FIFO (also 3D registers)    */
    SIM_DQLEAK,      /* DRAM side: on chips in mask simA, bit simB follows
                        bit simC of the same pixel (50%), all data        */
    SIM_RDPATH,      /* inside the FBI, LFB READ path: on every LFB read,
                        PCI AD simA follows AD simB (50%); the data in
                        memory and register reads stay correct           */
    SIM_DQDET,       /* like dqleak, but decided by the data: bit simB
                        follows bit simC when they differ and at least 7
                        of the other 14 bits are 1 (same value, same result) */
    SIM_TEXSHORT,    /* 2.10: texture DRAM bank simA: I/O simB and I/O simC
                        shorted, 1 wins (stored as the OR of both)        */
    SIM_FBOPEN,      /* 2.18: the line of bit simB of FB chip simA is open: it
                        reads 1 only when bits simB-1, simB and simB+1 of the
                        other chip of the word are 1 (picked up from the lines
                        next to it), whatever was written. The Monster 3D's
                        real fault: same rates as samples/monster3d/22       */
    SIM_FBSEL,       /* 2.18: select lines of the FB chips in mask simA: simB 0 =
                        they never answer, 1 / 2 = only bits 0-7 / 8-15 do
                        not, 3 = one address line has no effect            */
    SIM_TEXWEAK,     /* 2.18: a contact that is only just good enough: bit simB of
                        texture bank simA reads 1, at 16 MHz only in the first
                        64 KB, at higher clocks everywhere; simC = 1: only
                        above 36 MHz                                      */
    SIM_TEXCAS,      /* 2.18: texture CAS line simA (0-3 = TEX_CAS0-3) too slow
                        above 25 MHz: one byte of banks 0+1 or 2+3 is wrong */
    SIM_HANG         /* 2.15: the FBI stays busy for good from the middle of
                        section simA on                                   */
};

/* which write path a CPU write takes (for the fault simulation) */
enum { WP_INIT = 0, WP_FIFOREG, WP_LFB16, WP_LFB32, WP_TEX };

/* ---------------- hardware (hw.c) ---------------- */
extern FxU32 *sstbase;
extern volatile Sstregs *sst;
extern int pci_bus, pci_dev;
extern FxU32 g_tmuInit0, g_tmuInit1;
extern int g_inited;
extern unsigned long g_timeouts;
extern int g_timeout_reported;
extern FxU32 g_last_status;
extern int g_fifo_stuck;
extern int g_grxclk;           /* MHz currently set */
extern int g_video_on;
extern int g_wrws;
extern FxU32 g_pre[6];         /* fbiInit0-4 + status before our init */
extern int g_lfb_rbuf;
extern FxU32 sst1HangCount, sst1HangStatus, sst1IdleLimit, sst1HangRun;
extern void (*sst1HangHook)(void);
/* a card that hangs (hw.c, run_test() in mojo2.c) */
enum { HANG_DEAD = 1,          /* stays busy, also after resets            */
       HANG_SLOW };            /* answers again after resets, but hangs on and on */
extern int g_dead, g_scan, g_guard, g_step, g_need_tmu, g_simhang;
extern int g_menuloop;         /* menus V and S: lfb_wr32/lfb_rd32 look at the FIFO */
extern double g_waited;
extern jmp_buf g_guard_jmp, g_step_jmp;
int   card_alive(void);              /* reset, then: is the chip idle?      */
void  scan_end(void);                /* g_scan-- and check the card          */
void  must_be_alive(void);           /* not alive: the test ends here        */

FxU32 pci_rd(int bus, int dev, int fn, int reg);
void  pci_wr(int bus, int dev, int fn, int reg, FxU32 v);
int   pci_find_3dfx(void);           /* lists 3dfx devices, sets pci_bus/dev */
const char *pci_other_name(void);    /* R.pci_other_id in words: "Voodoo2"   */
FxU32 rdstat(void);
void  print_status(FxU32 s);
int   idle_to(double seconds);       /* 1 = idle, 0 = timeout */
int   fifo_wait(int entries);        /* 1 = ok, 0 = stuck */
void  recover(void);
int   wait_render(const char *what);
void  init_enable(int fifo);         /* PCI initEnable (0x40) */
int   hw_open(void);
int   hw_reinit(void);
void  hw_close(void);
int   set_grxclk(int mhz, int ftdel, int tfdel);
void  set_delays(int ftdel, int tfdel);
int   default_delay_for(int mhz);    /* 3dfx's FT<<4|TF for this chip revision */
extern int g_fb_banked;                       /* 4 MB FB: DRAM banking on */
void  layout_640(void);
void  layout_full(int pages);                 /* 2.8: 3 buffers over all memory */
void  layout_800(void);
void  px_layout(sst1VideoTimingStruct *rez);
int   px_chip(int buf, int x, int y);          /* 2.17: frame buffer DRAM 0-3 of a pixel */

/* rendering helpers */
void  r_reset_state(void);
void  r_clip(int x0, int y0, int x1, int y1);   /* enables rect clip */
void  r_noclip(void);
void  r_fill(int x, int y, int w, int h, FxU32 rgb, int dither);
void  r_tri_flat(int x, int y, int size, FxU32 rgb, int dither);
void  r_tex_rect(int x, int y, int w, int h, int s0, int t0);
void  r_tri_tex(int x, int y, int size);
void  r_fill_loop(int x, int y, int w, int h, FxU16 c, int n);
void  r_rewrite_block(int buf, int x, int y, int w, int h, int n);
FxU32 lfb_rd32(int x, int y);
FxU32 lfb_rd32_raw(int x, int y);             /* no simulated read fault  */
FxU16 lfb_pix(int x, int y);
void  lfb_wr32(int x, int y, FxU32 v);
void  lfb_mode_rw(int wbuf, int rbuf);        /* raw 565, no pipeline   */
void  lfb_read_front(void);
void  read_block(int x, int y, int w, int h, FxU16 *dst);
FxU16 rgb565(FxU32 rgb);
FxU32 rgb888(FxU16 p);

/* texture helpers */
void  tex_cfg_mem(int mb);                    /* trexInit0 for 1/2/4 MB */
void  tex_mode(FxU32 fmt_and_combine);
int   tex_write_block(FxU32 base, int s0, int t0, int w, int h,
                      FxU16 (*gen)(FxU32 addr, int s, int t, void *ctx), void *ctx);
void  tex_render_block(FxU32 base, FxU32 texmode, int x, int y, int w, int h);
extern int g_s_off;
extern FxU32 g_tex_fbz;   /* calibrated s/t start offset (14.18) */

/* dither-sum colour recovery */
int   build_sum_tables(void);
extern int g_dup_rb, g_dup_g;
int   ensure_sums(void);
int   read_color8(int x, int y, FxU32 *rgb, FxU16 px[16]);

/* ---------------- results (tests.c) ---------------- */
typedef struct {
    int ran, pass;                             /* ran = 0: not run / stopped early */
} TR;

typedef struct {
    /* system */
    TR pci; FxU32 pci_status_before, pci_status_after;
    int pci_ndev;                              /* 2.9c: devices answering on the bus */
    int pci_near_bus, pci_near_dev, pci_near_bits; FxU32 pci_near_id; /* ID 1-2 bits off 121A:0001 */
    TR init; int dac_type; int fbi_rev; FxU32 fbi_cfg; int fb_mb_3dfx;
    TR dacbus; FxU8 dac_stuck0, dac_stuck1;
    TR pcibus; FxU32 pci_s0, pci_s1; unsigned long pci_err, pci_rdflip; int pci_ka, pci_jb;
    int fb_ka, fb_jb, tx_ka, tx_jb;
    unsigned long fb_map[2][4][16]; FxU16 fb_bufmask[2][4];  /* [buffer][chip] */
    int pt_ran; unsigned long pt_e0, pt_e1, pt_eff, pt_erd, pt_eiso, pt_eramp, pt_nramp, pt_n;
    int ia_line[4];                            /* 2.18: LINE_* below, bit ia_v[] */
    int ia_n, ia_v[4], ia_p[4]; double ia_rd[4], ia_rs[4], ia_r0[4], ia_r1[4], ia_m[4][2][2];
    /* frame buffer */
    /* 2.17: [4] = the four DRAM chips FB-A .. FB-D (px_chip), not x mod 4 */
    TR fbdata; FxU16 fb_s0[4], fb_s1[4];
    TR fbaddr; unsigned long fb_err; int fb_alias_x[10], fb_alias_y[10], fb_alias_buf;
    unsigned long fb_al_chip[4], fb_cells;     /* 2.18: aliasing hits per chip; cells checked per chip */
    FxU16 fb_xor[4];
    /* FBI */
    TR fbirender; FxU16 fbi_wrong; int dither_dup;
    /* TMU link */
    TR tmuresp; int tmu_timeouts; int tmu_untouched; FxU32 tmu_stat;
    TR tmuconst; FxU16 const_wrong; int const_other;
    TR tmucfg; int cfg_ok_runs; int cfg_runs; FxU32 cfg_val; int cfg_stable;
    TR tf; FxU8 tf_c0, tf_c1, tf_a0, tf_a1; int tf_nodecode;
    /* texture RAM */
    TR texsize; int tex_mb;
    TR texdata; FxU16 tx_s0[4], tx_s1[4];
    TR texaddr; unsigned long tx_err; int tx_alias[24]; FxU16 tx_xor[4];
    /* 2.10: the same per texture DRAM BANK (bank = (s & 1) | (t & 1) << 1,
       the TMU's 4-way interleave for single-cycle bilinear: one chip each).
       tx_* above are per FRAME BUFFER chip the texel is read through */
    FxU16 tb_s0[4], tb_s1[4], tb_xor[4];
    int tsh_n;                                 /* shorted DRAM data pins found  */
    int tsh_bank[4], tsh_bit[4], tsh_pbank[4], tsh_pbit[4];
    int tsh_kind[4];                           /* TSH_* below                   */
    unsigned long tsh_err[4], tsh_fol[4];      /* errors / explained by partner */
    unsigned long tsh_diff[4], tsh_fail[4];    /* confirm: pair differed / failed */
    unsigned long tsh_or[4], tsh_and[4], tsh_ab[4], tsh_ba[4];
    /* sweeps */
    TR ftsweep; int ft_ok_mask, tf_ok_mask;
    TR clk; int clk_n; int clk_mhz[24]; int clk_cfg[24]; int clk_tex[24]; int clk_fb[24];
    int clk_del[24];                           /* default FT<<4|TF used          */
    int clk_ftm[24], clk_tfm[24];              /* FT / TF delays that work there */
    int clk_bdel[24], clk_cfg2[24], clk_tex2[24]; /* retry with the best delays  */
    int clk_kind;                              /* CLK_* below                    */
    int clk_settle[24];                        /* failed once, passed on repeat  */
    int clk_marg[24];                          /* steps of margin around 3dfx delay */
    int clk_warn;                              /* other clocks lack margin, 50 OK */
    unsigned long scan_timeouts;               /* expected: delay scan edges     */
    /* 2.2: gate (third variable) for the failing frame buffer bits */
    int ia_gate[4];                            /* G_* in tests.c                */
    double ia_g1[4], ia_g0[4]; double ia_base[4];
    int fb_sizing_mixed;                       /* 3dfx sizing changed between tries */
    /* 2.2: write path map (section 4b) */
    TR wpath;
    unsigned long wp_n[3], wp_e[3];            /* 0 = 565, 1 = 555, 2 = 888    */
    unsigned long wp_adn[3][32], wp_ade[3][32];/* per AD line: tested / wrong  */
    FxU16 wp_pos[3][4];                        /* stored bits wrong per chip    */
    FxU32 wp_ad[3];                            /* AD lines with errors          */
    int wp_cls[32];                            /* per AD line: WPL_* below      */
    int wp_class;                              /* overall: WPC_* below          */
    int wp_ka, wp_jb;                          /* bridge found in 888/565 data  */
    unsigned long ff_n, ff_e;                  /* FIFO register fills (c1)      */
    unsigned long ff_adn[32], ff_ade[32]; FxU32 ff_ad; FxU16 ff_chip[4];
    int ff_chipspec;                           /* errors follow chips, not c1 bits */
    unsigned long gb_n, gb_e; FxU16 gb_chip[4]; int gb_off, gb_bands_bad, gb_chipspec;
    /* 2.2: texture shift test */
    int ts_ran, ts_side; unsigned long ts_e[2], ts_n; FxU16 ts_tex[4], ts_scr[4];
    /* 2.2: dither table duplicates by kind */
    int dither_rb, dither_g;
    /* 2.5: read path (section 4c) */
    TR rpath;
    int rp_class;                              /* RPC_* below                    */
    int rp_map[3];                             /* transform found per swap mode  */
    unsigned long rp_npix, rp_ndw;             /* per pass: pixels per chip, dwords */
    unsigned long rp_rd_e[4];                  /* wrong pixels per normal read   */
    unsigned long rp_e0[4][16];                /* 1st normal read: errors per chip bit */
    unsigned long rp_any[4][16], rp_stable[4][16]; /* cells wrong in 1+ / all reads */
    unsigned long rp_ade0[32];                 /* 1st normal read: errors per AD */
    unsigned long rp_me[3][4][16];             /* swap modes: errors per memory bit */
    unsigned long rp_ade[3][32];               /* swap modes: errors per raw AD  */
    int rp_follow, rp_stay, rp_both;           /* decisions over (bit, mode)     */
    double rp_flip;                            /* share of wrong cells that change */
    int rp_vb[4], rp_nv;                       /* failing memory bits (chip*16+bit) */
    /* 2.5: value map (4c) - all 65536 pixel values in a failing chip */
    int rv_n, rv_vb[4], rv_kind[4];            /* bits analysed, RV_* below      */
    unsigned long rv_fail[4], rv_f0[4], rv_f1[4]; /* values failing / of 0s / of 1s */
    double rv_rd[4], rv_wr[4], rv_ctx[4];      /* same values fail: reread / rewrite / other chip random */
    double rv_mv[4], rv_pos[4];                /* 2.17: values moved: same VALUES / same PLACES fail */
    int rv_ib[4][3]; double rv_inf[4][3];      /* bits that decide it, influence */
    double rv_pdiff[4], rv_pfrac[4];           /* failing values where the top bit
                                                  differs / of those values: fail */
    int rv_spread[4];                          /* other bits with a say (>= 3%)  */
    double rv_phi[4], rv_plo[4];               /* fail rate, many / few other 1s */
    /* 2.6: texture cells read back through good frame buffer bits only */
    TR texgood; unsigned long txg_err; FxU16 txg_xor[4], txg_unver[4];
    int dac_wma_odd;                           /* DAC address reg odd, bus OK     */
    int tx_up;                                 /* 2.7: TXU_* probe above 2 MB      */
    int tex_mb_start;                          /* 2.9b: 3dfx TMU sizing in section 2 */
    /* 2.8 (B6): every cell of the whole frame buffer, 3 buffers (4d) */
    TR fbfull; int fm_mb, fm_pages, fm_rows, fm_nreg; double fm_cov;
    unsigned long fm_err, fm_n, fm_reg_e[8], fm_reg_n[8], fm_buf_e[3];
    FxU16 fm_xor[4], fm_reg_x[8][4];           /* wrong bits per chip, per region */
    unsigned long fm_alias_buf, fm_alias_x[10], fm_alias_y[10];
    int dac_pll_ok;                            /* ICS PLL defaults (-1 n/a)       */
    int pci_nobar;                             /* BAR0 = 0: no address from the BIOS */
    int hung;                                  /* HANG_*: MOJO2 stopped testing  */
    const char *hung_sec, *hung_name;          /* where                          */
    FxU32 hung_stat;                           /* status register at that moment */
    long warm_s, warm_first;                   /* 2.18 /WARM: seconds run, first error (-1 none) */
    unsigned long warm_fb, warm_tex, warm_pic;
    /* 2.18: wrong texels per texture bank at higher clocks: clock sweep with
       3dfx's delays, and warm-up test */
    unsigned long clk_te[4], warm_te[4]; FxU16 clk_tx[4], warm_tx[4];
    FxU32 pci_other_id;                        /* another 3dfx card (Voodoo2, Voodoo3 ...), 0 = none */
    int pci_other_bus, pci_other_dev;
} Results;

/* per AD line: where does a CPU write lose this bit? */
enum { WPL_NONE = 0, WPL_AD, WPL_PACK16, WPL_STORED, WPL_PCI, WPL_UNCLEAR };
/* overall write path verdict */
enum { WPC_NONE = 0, WPC_PCI, WPC_FIFO, WPC_LFBPATH, WPC_PACK16, WPC_MEMSIDE_FBI,
       WPC_MEMSIDE_DRAM, WPC_UNCLEAR,
       WPC_WHOLEBUS,     /* 2.7: (nearly) every memory bit fails: no line to follow */
       WPC_ALIAS };      /* cells hold other cells' data (section 4): the same       */
int  fb_wholebus(void);                         /* 48+ of 64 FB data bits fail      */
int  fb_alias_fault(void);                      /* section 4 found aliasing          */
/* clock sweep verdict */
enum { CLK_OK = 0, CLK_SPEED, CLK_DELAY, CLK_FBMEM, CLK_LOW, CLK_MIXED,
       CLK_TEXMEM,          /* 2.18: the texture memory is faulty (section 7) */
       CLK_TEXLINE };       /* 2.18: one texture line (data or CAS) is too slow */
int  tex_slow_line(int *bank, FxU16 *bits);  /* section 7 passes, at 50 MHz one line of one chip fails */
int  tex_slow_cas(int *banks, int *high);    /* the same for one byte: its CAS line; *banks = bit mask     */
/* read path (4c): where does a failing bit go wrong? */
enum { RPC_NONE = 0, RPC_READPATH, RPC_MEM_READ, RPC_MEM_STORED, RPC_MEM_MIXED,
       RPC_FLIP, RPC_STABLE, RPC_UNCLEAR };
/* value map (4c): what decides whether a bit fails? */
enum { RV_NONE = 0, RV_DET, RV_CTX, RV_WRITE, RV_READ, RV_MIXED, RV_PLACE };
/* 2.7: texture memory above 2 MB when 3dfx sizing says 2 MB */
enum { TXU_NOTRIED = 0, TXU_WORKS, TXU_MOSTLY, TXU_ALIAS, TXU_NONE, TXU_STALL };
/* 2.18: a select or address line of the frame buffer memory (fb_select_fault) */
enum { SEL_NONE = 0, SEL_DEAD,                  /* whole chips never answer: RAS, CAS, OE, WE ... */
       SEL_LOW, SEL_HIGH,                       /* bits 0-7 / 8-15 of one chip never answer: its LCAS / UCAS pin */
       SEL_ADDR };                              /* cells of these chips alias: address line     */
int  fb_select_fault(int *chips);               /* SEL_*, *chips = bit mask of FB-A..D          */
int  fb_cas_fbi_pin(int chip);                  /* FBI pins, the same on every card             */
int  fb_ras_fbi_pin(int chip);
int  tex_cas_tmu_pin(int bank, int high);
/* 2.18: does a failing frame buffer bit still carry data? */
enum { LINE_DATA = 0,      /* what is read still depends on what was written    */
       LINE_OPEN,          /* it does not: reads 0 and 1, the line floats       */
       LINE_LOW, LINE_HIGH /* it does not: always the same                      */
};
int  fb_line_shares(double *fbi, double *bus, double *dram); /* from the cause ranking */
int  tex_chip_shares(double *bus, double *dram, double *tmu);   /* one bad texture DRAM: the same */
int  fb_line_open(int *v);                      /* a LINE_OPEN bit in ia_v[], 0 = none  */
/* 2.10: how two shorted texture data lines read when written differently */
enum { TSH_OR = 1, TSH_AND, TSH_FOLLOW, TSH_MIXED };
int tex_bank(int s, int t);                     /* texture DRAM bank of texel s,t   */
/* texture shift test: which side holds the error? */
enum { TS_UNKNOWN = 0, TS_CLEAN, TS_TEXEL, TS_SCREEN, TS_MIXED };
extern Results R;

void t_pci(void);
void t_init_info(void);
void t_dacbus(void);
void t_pcibus(void);
const char *pci_pin(int ad);
int   pci_fbi_pin(int ad);                     /* FBI pin of PCI ADn */
void t_fb(void);
void t_fbfull(void);                            /* 2.8: section 4d, B6 */
int  fm_aliasing(void);
void t_wpath(void);
void t_rpath(void);
int  rp_readpath(void);                         /* 4c: error made on the way OUT */
void t_fbi_render(void);
void t_tmu_link(void);
void t_tf_bus(void);
void t_tex(void);
void t_sweep_delays(void);
void t_clock_sweep(void);
void t_pci_after(void);
void go_clock(int mhz);                         /* set it, let PLL and TMU settle */
unsigned long live_monitor(int what, long seconds);   /* what: 1 FB, 2 texture, 4 drawing */
void spk(int on);                              /* the PC's speaker               */
enum { RP_FBDRAM = 1, RP_TXDRAM = 2, RP_FBI = 4, RP_TMU = 8, RP_DAC = 16 };
extern int g_replaced;
const char *replaced_text(void);
enum { RW_FBIPINS = 1, RW_FBDRAMPINS = 2, RW_TMUPINS = 4, RW_TXDRAMPINS = 8 };
enum { COLD_UNKNOWN = 0, COLD_NOCHANGE, COLD_CHANGES };
extern int g_reworked, g_cold;
const char *reworked_text(void);
const char *reworked_nice(void);
const char *cold_nice(void);
int  fb_part_of_chip(int *chip, int *buf);      /* errors in a part of one FB DRAM only */
int  rv_same_signature(int *k1, int *k2);       /* 4c: same bit + deciders on 2 chips */
int  rv_deciders_far(int k);                    /* deciding bits not neighbour pins   */
const char *replaced_nice(void);
void replaced_menu(void);
void cfg_load(void);
void cfg_save(void);
const char *cfg_badcard(void);                  /* CARD= word MOJO2 does not know */
void bit_toggle(int chip, int bit);
int  read_tmu_config(FxU32 tmuInit1, FxU32 *cfg, FxU16 px[16], int sel);
void verdict(void);
void health_report(void);
void health_summary(void);
int  health_part(int i, char *key, char *val);  /* part i for MOJO2.RES, 0 = no more */
void result_page(long secs);
int  fbi_drawn_fails_4b(void);
int  wp_line_text(int ad, char *buf);
int  pt_ramp_major(void);
unsigned long pt_ratio(void);
void run_all(void);
int  tests_failed(void);                        /* how many tests ran and failed   */

/* visual + scope (mojo2.c / vis.c) */
void visual_menu(void);
void scope_menu(void);

/* measure one line (measure.c) */
void hold_menu(void);                           /* menu S -> H                     */
int  hold_parse(const char *s);                 /* the part after /HOLD            */
void hold_cmdline(void);
int  bad_line_text(int i, char *buf);           /* bad line i for MOJO2.RES, 0 = no more */
const char *hold_option(void);                  /* "/HOLD:B:7:1" for the first bad line */

/* ---------------- card wiring: chip names and pins (wiring.c) ---------------- */
extern int g_card;                              /* 0 = not chosen                  */
extern char g_fbname[4][8], g_txname[4][8];     /* MOJO2.CFG FBCHIP= / TEXCHIP=    */
int  card_count(void);
const char *card_key(int c);                    /* MOJO2.CFG CARD= word            */
const char *card_name(void);
int  card_known(void);
int  card_traced(void);                         /* 0 assumed, 1 chips measured, 2 every line */
int  card_set(const char *key);
int  fb_fbi_pin(int chip, int bit);
int  fb_dq_pin(int chip, int bit);              /* pin of the frame buffer DRAM    */
int  fb_io(int chip, int bit);                  /* its I/O number                  */
int  fbchip_sure(int chip);                     /* 0 no name, 1 assumed, 2 sure    */
const char *fbchip(int chip);                   /* "U9", "U9?", "FB-A"             */
const char *fb_name(int chip);                  /* "FB-A (U9)", "FB-A"             */
void fb_dq_name(int chip, int bit, char *buf);
void fb_dq_short(int chip, int bit, char *buf);
int  tex_dq_pin(int bank, int bit);             /* pin of the texture DRAM         */
int  tex_io(int bank, int bit);
int  txchip_sure(int bank);
const char *txchip(int bank);                   /* "U1", "U3 or U4", "bank-0 chip" */
const char *tex_bank_name(int bank);            /* "bank 0 (s even, t even) = U1"  */
const char *tex_tmu_pins(int bank, int b1, int b2);

/* sim helpers */
FxU16 sim_tex_texel(FxU32 addr, int s, FxU16 v);
FxU32 sim_tex_addr(FxU32 addr);
FxU32 sim_bus_w(FxU32 v);
FxU32 sim_wr(FxU32 v, int path);
FxU32 sim_dram(int buf, int x, int y, FxU32 d);
FxU32 sim_rd(FxU32 v);
int   sim_rand(void);
FxU16 sim_tmu_pixel(FxU16 v);

#endif
