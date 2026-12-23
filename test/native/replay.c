/* Replay of result data (M2R.BIN from the DOS build, run in DOSBox-X) through
   MOJO2's verdict / health / result page, natively under ASan/UBSan, for every
   combination of the "what was done to this card" settings. Test tool only. */
#include "mojo2.h"
extern int mojo2_main(int argc, char **argv);
extern int quiet_console;
static int load(const char *fn)
{
    FILE *f = fopen(fn, "rb");
    int sz = 0;
    if (!f) { perror(fn); return 0; }
    if (fread(&sz, 4, 1, f) != 1 || sz != (int)sizeof(R)) {
        fprintf(stderr, "%s: Results size %d, native build has %d\n", fn, sz, (int)sizeof(R));
        fclose(f); return 0;
    }
    if (fread(&R, sizeof(R), 1, f) != 1) return 0;
    fread(&pci_bus, 4, 1, f); fread(&pci_dev, 4, 1, f);
    fread(&sst1HangCount, 4, 1, f); fread(&g_timeouts, 4, 1, f);
    fread(&g_fb_banked, 4, 1, f); fread(&opt, sizeof(opt), 1, f);
    fclose(f);
    return 1;
}
int main(int argc, char **argv)
{
    int card, rp, rw, cold, n = 0, names;
    const char *mode = argc > 2 ? argv[2] : "all";
    if (argc < 2) { fprintf(stderr, "usage: replay <M2R.BIN|allfail> [one|all]\n"); return 2; }
    logf = fopen("/dev/null", "w");
    quiet_console = 1;
    if (!strcmp(argv[1], "allfail")) {
        /* every test ran and failed: the longest possible "Failed:" list */
        TR *t[] = { &R.pci, &R.dacbus, &R.pcibus, &R.fbdata, &R.fbaddr, &R.wpath, &R.rpath, &R.fbfull,
                    &R.fbirender, &R.tmuresp, &R.tmuconst, &R.tmucfg, &R.texsize, &R.texdata, &R.texaddr,
                    &R.texgood, &R.tf, &R.ftsweep, &R.clk };
        unsigned i;
        memset(&R, 0, sizeof(R));
        pci_bus = 0; pci_dev = 1;
        for (i = 0; i < sizeof(t) / sizeof(t[0]); i++) { t[i]->ran = 1; t[i]->pass = 0; }
        R.init.ran = R.init.pass = 1;
        result_page(1);
        printf("allfail: result_page returned\n");
        return 0;
    }
    if (!load(argv[1])) return 3;
    if (!strcmp(mode, "one")) {
        fclose(logf); logf = stdout;
        verdict(); result_page(1);
        return 0;
    }
    for (names = 0; names < 2; names++)
    for (card = 0; card < card_count(); card++)
        for (rp = 0; rp < 32; rp++)
            for (rw = 0; rw < 16; rw++)
                for (cold = 0; cold < 3; cold++) {
                    g_card = card; g_replaced = rp; g_reworked = rw; g_cold = cold;
                    memset(g_fbname, 0, sizeof(g_fbname)); memset(g_txname, 0, sizeof(g_txname));
                    if (names) {   /* the owner's own chip names, longest allowed */
                        int l;
                        for (l = 0; l < 4; l++) { strcpy(g_fbname[l], "U123456"); strcpy(g_txname[l], "9"); }
                    }
                    verdict();
                    result_page(1);
                    n++;
                }
    printf("%s: %d combinations replayed, sizeof(Results) = %d\n", argv[1], n, (int)sizeof(R));
    return 0;
}
