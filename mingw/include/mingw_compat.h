/* Force-included in our MinGW (native Windows) build only: what SWOS United gets from Cygwin. */
#ifndef MINGW_COMPAT_H
#define MINGW_COMPAT_H
#include <stdlib.h>
int _mkdir(const char *path);     /* (not <direct.h>: src/conti_view.c has an open() of its own) */
static inline int mingw_setenv(const char *name, const char *value, int overwrite)
{
    if (!overwrite && getenv(name)) return 0;
    return _putenv_s(name, value);
}
#define setenv mingw_setenv
/* src/swos_io.c uses these two with no SDL header. */
char *SDL_GetBasePath(void);
void  SDL_free(void *mem);
#ifdef COMPAT_LEAGUE_PHASE
/* src/league_phase.c has a static function of its own named unlink. */
#include <io.h>
#include <unistd.h>
#define unlink league_phase_unlink
#endif
#endif
