#ifndef SHIM_CONIO_H
#define SHIM_CONIO_H
int getch(void);
int kbhit(void);
unsigned inp(unsigned port);
unsigned outp(unsigned port, unsigned v);
unsigned inpw(unsigned port);
unsigned outpw(unsigned port, unsigned v);
unsigned long inpd(unsigned port);
unsigned long outpd(unsigned port, unsigned long v);
#endif
