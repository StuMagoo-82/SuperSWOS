/*
 * crash_note.c -- SuperSWOS on Windows: a crash leaves a line in the log, and a laptop's stronger graphics card is asked for.
 * Copyright (C) 2026 Stu Magoo Games; GPL-3.0-or-later, as OpenSWOS.
 *
 * The log only stopped where the game did. Now its last lines say which file the crash was in (the game's own, or the graphics
 * driver's) and where the game was: places in SWOS.exe, that a build with its symbols turns into lines. The next start keeps
 * such a log as "SuperSWOS crash.log" (the log itself is written anew at each start). Windows's own crash file is made as ever.
 */
#include "crash_note.h"

#ifdef _WIN32
#include <io.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>

/* Read by NVIDIA's and AMD's drivers from the exe: with two cards, the stronger one. */
__declspec(dllexport) DWORD NvOptimusEnablement = 1;
__declspec(dllexport) DWORD AmdPowerXpressRequestHighPerformance = 1;

#define MARK "[crash]"

static HANDLE s_log = INVALID_HANDLE_VALUE;
static DWORD s_main;
static HANDLE s_mainThread;
static uintptr_t s_text, s_end;

static void say(const char *line)
{
    DWORD n;
    WriteFile(s_log, line, (DWORD)strlen(line), &n, NULL);
}

/* The places in SWOS.exe found on a stack, the newest first. */
static void places(const char *whose, uintptr_t sp)
{
    char line[900];
    int at = snprintf(line, sizeof line, MARK " %s:", whose), n = 0;
    MEMORY_BASIC_INFORMATION mi;
    if (!VirtualQuery((const void *)sp, &mi, sizeof mi) || mi.State != MEM_COMMIT || (mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)))
        return;
    const uintptr_t end = (uintptr_t)mi.BaseAddress + mi.RegionSize;
    for (uintptr_t p = sp & ~(uintptr_t)(sizeof p - 1); p + sizeof p <= end && n < 40; p += sizeof p) {
        const uintptr_t v = *(const uintptr_t *)p;
        if (v >= s_text && v < s_end) {
            at += snprintf(line + at, sizeof line - (size_t)at, " %lx", (unsigned long)(v - (uintptr_t)GetModuleHandleA(NULL)));
            n++;
        }
    }
    snprintf(line + at, sizeof line - (size_t)at, "%s\r\n", n ? "" : " none");
    say(line);
}

static uintptr_t stack_of(const CONTEXT *c)
{
#ifdef _WIN64
    return (uintptr_t)c->Rsp;
#else
    return (uintptr_t)c->Esp;
#endif
}

static LONG WINAPI crashed(EXCEPTION_POINTERS *e)
{
    static LONG once;
    if (InterlockedExchange(&once, 1) || s_log == INVALID_HANDLE_VALUE)
        return EXCEPTION_CONTINUE_SEARCH;
    const EXCEPTION_RECORD *r = e->ExceptionRecord;
    char path[MAX_PATH] = "", line[MAX_PATH + 200];
    MEMORY_BASIC_INFORMATION mi;
    uintptr_t base = 0;
    if (VirtualQuery(r->ExceptionAddress, &mi, sizeof mi) && mi.Type == MEM_IMAGE) {
        base = (uintptr_t)mi.AllocationBase;
        GetModuleFileNameA((HMODULE)base, path, sizeof path);
    }
    const char *file = strrchr(path, '\\');                     /* (its folders may have the player's name in them) */
    snprintf(line, sizeof line, MARK " %08lx in %s at %lx, %s thread\r\n", (unsigned long)r->ExceptionCode, *path ? file ? file + 1 : path : "no file",
             (unsigned long)((uintptr_t)r->ExceptionAddress - base), GetCurrentThreadId() == s_main ? "the game's" : "another");
    say(line);
    places("this thread was at", stack_of(e->ContextRecord));
    if (GetCurrentThreadId() != s_main && s_mainThread) {
        CONTEXT c;
        memset(&c, 0, sizeof c);
        c.ContextFlags = CONTEXT_CONTROL;
        if (SuspendThread(s_mainThread) != (DWORD)-1) {
            if (GetThreadContext(s_mainThread, &c))
                places("the game was at", stack_of(&c));
            ResumeThread(s_mainThread);
        }
    }
    FlushFileBuffers(s_log);
    return EXCEPTION_CONTINUE_SEARCH;                           /* (Windows goes on as without us: its own crash file) */
}

void CrashNote_KeepLast(const char *log)
{
    char line[1200], kept[1200];
    int found = 0;
    FILE *f = fopen(log, "rb");
    if (!f)
        return;
    while (!found && fgets(line, sizeof line, f))
        found = !strncmp(line, MARK, sizeof MARK - 1);
    fclose(f);
    if (!found)
        return;
    snprintf(kept, sizeof kept, "%.*s crash.log", (int)(strlen(log) - 4), log);     /* (less its ".log") */
    CopyFileA(log, kept, FALSE);                /* (not renamed: Windows may still have the crashed game, and its log, open) */
}

void CrashNote_Begin(FILE *log)
{
    const IMAGE_DOS_HEADER *dos = (const IMAGE_DOS_HEADER *)GetModuleHandleA(NULL);
    const IMAGE_NT_HEADERS *nt = (const IMAGE_NT_HEADERS *)((const char *)dos + dos->e_lfanew);
    s_text = (uintptr_t)dos + nt->OptionalHeader.BaseOfCode;
    s_end = s_text + nt->OptionalHeader.SizeOfCode;
    s_log = (HANDLE)_get_osfhandle(_fileno(log));
    s_main = GetCurrentThreadId();
    DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &s_mainThread, 0, FALSE, DUPLICATE_SAME_ACCESS);
    SetUnhandledExceptionFilter(crashed);
}

/* SWOS_TEST_CRASH=1 the game's thread, =2 another's. */
static DWORD WINAPI fall(void *p)
{
    Sleep(1500);
    *(volatile int *)p = 1;
    return 0;
}
void CrashNote_Test(int how)
{
    if (how == 2)
        CreateThread(NULL, 0, fall, (void *)16, 0, NULL);
    else if (how == 1)
        fall((void *)16);
}

#else
void CrashNote_KeepLast(const char *log) { (void)log; }
void CrashNote_Begin(FILE *log) { (void)log; }
void CrashNote_Test(int how) { (void)how; }
#endif
