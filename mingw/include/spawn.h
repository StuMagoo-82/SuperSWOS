/* posix_spawn for our MinGW build: src/assets_check.c starts the data setup with it. */
#ifndef MINGW_SPAWN_H
#define MINGW_SPAWN_H
#include <errno.h>
#include <process.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/types.h>
static inline int posix_spawn(pid_t *pid, const char *path, const void *actions, const void *attr,
                              char *const argv[], char *const envp[])
{
    (void)actions; (void)attr; (void)envp;
    char quoted[1100];                          /* (_spawnv joins the arguments: a path with spaces needs quotes) */
    snprintf(quoted, sizeof quoted, "\"%s\"", path);
    const char *args[3] = { quoted, argv[1], NULL };
    const intptr_t h = _spawnv(_P_NOWAIT, path, args);
    if (h == -1) return errno;
    if (pid) *pid = (pid_t)h;
    return 0;
}
#endif
