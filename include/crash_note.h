/* crash_note.h -- a crash's lines in the log (src/crash_note.c): Windows; nothing elsewhere. */
#ifndef CRASH_NOTE_H
#define CRASH_NOTE_H
#include <stdio.h>
void CrashNote_KeepLast(const char *log);       /* before the log is written anew: one that ends in a crash is kept */
void CrashNote_Begin(FILE *log);
void CrashNote_Test(int how);
#endif
