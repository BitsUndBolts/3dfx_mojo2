/*
 * MOJO2 - console (direct text-mode VRAM), log file and pager
 */
#include "mojo2.h"
#include <i86.h>
#include <io.h>

static unsigned short *vram = (unsigned short *)0xB8000;
static int cx = 0, cy = 0, ncols = 80, nrows = 25;
static unsigned char cattr = A_NORM;
FILE *logf = NULL;
int quiet_console = 0;
int g_logsync = 0;   /* 1: every log line is committed to disk (survives a freeze) */

int con_rows(void) { return nrows; }

static void bios_cursor(void)
{
    union REGS r;
    r.h.ah = 2; r.h.bh = 0; r.h.dh = (unsigned char)cy; r.h.dl = (unsigned char)cx;
    int386(0x10, &r, &r);
}

void con_showcursor(int on)
{
    union REGS r;
    r.h.ah = 1;
    r.h.ch = on ? 6 : 0x20;
    r.h.cl = 7;
    int386(0x10, &r, &r);
}

void con_init(void)
{
    unsigned char rows = *(unsigned char *)0x484;
    unsigned short cols = *(unsigned short *)0x44A;
    unsigned char mode = *(unsigned char *)0x449;
    if (mode == 7) vram = (unsigned short *)0xB0000;
    nrows = (rows >= 24 && rows < 60) ? rows + 1 : 25;
    ncols = (cols >= 40 && cols <= 132) ? cols : 80;
    cx = *(unsigned char *)0x450;
    cy = *(unsigned char *)0x451;
    if (cy >= nrows) cy = nrows - 1;
}

void con_attr(unsigned char a) { cattr = a; }

void con_cls(unsigned char attr)
{
    int i;
    for (i = 0; i < ncols * nrows; i++) vram[i] = (unsigned short)((attr << 8) | ' ');
    cx = cy = 0;
    cattr = attr;
    bios_cursor();
}

void con_goto(int x, int y) { cx = x; cy = y; bios_cursor(); }

static void scroll(void)
{
    int i;
    memmove(vram, vram + ncols, (nrows - 1) * ncols * 2);
    for (i = 0; i < ncols; i++)
        vram[(nrows - 1) * ncols + i] = (unsigned short)((A_NORM << 8) | ' ');
}

static int just_wrapped = 0;

void con_putc(int c)
{
    if (c == '\n' && just_wrapped) { just_wrapped = 0; return; }
    just_wrapped = 0;
    if (c == '\n') { cx = 0; cy++; }
    else if (c == '\r') cx = 0;
    else if (c == '\t') { do con_putc(' '); while (cx & 7); return; }
    else {
        vram[cy * ncols + cx] = (unsigned short)((cattr << 8) | (unsigned char)c);
        if (++cx >= ncols) { cx = 0; cy++; just_wrapped = 1; }
    }
    if (cy >= nrows) { scroll(); cy = nrows - 1; }
}

void con_puts(const char *s)
{
    while (*s) con_putc(*s++);
    bios_cursor();
}

void con_text(int x, int y, unsigned char attr, const char *s)
{
    while (*s && x < ncols) {
        vram[y * ncols + x] = (unsigned short)((attr << 8) | (unsigned char)*s++);
        x++;
    }
}

void con_fill(int x, int y, int w, unsigned char attr, int ch)
{
    while (w-- > 0 && x < ncols) {
        vram[y * ncols + x] = (unsigned short)((attr << 8) | (unsigned char)ch);
        x++;
    }
}

/* ---------------- log ---------------- */
static int log_opened;

void log_open(const char *name)
{
    logf = fopen(name, "w");
    log_opened = logf != NULL;
}

/* 0 = the log could not be created: write-protected floppy, CD, full disk */
int log_ok(void)
{
    return log_opened;
}

void log_close(void)
{
    if (logf) fclose(logf);
    logf = NULL;
}

static void emit(unsigned char a, const char *buf)
{
    if (!quiet_console) {
        unsigned char old = cattr;
        cattr = a;
        con_puts(buf);
        cattr = old;
    }
    if (logf) {
        fputs(buf, logf);
        fflush(logf);
        if (g_logsync) fsync(fileno(logf));
    }
}

/* Commit the log to disk now and (on=1) after every further line. fflush
   alone is not enough: DOS only writes the file length into the directory
   when the file is closed or committed, so a freeze left a 0-byte log. */
void log_sync(int on)
{
    g_logsync = on;
    if (logf) { fflush(logf); fsync(fileno(logf)); }
}

/* Step trace for hunting PC freezes. The step code goes to POST port 80h
   (a POST card shows the last one after a freeze); while log_sync is on,
   a "~" line also goes to MOJO2.LOG and is committed at once, so the last
   "~" line in the log is the step that never came back. */
void mojo_trace(int code, const char *fmt, ...)
{
    char buf[200];
    va_list ap;
    outp(0x80, code & 0xFF);
    if (!logf || !g_logsync) return;
    va_start(ap, fmt); vsnprintf(buf, sizeof(buf), fmt, ap); va_end(ap);
    fprintf(logf, "    ~%02X %s\n", code & 0xFF, buf);
    fflush(logf);
    fsync(fileno(logf));
}

void out(const char *fmt, ...)
{
    char buf[1024];
    va_list ap;
    va_start(ap, fmt); vsnprintf(buf, sizeof(buf), fmt, ap); va_end(ap);
    emit(A_NORM, buf);
}

void outa(unsigned char a, const char *fmt, ...)
{
    char buf[1024];
    va_list ap;
    va_start(ap, fmt); vsnprintf(buf, sizeof(buf), fmt, ap); va_end(ap);
    emit(a, buf);
}

void hr(const char *title)
{
    char buf[100];
    int n;
    sprintf(buf, "\n== %s ", title);
    n = 79 - (int)strlen(buf) + 1;   /* buf starts with \n */
    n--;
    while (n-- > 0) strcat(buf, "=");
    strcat(buf, "\n");
    emit(A_TITLE, buf);
}

void sub(const char *title)
{
    char buf[100];
    sprintf(buf, "-- %s\n", title);
    emit(A_INFO, buf);
}

void res(int ok, const char *fmt, ...)
{
    char buf[1024];
    va_list ap;
    va_start(ap, fmt); vsnprintf(buf, sizeof(buf), fmt, ap); va_end(ap);
    emit(ok ? A_PASS : A_FAIL, ok ? "  [PASS] " : "  [FAIL] ");
    emit(A_NORM, buf);
}

void warnl(const char *fmt, ...)
{
    char buf[1024];
    va_list ap;
    va_start(ap, fmt); vsnprintf(buf, sizeof(buf), fmt, ap); va_end(ap);
    emit(A_WARN, "  [WARN] ");
    emit(A_NORM, buf);
}

void infol(const char *fmt, ...)
{
    char buf[1024];
    va_list ap;
    va_start(ap, fmt); vsnprintf(buf, sizeof(buf), fmt, ap); va_end(ap);
    emit(A_INFO, "  [INFO] ");
    emit(A_NORM, buf);
}

void bits16(char *buf, FxU16 v)
{
    int i;
    for (i = 15; i >= 0; i--) {
        *buf++ = (char)((v >> i) & 1 ? '1' : '.');
        if (i == 11 || i == 5) *buf++ = ' ';
    }
    *buf = 0;
}

void bits8(char *buf, FxU8 v)
{
    int i;
    for (i = 7; i >= 0; i--) *buf++ = (char)((v >> i) & 1 ? '1' : '.');
    *buf = 0;
}

int wait_key(void)
{
    int c = getch();
    if (c == 0 || c == 0xE0) c = 0x100 | getch();
    return c;
}

int key_abort(void)
{
    if (kbhit()) {
        int c = wait_key();
        if (c == 27) return 1;
    }
    return 0;
}

/* ---------------- simple pager ---------------- */
void pager(const char *file)
{
    FILE *f = fopen(file, "r");
    char **lines = NULL;
    int n = 0, cap = 0, top = 0, i, k, h;
    char line[256];
    if (!f) return;
    while (fgets(line, sizeof(line), f)) {
        char *p = strchr(line, '\n');
        if (p) *p = 0;
        if (n == cap) {
            cap = cap ? cap * 2 : 512;
            lines = (char **)realloc(lines, cap * sizeof(char *));
            if (!lines) { fclose(f); return; }
        }
        lines[n++] = strdup(line);
    }
    fclose(f);
    h = nrows - 2;
    con_showcursor(0);
    for (;;) {
        char st[90];
        con_fill(0, 0, ncols, A_HEAD, ' ');
        sprintf(st, " %s   line %d/%d   PgUp/PgDn/Home/End/arrows   ESC = back", file, top + 1, n);
        con_text(0, 0, A_HEAD, st);
        for (i = 0; i < h; i++) {
            con_fill(0, i + 1, ncols, A_NORM, ' ');
            if (top + i < n) {
                const char *s = lines[top + i];
                unsigned char a = A_NORM;
                if (strstr(s, "[FAIL]")) a = A_FAIL;
                else if (strstr(s, "[PASS]")) a = A_PASS;
                else if (strstr(s, "[WARN]")) a = A_WARN;
                else if (!strncmp(s, "==", 2)) a = A_TITLE;
                else if (!strncmp(s, "--", 2)) a = A_INFO;
                con_text(0, i + 1, a, s);
            }
        }
        con_fill(0, nrows - 1, ncols, A_BAR, ' ');
        k = wait_key();
        if (k == 27 || k == 'q' || k == 'Q') break;
        if (k == 0x149) top -= h;            /* PgUp */
        else if (k == 0x151) top += h;       /* PgDn */
        else if (k == 0x148) top--;          /* Up   */
        else if (k == 0x150) top++;          /* Down */
        else if (k == 0x147) top = 0;        /* Home */
        else if (k == 0x14F) top = n - h;    /* End  */
        else if (k == ' ') top += h;
        if (top > n - h) top = n - h;
        if (top < 0) top = 0;
    }
    for (i = 0; i < n; i++) free(lines[i]);
    free(lines);
    con_showcursor(1);
}
