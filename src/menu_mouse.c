/*
 * menu_mouse.c -- the mouse in the menus (SDL builds).
 *
 * Moving the mouse over an entry selects it (only when the mouse moves, so the keyboard and the
 * pads keep the selection otherwise); a left click fires the entry under it, as player 1's fire
 * does; a right click fires the screen's EXIT (its menus back out through that: ESC does nothing
 * in them); the wheel steps up and down, as the arrow keys do. The cursor
 * shows when the mouse moves in a menu and goes after a few seconds still, and in a match.
 *
 * Nothing of it is match state: it runs in MenuProc (menu_system.c), after the controls are
 * read and before the selected entry is dispatched -- where the career autopilot works too --
 * and a match frame only hides the cursor and forgets the clicks (MenuMouse_InMatch).
 * Phones and handhelds: their touches make no mouse events (mobile.c), and a mouse that never
 * moves never selects anything.
 */
#include "living_career.h"
#include <SDL.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "menu_system.h"

#include <string.h>
#include <ctype.h>

#define MOUSE_IDLE_MS   3000u       /* the cursor goes after this long still */
#ifdef SWOS_MOBILE_BUILD
#define MOUSE_STALE_MS  700u        /* (a slow phone's menu frames are far apart) */
#else
#define MOUSE_STALE_MS  250u        /* a click older than this (made outside a menu) is dropped */
#endif

extern volatile uint16_t _shortFire, _fire;
extern uint8_t  _pl1Fire;
extern int16_t  _menuControlsDirection, _menuControlsDirection2;
extern int      _menu_draw_x_offset;
extern uint8_t  _currentMenu[];           /* (the menu itself: menu_system.c) */

extern int  Platform_MouseToPicture(int wx, int wy, int *x, int *y);   /* platform_sdl.c */
extern void Platform_ShowMouseCursor(int on);
extern const char *tr(const char *symbol);                             /* translations.c */

static volatile int32_t s_left, s_right, s_wheel;     /* since the last menu frame */
static Uint32 s_eventAt;                              /* when the last of them came */
static int    s_lastX = -1, s_lastY = -1;             /* the picture's pixel the mouse was on */
static Uint32 s_movedAt;
static Uint32 s_lastFrame;

#ifdef SWOS_MOBILE_BUILD
/* SuperSWOS: a finger's tap in a menu is a click where it landed (touch_controls.c finds the taps). The place stays the
 * pointer's until a real mouse moves. */
static int s_tapped, s_tapX, s_tapY, s_mouseX, s_mouseY;

/* EDIT TACTICS: its pitch is played with the stick and FIRE. */
static int32_t MenuMouse_InTactics(void)
{
    extern void EditTacticsInit(void);
    return (uintptr_t)((const Menu *)_currentMenu)->onInit == (uintptr_t)EditTacticsInit;
}

/* The stick and FIRE are wanted: a match (not its pause menu or its REPLAY / EXIT boxes), and EDIT TACTICS. */
int32_t MenuMouse_StickWanted(void)
{
    extern int32_t GameLoop_Active(void), MenuMouse_InMenu(void);
    return GameLoop_Active() ? !MenuMouse_InMenu() : MenuMouse_InTactics();
}

int32_t MenuMouse_InMenu(void)
{
    return s_lastFrame != 0 && SDL_GetTicks() - s_lastFrame <= MOUSE_STALE_MS && !MenuMouse_InTactics();
}

void MenuMouse_Tap(int32_t wx, int32_t wy)
{
    s_tapped = 1;
    s_tapX = wx;
    s_tapY = wy;
    SDL_GetMouseState(&s_mouseX, &s_mouseY);
    s_left++;
    s_eventAt = SDL_GetTicks();
}

static void pointer_at(int *wx, int *wy)
{
    SDL_GetMouseState(wx, wy);
    if (s_tapped && *wx == s_mouseX && *wy == s_mouseY) {
        *wx = s_tapX;
        *wy = s_tapY;
    } else
        s_tapped = 0;
}
#define POINTER_SHOWN (!s_tapped)
#else
#define pointer_at SDL_GetMouseState
#define POINTER_SHOWN 1
#endif

/* From the event pump (platform_sdl.c), on the main thread: kept for the next menu frame. */
void MenuMouse_Event(const SDL_Event *e)
{
    if (e->type == SDL_MOUSEBUTTONDOWN && e->button.which != SDL_TOUCH_MOUSEID) {
        if (e->button.button == SDL_BUTTON_LEFT)
            s_left++;
        else if (e->button.button == SDL_BUTTON_RIGHT)
            s_right++;
        s_eventAt = SDL_GetTicks();
    } else if (e->type == SDL_MOUSEWHEEL && e->wheel.which != SDL_TOUCH_MOUSEID) {
        s_wheel += e->wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -e->wheel.y : e->wheel.y;
        s_eventAt = SDL_GetTicks();
    }
}

/* The entry under the picture's pixel x, y: one that can be selected (visible, enabled, with
 * something to do), the smallest when two overlap. -1 for none. */
static int32_t entry_at(int x, int y)
{
    const Menu *menu = (const Menu *)_currentMenu;
    int32_t best = -1;
    uint32_t bestArea = 0xFFFFFFFFu;
    x -= _menu_draw_x_offset;
    for (uint16_t i = 0; i < menu->numEntries; i++) {
        const MenuEntry *e = CalcMenuEntryAddress(i);
        if (e->isInvisible || e->isDisabled || !e->onSelect)
            continue;
        if (x < (int)e->x || x >= (int)e->x + (int)e->dwWidth || y < (int)e->y || y >= (int)e->y + (int)e->dwHeight)
            continue;
        const uint32_t area = (uint32_t)e->dwWidth * e->dwHeight;
        if (area < bestArea) {
            bestArea = area;
            best = i;
        }
    }
    return best;
}

/* `t` (spaces round it aside) is `word`, any case. */
static int32_t label_is(const char *t, const char *word)
{
    size_t n, w = strlen(word);
    while (*t == ' ')
        t++;
    n = strlen(t);
    while (n && t[n - 1] == ' ')
        n--;
    if (n != w)
        return 0;
    for (size_t k = 0; k < n; k++)
        if (toupper((unsigned char)t[k]) != toupper((unsigned char)word[k]))
            return 0;
    return 1;
}

/* The screen's way back: an entry labelled EXIT or ABORT (the menus' two: 49 and 4 screens),
 * in English or the language on screen. The menus back out through it; ESC does nothing in
 * them. -1 for none. */
static int32_t exit_entry(void)
{
    static const char *const kBack[] = { "_aExit", "_aAbort" };
    static const char *const kBackEn[] = { "EXIT", "ABORT" };
    const Menu *menu = (const Menu *)_currentMenu;
    for (uint16_t i = 0; i < menu->numEntries; i++) {
        const MenuEntry *e = CalcMenuEntryAddress(i);
        const char *t = (const char *)e->fg;
        if (e->isInvisible || e->isDisabled || !e->onSelect || e->content != ENTRY_STRING || !t)
            continue;
        for (int k = 0; k < 2; k++) {
            const char *local = tr(kBack[k]);
            if (label_is(t, kBackEn[k]) || (local && label_is(t, local)))
                return i;
        }
    }
    return -1;
}

static void select_entry(int32_t i)
{
    Menu *menu = (Menu *)_currentMenu;
    MenuEntry *old = menu->selectedEntry;
    MenuEntry *e = CalcMenuEntryAddress((uint16_t)i);
    if (old == e)
        return;
    SetCurrentEntry((uint16_t)i);
    /* As the arrow keys move it (menu_system.c): the entry left is drawn again, which takes its
     * highlight away -- the whole menu for one with no background (its cursor a frame around
     * it), else the entry itself. */
    if (old) {
        if (old->background == NO_BACKGROUND)
            DrawMenu();
        else
            CallDrawMenuItem(old);
    }
}

/* SWOS_MOUSE_TEST=1 (with SWOS_SKIP_INTRO, SWOS_HARNESS_TURBO): at the main menu, the mouse is
 * moved over OPTIONS (it must be selected), clicks PRESET COMPETITION (its screen must open) and
 * right-clicks (its EXIT: the main menu again) -- through the same hit test and firing as a mouse, the
 * window's own point aside. Logs each step, PASS or FAIL, and quits. */
static int32_t exit_entry(void);
static int32_t s_test = -1, s_testStep, s_testWait;
static int32_t s_testX = -1, s_testY = -1, s_testLeft, s_testRight;
static uint8_t s_testMain[2];                   /* (which screen: the main menu's first bytes) */

static int32_t entry_with(void (*fn)(void), int *cx, int *cy)
{
    const Menu *menu = (const Menu *)_currentMenu;
    for (uint16_t i = 0; i < menu->numEntries; i++) {
        const MenuEntry *e = CalcMenuEntryAddress(i);
        if ((void (*)(void))(uintptr_t)e->onSelect == fn && !e->isInvisible) {
            *cx = _menu_draw_x_offset + e->x + e->dwWidth / 2;
            *cy = e->y + e->dwHeight / 2;
            return i;
        }
    }
    return -1;
}

static void test_step(void)
{
    extern void OptionsMenuSelected(void), PresetCompetitionMenu(void);
    extern int32_t Menu_IsMainMenu(void);
    const Menu *menu = (const Menu *)_currentMenu;
    int cx, cy;
    int32_t i;
    if (s_testWait > 0) {
        s_testWait--;
        return;
    }
    switch (s_testStep) {
    case 0:                                     /* the main menu up: over OPTIONS */
        if (!Menu_IsMainMenu())
            return;
        if ((i = entry_with(OptionsMenuSelected, &cx, &cy)) < 0) {
            fprintf(stdout, "MOUSE TEST FAIL: no OPTIONS entry\n");
            exit(1);
        }
        s_testX = cx; s_testY = cy;
        s_testStep = 1; s_testWait = 3;
        return;
    case 1:
        i = entry_with(OptionsMenuSelected, &cx, &cy);
        fprintf(stdout, "MOUSE TEST: hover over OPTIONS (%d,%d): %s\n", cx, cy,
                menu->selectedEntry == CalcMenuEntryAddress((uint16_t)i) ? "selected" : "NOT selected");
        if (menu->selectedEntry != CalcMenuEntryAddress((uint16_t)i))
            exit(1);
        {   /* on to another: it is selected (and OPTIONS drawn again, its highlight gone) */
            extern void EditTacticsMenu(void);
            if (entry_with(EditTacticsMenu, &cx, &cy) >= 0) {
                s_testX = cx; s_testY = cy;
                s_testStep = 10; s_testWait = 3;
                return;
            }
        }
        /* fall through */
    case 10:
        if (s_testStep == 10) {
            extern void EditTacticsMenu(void);
            i = entry_with(EditTacticsMenu, &cx, &cy);
            fprintf(stdout, "MOUSE TEST: then over EDIT TACTICS: %s\n",
                    menu->selectedEntry == CalcMenuEntryAddress((uint16_t)i) ? "selected" : "NOT selected");
            if (menu->selectedEntry != CalcMenuEntryAddress((uint16_t)i))
                exit(1);
        }
        if ((i = entry_with(PresetCompetitionMenu, &cx, &cy)) < 0) {
            fprintf(stdout, "MOUSE TEST FAIL: no PRESET COMPETITION entry\n");
            exit(1);
        }
        s_testX = cx; s_testY = cy; s_testLeft = 1;
        s_testStep = 2; s_testWait = 20;
        return;
    case 2:
        fprintf(stdout, "MOUSE TEST: click on PRESET COMPETITION: %s\n",
                !Menu_IsMainMenu() ? "its screen opened" : "NOTHING opened");
        if (Menu_IsMainMenu())
            exit(1);
        s_testRight = 1;
        s_testStep = 3; s_testWait = 20;
        return;
    case 3:
        fprintf(stdout, "MOUSE TEST: right click: %s\n", Menu_IsMainMenu() ? "back on the main menu" : "NOT back");
        fprintf(stdout, "MOUSE TEST %s\n", Menu_IsMainMenu() ? "PASS" : "FAIL");
        exit(Menu_IsMainMenu() ? 0 : 1);
    }
}

/* Back Button: the screen's EXIT, else its ABORT, fired. Where that would throw something away -- an ABORT, a competition or a
 * career left, job offers let go -- the cursor only goes to it, and fire says so. A screen with one thing to do has it done. */
void MenuMouse_Back(void)
{
    extern void SquadOnSelect11(void), ReturnFromViewOpponent(void), ContestMenuInit(void), JobOffersExit(void);
    extern int32_t LivingCareer_Fixtures(void);     /* (the calendar's page: the main screen's menu, left as any other) */
    extern int32_t ShirtEdit_Lit(void);
    const Menu *menu = (const Menu *)_currentMenu;
    const MenuEntry *cur = menu->selectedEntry;
    const uintptr_t fn = cur ? (uintptr_t)cur->onSelect : 0;
    const int32_t waits = cur && cur->dwWidth == 0 && cur->dwHeight == 0 && !cur->isDisabled &&
                          (fn == (uintptr_t)SquadOnSelect11 || fn == (uintptr_t)ReturnFromViewOpponent);
    if (!waits && !ShirtEdit_Lit()) {
        int32_t to = exit_entry(), only = -1, n = 0, careful = 0;
        if (to >= 0) {
            for (int32_t i = 0; i < menu->numEntries; i++) {    /* (its EXIT before its ABORT) */
                const MenuEntry *e = CalcMenuEntryAddress((uint16_t)i);
                if (!e->isInvisible && !e->isDisabled && e->onSelect && e->content == ENTRY_STRING && e->fg && label_is((const char *)e->fg, "EXIT")) {
                    to = i;
                    break;
                }
            }
            const MenuEntry *e = CalcMenuEntryAddress((uint16_t)to);
            const char *local = tr("_aAbort"), *t = (const char *)e->fg;
            careful = label_is(t, "ABORT") || (local && label_is(t, local)) || ((uintptr_t)menu->onInit == (uintptr_t)ContestMenuInit && !LivingCareer_Fixtures()) ||
                      (uintptr_t)e->onSelect == (uintptr_t)JobOffersExit;
        } else {
            for (int32_t i = 0; i < menu->numEntries; i++) {
                const MenuEntry *e = CalcMenuEntryAddress((uint16_t)i);
                const char *t = (const char *)e->fg, *local = tr("_aContinue");
                if (e->isInvisible || e->isDisabled || !e->onSelect)
                    continue;
                only = i;
                n++;
                if (e->content == ENTRY_STRING && t && (label_is(t, "CONTINUE") || (local && label_is(t, local))))
                    to = i;                     /* (a page read: CLUB BUSINESS's way back) */
            }
            to = to < 0 && n == 1 ? only : to;
        }
        if (to < 0)
            return;
        select_entry(to);
        if (careful)
            return;
    }
    _shortFire = 1;
    _fire = 1;
    _pl1Fire = 1;
}

/* A menu frame, after its controls were read. */
void MenuMouse_Frame(void)
{
    const Uint32 now = SDL_GetTicks();
    int32_t left = s_left, right = s_right, wheel = s_wheel;
    int wx, wy, x = -1, y = -1;

    s_left = s_right = s_wheel = 0;
    /* (clicks made while no menu was up -- a match, a loading screen -- are not this menu's) */
    if (now - s_lastFrame > MOUSE_STALE_MS || now - s_eventAt > MOUSE_STALE_MS)
        left = right = wheel = 0;
    s_lastFrame = now;

    if (s_test < 0)
        s_test = getenv("SWOS_MOUSE_TEST") != NULL;
    int onPicture;
    if (s_test) {
        test_step();
        x = s_testX; y = s_testY;
        onPicture = x >= 0;
        left = s_testLeft; right = s_testRight;
        s_testLeft = s_testRight = 0;
    } else {
        pointer_at(&wx, &wy);
        onPicture = Platform_MouseToPicture(wx, wy, &x, &y) == 0;
    }
    const int moved = onPicture && (x != s_lastX || y != s_lastY) && (s_lastX >= 0 || s_test);
    if (onPicture) {
        s_lastX = x;
        s_lastY = y;
    }
    if (moved || left || right || wheel)
        s_movedAt = now;
    Platform_ShowMouseCursor(POINTER_SHOWN && s_movedAt != 0 && now - s_movedAt < MOUSE_IDLE_MS);

    /* A view waiting for fire on an entry with no size, whose fire returns -- the squad's GOALS/CLUBS
     * view (SelectGoals selects entry 11, 0x0) and PLAY MATCH's view of the opponent (entry 11,
     * ReturnFromViewOpponent): the joystick cannot leave it, so the mouse keeps it selected and a
     * click, left or right, is that fire. Hovering used to move the selection to GOALS/CLUBS or EXIT
     * and a click there never returned (the owner, 2026-12-02). */
    {
        extern void SquadOnSelect11(void);
        extern void ReturnFromViewOpponent(void);
        const Menu *menu = (const Menu *)_currentMenu;
        const MenuEntry *cur = menu->selectedEntry;
        const uintptr_t fn = cur ? (uintptr_t)cur->onSelect : 0;
        if (cur && cur->dwWidth == 0 && cur->dwHeight == 0 && !cur->isDisabled &&
            (fn == (uintptr_t)SquadOnSelect11 || fn == (uintptr_t)ReturnFromViewOpponent)) {
            if ((left && onPicture) || right) {
                _shortFire = 1;
                _fire = 1;
                _pl1Fire = 1;
            }
            if (wheel) {
                _menuControlsDirection = wheel > 0 ? 0 : 4;
                _menuControlsDirection2 = _menuControlsDirection;
            }
            return;
        }
    }

    if (moved) {
        const int32_t i = entry_at(x, y);
        if (i >= 0)
            select_entry(i);
    }
    if (left && onPicture && LivingCareer_Click(x - _menu_draw_x_offset, y))
        return;                     /* (a player's head on a squad screen: his card) */
    if (left && onPicture) {
        const int32_t i = entry_at(x, y);
        extern int32_t EditTeams_KitClick(int32_t ordinal, int32_t x);
        if (i >= 0 && EditTeams_KitClick(i, x - _menu_draw_x_offset))
            select_entry(i);
        else if (i >= 0) {
            select_entry(i);
            _shortFire = 1;     /* the press */
            _fire = 1;
            _pl1Fire = 1;       /* (player 1's: some handlers go on only for a player's fire) */
        }
    }
    if (right) {                    /* back: the screen's EXIT, fired as a click on it */
        const int32_t i = exit_entry();
        if (i >= 0) {
            select_entry(i);
            _shortFire = 1;
            _fire = 1;
            _pl1Fire = 1;
        }
    }
    if (wheel) {
        _menuControlsDirection = wheel > 0 ? 0 : 4;     /* up / down, as the arrow keys */
        _menuControlsDirection2 = _menuControlsDirection;
    }
}

/* A left click since the last call (or the last menu frame), taken: the intro's pictures skip on
 * it as on fire (src/loader_intro.c) -- and, taken, it does not press a button of the first menu
 * too. 1 when there was one. Any button counts; a touch is not a click here. */
int32_t MenuMouse_TakeClick(void)
{
    const int32_t any = s_left > 0 || s_right > 0;
    if (any)
        s_left = s_right = s_wheel = 0;
    return any;
}

/* Where along a bar from `x`, `w` wide, the mouse is: 0..100 in tens (the pause menu's volume). */
int32_t MenuMouse_BarAt(int32_t x, int32_t w)
{
    const int32_t at = (s_lastX - _menu_draw_x_offset - x) * 10 / w + 1;
    return at < 0 ? 0 : at > 10 ? 100 : at * 10;
}

/* A frame of a screen that draws its own boxes and reads its own controls (REPLAY / EXIT after a
 * match, src/replay_menu.c): the cursor as in a menu; the box (x, y, w, h in the menu's pixels) the
 * mouse moved onto or was clicked on, -1 for none; *clicked 1 for a left click on it. */
int32_t MenuMouse_Boxes(const int16_t (*box)[4], int32_t count, int32_t *clicked)
{
    const Uint32 now = SDL_GetTicks();
    int32_t left = s_left;
    int wx, wy, x = -1, y = -1, hit = -1;

    s_left = s_right = s_wheel = 0;
    if (now - s_lastFrame > MOUSE_STALE_MS || now - s_eventAt > MOUSE_STALE_MS)
        left = 0;                   /* (a click made in the match is not this screen's) */
    s_lastFrame = now;
    pointer_at(&wx, &wy);
    const int onPicture = Platform_MouseToPicture(wx, wy, &x, &y) == 0;
    const int moved = onPicture && (x != s_lastX || y != s_lastY) && s_lastX >= 0;
    if (onPicture) {
        s_lastX = x;
        s_lastY = y;
    }
    if (moved || left)
        s_movedAt = now;
    Platform_ShowMouseCursor(POINTER_SHOWN && s_movedAt != 0 && now - s_movedAt < MOUSE_IDLE_MS);
    *clicked = 0;
    if (!onPicture || (!moved && !left))
        return -1;
    x -= _menu_draw_x_offset;
    for (int32_t i = 0; i < count; i++)
        if (x >= box[i][0] && x < box[i][0] + box[i][2] && y >= box[i][1] && y < box[i][1] + box[i][3])
            hit = i;
    *clicked = hit >= 0 && left;
    return hit;
}

/* A match frame: no cursor over the pitch, and no click kept for the next menu. */
void MenuMouse_InMatch(void)
{
    s_left = s_right = s_wheel = 0;
    s_movedAt = 0;
#ifdef SWOS_MOBILE_BUILD
    s_lastFrame = 0;                /* (the match's controls again, at once) */
#endif
    Platform_ShowMouseCursor(0);
}
