/*
 * linux_compat.c -- SuperSWOS: the Linux build on older systems. Built on a new one, the game would ask its C
 * library for versions of four calls that systems from before 2023 do not have (glibc 2.36, 2.38). They are
 * answered here with what every system has, so that glibc 2.35 (2022) is enough. 64-bit PC Linux only.
 */
#if defined(__linux__) && defined(__x86_64__) && !defined(__ANDROID__)
#undef _GNU_SOURCE
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

extern ssize_t getrandom(void *buf, size_t len, unsigned flags);
extern long superswos_strtol(const char *s, char **end, int base);
extern unsigned long superswos_strtoul(const char *s, char **end, int base);
__asm__(".symver superswos_strtol,strtol@GLIBC_2.2.5");
__asm__(".symver superswos_strtoul,strtoul@GLIBC_2.2.5");

long __isoc23_strtol(const char *s, char **end, int base) { return superswos_strtol(s, end, base); }
unsigned long __isoc23_strtoul(const char *s, char **end, int base) { return superswos_strtoul(s, end, base); }
double fmod(double x, double y)
{
    long double r = x;
    const long double d = y;
    unsigned short st;
    do
        __asm__ volatile("fprem\n\tfnstsw %1" : "+t"(r), "=a"(st) : "u"(d));
    while (st & 0x400);
    return (double)r;
}
uint32_t arc4random(void)
{
    uint32_t v = 0;
    while (getrandom(&v, sizeof v, 0) != (ssize_t)sizeof v)
        ;
    return v;
}
#else
typedef int linux_compat_is_empty;
#endif
