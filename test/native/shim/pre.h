/* force-included before every file of the native test build */
#ifndef SHIM_PRE_H
#define SHIM_PRE_H
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>
#define stricmp strcasecmp
#define strnicmp strncasecmp
char *strlwr(char *s);
clock_t m2_clock(void);
#define clock m2_clock
#undef CLOCKS_PER_SEC
#define CLOCKS_PER_SEC 1000000L
extern char **environ;
#endif
