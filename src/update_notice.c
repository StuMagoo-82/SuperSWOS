/*
 * update_notice.c -- SuperSWOS: "VERSION 1.2 IS OUT" on the main menu, by Stu Magoo Games. GPL-3.0-or-later.
 *
 * At the start, on a thread of its own, one small text file is read from SuperSWOS's page on GitHub: LATEST.txt, its first
 * line the newest version ("1.2"), its second the page to get it from. When that version is newer than this one, the main
 * menu's empty row (OpenSWOS's MULTIPLAYER, which SuperSWOS is built without) says so, and opens the page. Nothing is sent
 * but the request, nothing is downloaded or changed. With no internet, no answer or an odd one, nothing is shown.
 * Off: OPTIONS, MODS, SuperSWOS, "New version notice".
 *
 * What the file says is believed only so far: digits and dots, and an address on itch.io.
 */
#include "update_notice.h"

#if defined(SWOS_SDL_BUILD)
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game_types.h"
#include "menu_dialog.h"
#include "menu_system.h"
#include "mod_api.h"
#include "mods.h"
#include "project_identity.h"

#define HOST  "raw.githubusercontent.com"
#ifndef UPDATE_PATH
#define UPDATE_PATH "/StuMagoo-82/SuperSWOS/main/LATEST.txt"
#endif
#define PAGE_ELSE "https://stumagoogames.itch.io/superswos"     /* (no address in the file, or not one of itch.io) */
enum { ROW = 14, ANSWER = 512 };

extern MenuEntry _menuEntries[];
extern int32_t Menu_IsMainMenu(void);
extern int Platform_OpenUrl(const char *url);

static char s_version[16], s_page[128];         /* written by the thread before s_news */
static SDL_atomic_t s_news;                     /* 1: a newer version */

/* ---- one small file over https: its length, or -1 ---- */

#if defined(__CYGWIN__) || defined(_WIN32)
/* Windows's own winhttp.dll, found at run time: no windows.h, no new import. */
static int32_t fetch(char *out, int32_t max)
{
    typedef void *H;
    typedef uint16_t W;
    typedef uint32_t D;
#if defined(__i386__)
#define API __attribute__((stdcall))
#else
#define API __attribute__((ms_abi))
#endif
    H (API *open)(const W *, D, const W *, const W *, D);
    int (API *times)(H, int, int, int, int);
    H (API *conn)(H, const W *, uint16_t, D);
    H (API *req)(H, const W *, const W *, const W *, const W *, const W **, D);
    int (API *send)(H, const W *, D, void *, D, D, uintptr_t);
    int (API *recv)(H, void *);
    int (API *head)(H, D, const W *, void *, D *, D *);
    int (API *read)(H, void *, D, D *);
    int (API *shut)(H);
#undef API
    void *lib = SDL_LoadObject("winhttp.dll");
    if (!lib)
        return -1;
#define GET(f, name) (*(void **)&f = SDL_LoadFunction(lib, name))
    if (!GET(open, "WinHttpOpen") || !GET(times, "WinHttpSetTimeouts") || !GET(conn, "WinHttpConnect") ||
        !GET(req, "WinHttpOpenRequest") || !GET(send, "WinHttpSendRequest") || !GET(recv, "WinHttpReceiveResponse") ||
        !GET(head, "WinHttpQueryHeaders") || !GET(read, "WinHttpReadData") || !GET(shut, "WinHttpCloseHandle"))
        return -1;
#undef GET
    int32_t n = -1;
    H s = open((const W *)u"SuperSWOS", 4 /* the proxy Windows is set to (8.1 and later) */, NULL, NULL, 0), c = NULL, r = NULL;
    if (!s)
        s = open((const W *)u"SuperSWOS", 0, NULL, NULL, 0);
    if (s) {
        times(s, 8000, 8000, 8000, 8000);
        c = conn(s, (const W *)u"" HOST, 443, 0);
    }
    if (c)
        r = req(c, (const W *)u"GET", (const W *)u"" UPDATE_PATH, NULL, NULL, NULL, 0x00800000u /* https */);
    if (r && send(r, NULL, 0, NULL, 0, 0, 0) && recv(r, NULL)) {
        D code = 0, len = sizeof code, got = 0;
        if (head(r, 19u | 0x20000000u /* the status, a number */, NULL, &code, &len, NULL) && code == 200)
            for (n = 0; n < max && read(r, out + n, (D)(max - n), &got) && got; )
                n += (int32_t)got;
    }
    if (r) shut(r);
    if (c) shut(c);
    if (s) shut(s);
    return n;
}
#elif defined(SWOS_ANDROID_BUILD)
#include <jni.h>
static int32_t fetch(char *out, int32_t max)    /* (OpenSWOSActivity.fetchSmall) */
{
    int32_t n = -1;
    JNIEnv *env = (JNIEnv *)SDL_AndroidGetJNIEnv();
    jobject act = env ? (jobject)SDL_AndroidGetActivity() : NULL;
    if (!act)
        return -1;
    jclass cls = (*env)->GetObjectClass(env, act);
    jmethodID m = (*env)->GetStaticMethodID(env, cls, "fetchSmall", "(Ljava/lang/String;)Ljava/lang/String;");
    jstring url = m ? (*env)->NewStringUTF(env, "https://" HOST UPDATE_PATH) : NULL;
    jstring js = url ? (jstring)(*env)->CallStaticObjectMethod(env, cls, m, url) : NULL;
    if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
        js = NULL;
    }
    const char *c = js ? (*env)->GetStringUTFChars(env, js, NULL) : NULL;
    if (c) {
        n = (int32_t)SDL_min(strlen(c), (size_t)max);
        memcpy(out, c, (size_t)n);
        (*env)->ReleaseStringUTFChars(env, js, c);
    }
    if (js) (*env)->DeleteLocalRef(env, js);
    if (url) (*env)->DeleteLocalRef(env, url);
    (*env)->DeleteLocalRef(env, cls);
    (*env)->DeleteLocalRef(env, act);
    return n;
}
#elif (defined(__linux__) || defined(__APPLE__)) && !defined(SWOS_IOS_BUILD) && !defined(SWOS_WASM_BUILD) && !defined(SWOS_SWITCH_BUILD)
#ifdef __APPLE__
#include <TargetConditionals.h>
#endif
#if defined(__APPLE__) && TARGET_OS_IPHONE
static int32_t fetch(char *out, int32_t max) { (void)out; (void)max; return -1; }
#else
static int32_t fetch(char *out, int32_t max)    /* (the system's curl: every Mac and Steam Deck has it; without it, nothing) */
{
    FILE *f = popen("env -u LD_LIBRARY_PATH -u LD_PRELOAD curl -fsS --proto =https -m 10 --max-filesize 4096 "
                    "https://" HOST UPDATE_PATH " 2>/dev/null </dev/null", "r");
    if (!f)
        return -1;
    const int32_t n = (int32_t)fread(out, 1, (size_t)max, f);
    char rest[256];
    while (fread(rest, 1, sizeof rest, f) > 0)
        ;
    return pclose(f) == 0 ? n : -1;
}
#endif
#else
static int32_t fetch(char *out, int32_t max) { (void)out; (void)max; return -1; }
#endif

/* ---- what it says ---- */

/* "1.10.2" into three numbers; 0 when it is anything else. */
static int32_t version_of(const char *t, int32_t v[3])
{
    v[0] = v[1] = v[2] = 0;
    for (int32_t i = 0; i < 3; i++) {
        int32_t digits = 0;
        for (; *t >= '0' && *t <= '9'; t++)
            if (++digits > 3)
                return 0;
            else
                v[i] = v[i] * 10 + *t - '0';
        if (!digits)
            return 0;
        if (!*t)
            return 1;
        if (*t++ != '.')
            return 0;
    }
    return 0;
}

static int32_t newer(const char *a, const char *than)
{
    int32_t x[3], y[3];
    char own[16];
    size_t n = strcspn(than, " ");              /* ("1.3 test 4": a test comes before its own version) */
    if (n >= sizeof own)
        return 0;
    memcpy(own, than, n);
    own[n] = 0;
    if (!version_of(a, x) || !version_of(own, y))
        return 0;
    for (int32_t i = 0; i < 3; i++)
        if (x[i] != y[i])
            return x[i] > y[i];
    return than[n] != 0;
}

/* https://<name>.itch.io/<page>, small letters, digits, - and _ only. */
static int32_t page_ok(const char *u)
{
    static const char kHead[] = "https://", kSite[] = ".itch.io/";
    if (strncmp(u, kHead, sizeof kHead - 1))
        return 0;
    const char *name = u + sizeof kHead - 1, *site = strstr(name, kSite);
    if (!site || site == name)
        return 0;
    for (const char *p = name; p < site; p++)
        if (!((*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || *p == '-'))
            return 0;
    const char *page = site + sizeof kSite - 1;
    for (const char *p = page; *p; p++)
        if (!((*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || *p == '-' || *p == '_'))
            return 0;
    return *page != 0;
}

static void line_of(const char *text, int32_t which, char *out, size_t cap)     /* (spaces round it off; too long: none) */
{
    out[0] = 0;
    for (; which > 0; which--) {
        text = strchr(text, '\n');
        if (!text++)
            return;
    }
    while (*text == ' ' || *text == '\t')
        text++;
    size_t n = strcspn(text, "\r\n");
    while (n && (text[n - 1] == ' ' || text[n - 1] == '\t'))
        n--;
    if (n < cap) {
        memcpy(out, text, n);
        out[n] = 0;
    }
}

static int ask(void *unused)
{
    (void)unused;
    char text[ANSWER + 1], version[sizeof s_version], page[sizeof s_page];
    const char *test = getenv("SWOS_UPDATE_TEST");      /* (what the file would say, for a test) */
    int32_t n = -1;
    if (test)
        n = snprintf(text, sizeof text, "%s", test);
    else
        n = fetch(text, ANSWER);
    if (n < 0 || n > ANSWER) {
        fprintf(stderr, "[update] no answer\n");
        return 0;
    }
    text[n] = 0;
    const char *t = strncmp(text, "\xEF\xBB\xBF", 3) ? text : text + 3;     /* (as Notepad may save it) */
    line_of(t, 0, version, sizeof version);
    line_of(t, 1, page, sizeof page);
    const int32_t yes = newer(version, PROJECT_SHOWN_VERSION);
    int32_t v[3];
    fprintf(stderr, "[update] newest %s, this is %s%s\n", version_of(version, v) ? version : "not understood",
            PROJECT_SHOWN_VERSION, yes ? ": the main menu says so" : "");
    if (yes) {
        snprintf(s_version, sizeof s_version, "%s", version);
        snprintf(s_page, sizeof s_page, "%s", page_ok(page) ? page : PAGE_ELSE);
        SDL_AtomicSet(&s_news, 1);
    }
    return 0;
}

static int32_t wanted(void)
{
    return Mods_IsOn("superswos") && !Mods_IsRig() && ModApi_SettingInt("superswos", "updates", 1);
}

void UpdateNotice_Start(void)
{
    static int32_t asked;
    if (asked || !wanted())
        return;
    asked = 1;
    SDL_Thread *t = SDL_CreateThread(ask, "update notice", NULL);
    if (t)
        SDL_DetachThread(t);
}

/* ---- the row ---- */

static void chosen(void)
{
    extern void CommonMenuExit(void);
    static const char *const kButtons[] = { "OPEN ITS PAGE", "NOT NOW" };
    char text[400];
    snprintf(text, sizeof text, "SuperSWOS %s is out. You are playing %s.|"
             "Its page opens in your web browser. Download it, close the game, and install it as you did this one: "
             "your saves and settings stay.|This notice can be turned off in OPTIONS, MENUS.",
             s_version, PROJECT_SHOWN_VERSION);
    if (MenuDialog_Show("New version", text, kButtons, 2, 0) == 0)
        Platform_OpenUrl(s_page);
    CommonMenuExit();
}

void UpdateNotice_Row(void)
{
#ifndef SWOS_NETPLAY
    static char label[40];
    MenuEntry *e = &_menuEntries[ROW];
    if (!SDL_AtomicGet(&s_news) || !wanted()) {
        e->isInvisible = 1;
        return;
    }
    snprintf(label, sizeof label, "VERSION %s IS OUT", s_version);
    e->fg = (uintptr_t)label;
    e->onSelect = (MenuEntryFn)(void (*)(void))chosen;
    e->isInvisible = 0;
#endif
}

void UpdateNotice_Frame(void)
{
    static int32_t shown;
    if (shown || !SDL_AtomicGet(&s_news) || !Menu_IsMainMenu())
        return;
    shown = 1;
    UpdateNotice_Row();
}
#else
void UpdateNotice_Start(void) {}
void UpdateNotice_Row(void) {}
void UpdateNotice_Frame(void) {}
#endif
