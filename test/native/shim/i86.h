#ifndef SHIM_I86_H
#define SHIM_I86_H
struct SHIM_BYTEREGS { unsigned char al, ah, _a2, _a3, bl, bh, _b2, _b3, cl, ch, _c2, _c3, dl, dh, _d2, _d3; };
struct SHIM_DWORDREGS { unsigned int eax, ebx, ecx, edx, esi, edi, cflag; };
struct SHIM_WORDREGS { unsigned short ax, _a, bx, _b, cx, _c, dx, _d, si, _s, di, _dd; };
union REGS { struct SHIM_DWORDREGS x; struct SHIM_WORDREGS w; struct SHIM_BYTEREGS h; };
struct SREGS { unsigned short es, cs, ss, ds, fs, gs; };
int int386(int n, union REGS *in, union REGS *out);
int int386x(int n, union REGS *in, union REGS *out, struct SREGS *s);
#endif
