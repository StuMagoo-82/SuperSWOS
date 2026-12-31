/* uniform_menu.c -- the UNIFORM screen: the kit each side wears for the next match.
 * SDL only. docs/UNIFORM.md.
 *
 * The screen is SWOS 2020's (swos-2020/src/menus/selectUniform.mnu, handlers in
 * game.cpp), run from JSON like its online menus (docs/MENUS.md section 10); the
 * UNIFORM button on the PLAY MATCH screen opens it. What it does with the result is
 * OpenSWOS's own:
 *
 *   - A CHOICE IS KEPT BESIDE THE TEAM, never written into it. SWOS 2020 wrote the kit
 *     into the team's file, which in a career is the team the save keeps. Here a choice
 *     lasts one match: SetupPlayers forgets it, kick-off dresses the side from it
 *     (Uniform_Kits, called by InitializeInGameTeamsAndStartGame).
 *
 *   - A CHOSEN KIT IS WORN, AS IN SWOS 2020 (g_CustomUniform; ReportBot 0028, since
 *     2026-10-07). When either side chose, and in every live online match, both sides
 *     wear their first kit and SWOS's rule for kits that are too alike is not asked
 *     (SetInGameTeamsFirstKits). A chosen kit replaces both of that side's kits, so
 *     "first" is the choice, and online that needs nothing sent but the team. Until
 *     then the rule still decided, which overruled choices that were fine. A match
 *     where nobody chose is dressed by the rule as it always was.
 *
 *   - THE SCREEN SHOWS WHAT WILL BE WORN. A side nobody has touched is drawn in the kit
 *     that rule would give it against the other side as it stands, so opening the
 *     screen and leaving changes nothing, and the help line says so when the rule will
 *     overrule a choice.
 *
 * The drawings are kit_art.c's, in the Amiga's art or the Jaguar's ([graphics] kit_art);
 * the Jaguar's are taller, so the screen is laid out for the art in use. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "menu_look.h"
#include "kit_variants.h"
#include "uniform.h"
#include "kit_art.h"
#include "hd_art.h"
#include "hd_menus.h"
#include "kit_parts.h"
#include "kit_patterns.h"
#include "mod_api.h"
#include "display.h"
#include "menu_load_json.h"
#include "menu_symbols.h"
#include "menu_system.h"
#include "swos2020_menus.h"
#include "team_colors.h"

extern TeamGame  _topTeamInGame, _bottomTeamInGame;
extern uint16_t  _kTeamColorsTable[KIT_COLOURS];
extern uint16_t  _controlMask;
extern uint8_t   _currentMenu[];
extern void      SetExitMenuFlag(void);
extern void      SetInGameTeamsPrimaryColors(TeamFile *team1File, TeamFile *team2File);
extern void      SetInGameTeamsFirstKits(TeamFile *team1File, TeamFile *team2File);
extern uint8_t   _teamKitsSimilarity[4];

enum {
    kLeft, kRight, kSides,
    kSideEntries = SelectUniformMenu_RightShirtType0 - SelectUniformMenu_LeftShirtType0,
    kFireCombos = 0x3C1,        /* fire, and fire with each direction (MenuProc) */
    kFireLeft = 0x41, kFireRight = 0x81, kFireUp = 0x101, kFireDown = 0x201,
    kBoxColour = 7,             /* grey: what the kit drawings sit on */
    kPickedColour = 14,         /* green: the shirt type in use */
};

/* ---- the choices: one per team of the match being set up ---- */

static struct Choice {
    const TeamFile *team;
    KitLook         look;
    int32_t         chosen;
    int32_t         edited;         /* (more than the team's other kit put on) */
} s_choice[kSides];

/* ---- SuperSWOS: the career club keeps its kits -------------------------------------------------
 *
 * A change to the manager's own club is a change of its first or its second kit, whichever was being looked at, for the
 * rest of his career there (the mod New Kits, its setting "keep"). It is worn as chosen in the match at hand, as any
 * choice; after it the game's rule picks between the club's two kits as ever. The club's record takes it, and it is
 * kept here too with what the club wore before: a save's load dresses its teams (NewKits_Dress), and RESET gives the
 * old kits back. Another club's kit (the opponent's) is still for one match. */
extern TeamFileEx _careerTeam;
extern uint16_t   _selTeamNumber, _gameType;
extern int32_t    Mods_IsOn(const char *id);
extern int32_t    ModApi_SettingInt(const char *slug, const char *key, int32_t fallback);
static struct { int32_t set; uint16_t team; KitLook kit[2], was[2]; } s_own;

void Uniform_OwnForget(void) { memset(&s_own, 0, sizeof s_own); }

static int32_t own_here(void) { return s_own.set && _gameType == 4 && s_own.team == _selTeamNumber; }

void Uniform_OwnApply(void)
{
    if (!own_here())
        return;
    KitArt_ToTeam(&s_own.kit[0], 0, &_careerTeam.team);
    KitArt_ToTeam(&s_own.kit[1], 1, &_careerTeam.team);
}

/* For the save: the team, its two kits and the two it had; 0: nothing changed. */
int32_t Uniform_OwnGet(uint8_t out[UNIFORM_OWN_BYTES])
{
    int32_t n = 0;
    if (!s_own.set)
        return 0;
    out[n++] = (uint8_t)(s_own.team >> 8);
    out[n++] = (uint8_t)s_own.team;
    for (int32_t i = 0; i < 4; i++) {
        const KitLook *k = i < 2 ? &s_own.kit[i] : &s_own.was[i - 2];
        out[n++] = k->type; out[n++] = k->stripes; out[n++] = k->basic; out[n++] = k->shorts; out[n++] = k->socks;
    }
    return n;
}

void Uniform_OwnSet(const uint8_t in[UNIFORM_OWN_BYTES])
{
    TeamFile t;
    int32_t n = 2;
    memset(&s_own, 0, sizeof s_own);
    memset(&t, 0, sizeof t);
    s_own.team = (uint16_t)(in[0] << 8 | in[1]);
    for (int32_t i = 0; i < 4; i++) {
        KitLook k = { 0 };
        k.type = in[n++]; k.stripes = in[n++]; k.basic = in[n++]; k.shorts = in[n++]; k.socks = in[n++];
        KitArt_ToTeam(&k, 0, &t);
        KitArt_FromTeam(&t, 0, i < 2 ? &s_own.kit[i] : &s_own.was[i - 2]);     /* (every value in its range) */
    }
    s_own.set = 1;
}

int32_t Uniform_OwnPartsGet(uint8_t out[UNIFORM_OWN_PARTS])
{
    int32_t any = 0;
    for (int32_t i = 0; i < 4; i++) {
        const KitParts *p = i < 2 ? &s_own.kit[i].parts : &s_own.was[i - 2].parts;
        any |= KitParts_Any(p);
        out[i * 4] = p->shorts; out[i * 4 + 1] = p->shorts2; out[i * 4 + 2] = p->socks; out[i * 4 + 3] = p->socks2;
    }
    return s_own.set && any;
}

void Uniform_OwnPartsSet(const uint8_t in[UNIFORM_OWN_PARTS])
{
    for (int32_t i = 0; i < 4; i++) {
        KitParts *p = i < 2 ? &s_own.kit[i].parts : &s_own.was[i - 2].parts;
        *p = (KitParts){ in[i * 4], in[i * 4 + 1], in[i * 4 + 2], in[i * 4 + 3] };
        KitParts_Tidy(p);
    }
}

int32_t Uniform_OwnParts(const char *name, const uint8_t key[5], KitParts *out)
{
    if (!own_here() || strncmp((const char *)_careerTeam.team.teamName, name, 17) != 0)
        return 0;
    for (int32_t i = 0; i < 2; i++) {
        const KitLook *k = &s_own.kit[i];
        uint8_t its[KIT_KEY];
        KitParts_Key(k->type, k->stripes, k->basic, k->shorts, k->socks, its);
        if (memcmp(its, key, KIT_KEY) == 0) {
            *out = k->parts;
            return 1;
        }
    }
    return 0;
}

void Uniform_Clear(void)
{
    memset(s_choice, 0, sizeof s_choice);
    Uniform_OwnApply();
}

static struct Choice *choice_of(const TeamFile *team)
{
    int32_t i;
    for (i = 0; i < kSides; i++)
        if (s_choice[i].team == team && s_choice[i].chosen)
            return &s_choice[i];
    return NULL;
}

static void effective(const TeamFile *team, TeamFile *out)
{
    const struct Choice *c = choice_of(team);
    *out = *team;
    if (c) {
        KitArt_ToTeam(&c->look, 0, out);
        KitArt_ToTeam(&c->look, 1, out);
    }
}

int32_t Uniform_Kits(const TeamFile *team1, const TeamFile *team2, TeamFile *kit1, TeamFile *kit2)
{
    int32_t chosen = choice_of(team1) || choice_of(team2);

    KitParts_Match(0, team1, choice_of(team1) ? &choice_of(team1)->look : NULL);
    KitParts_Match(1, team2, choice_of(team2) ? &choice_of(team2)->look : NULL);
    effective(team1, kit1);
    effective(team2, kit2);
    if (chosen)
        fprintf(stderr, "[uniform] kick-off: %.16s %s, %.16s %s; the game changes neither\n",
                (const char *)team1->teamName, choice_of(team1) ? "in a chosen kit" : "in its first kit",
                (const char *)team2->teamName, choice_of(team2) ? "in a chosen kit" : "in its first kit");
    return chosen;
}

void Uniform_Choose(const TeamFile *team, const KitLook *look)
{
    struct Choice *c = choice_of(team);
    int32_t i;

    for (i = 0; i < kSides && !c; i++)
        if (!s_choice[i].chosen)
            c = &s_choice[i];
    if (!c)
        c = &s_choice[0];
    c->team = team;
    c->look = *look;
    c->chosen = 1;
    c->edited = 0;
}

int32_t Uniform_Take(const TeamFile *team, KitLook *out)
{
    struct Choice *c = choice_of(team);
    if (!c)
        return 0;
    *out = c->look;
    c->chosen = 0;
    return 1;
}

/* ---- the screen ---- */

static struct {
    TeamFileEx *team[kSides];
    KitLook     shown[kSides];      /* what each side is drawn in */
    int32_t     editable[kSides];
    int32_t     leftIsTop;
    int32_t     overruled;          /* SWOS's rule will change a chosen kit */
    int32_t     alike;              /* the two kits, kept as chosen, are too alike by that rule */
    int32_t     laidOut;            /* this unpack of the menu has been arranged */
    int32_t     second;             /* the career club's kit being looked at: 1 its second */
    int32_t     tab[kSides];        /* what the designs shown are of: 0 the shirt, 1 the shorts, 2 the socks */
} s_menu;

static int32_t s_online = -1;       /* -1 offline; else whether the other side is known */
static int32_t s_onlineTop;

void UniformMenu_SetOnline(int32_t otherKnown, int32_t localIsTop)
{
    s_online = otherKnown;
    s_onlineTop = localIsTop;
}

static int32_t same_look(const KitLook *a, const KitLook *b)
{
    return a->type == b->type && a->stripes == b->stripes && a->shorts == b->shorts &&
           a->socks == b->socks && (KitPattern_Base(a->type) == SHIRT_ORDINARY || a->basic == b->basic);
}

static uint8_t colour_of(int16_t paletteEntry)
{
    uint8_t c;
    for (c = 0; c < KIT_COLOURS; c++)
        if (_kTeamColorsTable[c] == (uint16_t)paletteEntry)
            return KitColour_FromLegacy(c);
    return 0;
}

/* What a side kicks off in, read back from the in-game team SWOS's rule filled. */
static void worn(const TeamGame *game, const TeamFile *kits, KitLook *out)
{
    KitLook pr, sec;

    const uint8_t *w = TeamColors_Worn(game);  /* (the colours given: purple and maroon are one entry) */
    out->type    = w ? (uint8_t)(KitPattern_Base(w[0]) | KitPattern_Ext(w[0]) << 4) : (uint8_t)(game->prShirtType & 3);
    out->stripes = w ? w[1] : colour_of(game->prShirtCol);
    out->basic   = w ? (out->type != SHIRT_ORDINARY ? w[2] : w[1]) : colour_of(game->prStripesCol);
    out->shorts  = w ? w[3] : colour_of(game->prShortsCol);
    out->socks   = w ? w[4] : colour_of(game->prSocksCol);
    /* A plain shirt has no second colour to read back: keep the kit's own, so that
     * changing the type afterwards starts from the team's colours. */
    KitArt_FromTeam(kits, 0, &pr);
    KitArt_FromTeam(kits, 1, &sec);
    memset(&out->parts, 0, sizeof out->parts);
    if (same_look(out, &pr))       out->basic = pr.basic, out->parts = pr.parts;
    else if (same_look(out, &sec)) out->basic = sec.basic, out->parts = sec.parts;
}

/* Run SWOS's kit rule on the two sides as they stand, and put back what it wrote. */
static void refresh(void)
{
    static TeamGame keepTop, keepBottom;
    TeamFile kit[kSides];
    KitLook  will[kSides];
    int32_t  top = s_menu.leftIsTop ? kLeft : kRight, side;

    s_menu.overruled = 0;
    s_menu.alike = 0;
    if (!s_menu.team[kRight]) {             /* nobody to clash with yet */
        const struct Choice *c = choice_of(&s_menu.team[kLeft]->team);
        if (c) s_menu.shown[kLeft] = c->look;
        else   KitArt_FromTeam(&s_menu.team[kLeft]->team, 0, &s_menu.shown[kLeft]);
        return;
    }
    effective(&s_menu.team[kLeft]->team, &kit[kLeft]);
    effective(&s_menu.team[kRight]->team, &kit[kRight]);
    keepTop = _topTeamInGame;
    keepBottom = _bottomTeamInGame;
    /* As kick-off will: a chosen kit is worn as chosen, and so is every kit of an
     * online match (game_init.c). Then the screen only says when the two are alike. */
    if (s_online >= 0 || choice_of(&s_menu.team[kLeft]->team) || choice_of(&s_menu.team[kRight]->team)) {
        SetInGameTeamsFirstKits(&kit[top], &kit[1 - top]);
        s_menu.alike = _teamKitsSimilarity[0] >= 11;    /* the rule's own measure of "too alike" */
    } else {
        SetInGameTeamsPrimaryColors(&kit[top], &kit[1 - top]);
    }
    worn(&_topTeamInGame, &kit[top], &will[top]);
    worn(&_bottomTeamInGame, &kit[1 - top], &will[1 - top]);
    _topTeamInGame = keepTop;
    _bottomTeamInGame = keepBottom;

    for (side = 0; side < kSides; side++) {
        const struct Choice *c = choice_of(&s_menu.team[side]->team);
        if (c) {
            s_menu.shown[side] = c->look;
            if (!same_look(&c->look, &will[side]))
                s_menu.overruled = 1;
        } else {
            s_menu.shown[side] = will[side];
        }
    }
}

/* The kit `side` (0 left, 1 right) of a match about to start would wear as things stand, as this screen shows it (the
 * line-up's shirts: mod_menus.c). Nothing of the match is changed. */
void Uniform_Shown(TeamFileEx *left, TeamFileEx *right, int32_t leftIsTop, int32_t side, KitLook *out)
{
    uint8_t alike[4];
    const __typeof__(s_menu) keepMenu = s_menu;
    memcpy(alike, _teamKitsSimilarity, sizeof alike);
    memset(&s_menu, 0, sizeof s_menu);
    s_menu.team[kLeft] = left;
    s_menu.team[kRight] = s_online == 0 ? NULL : right;           /* (NULL: nobody to clash with) */
    s_menu.leftIsTop = s_online >= 0 ? s_onlineTop : leftIsTop;
    if (side == kRight && !s_menu.team[kRight] && right)
        KitArt_FromTeam(&right->team, 0, out);
    else {
        refresh();
        *out = s_menu.shown[side && right ? kRight : kLeft];
    }
    s_menu = keepMenu;
    memcpy(_teamKitsSimilarity, alike, sizeof alike);
}

/* A side's kit is being changed: from here on it is that side's choice. */
static KitLook *choose(int32_t side)
{
    const TeamFile *team = &s_menu.team[side]->team;

    if (!choice_of(team))
        Uniform_Choose(team, &s_menu.shown[side]);
    return &choice_of(team)->look;
}

/* The career club's side, whose changes stay. */
static int32_t keeps(int32_t side)
{
    return side >= 0 && s_menu.team[side] == &_careerTeam && s_online < 0 && _gameType == 4 &&
           Mods_IsOn("newkits") && ModApi_SettingInt("newkits", "keep", 1);
}

/* Which of its kits it is shown in (neither, a colour the game's rule gave it: its second, the one for such days). */
static void which_kit(void)
{
    const int32_t side = keeps(kLeft) ? kLeft : keeps(kRight) ? kRight : -1;
    KitLook pr;
    if (side < 0)
        return;
    KitArt_FromTeam(&s_menu.team[side]->team, 0, &pr);
    s_menu.second = !same_look(&s_menu.shown[side], &pr);
}

/* A change made on the screen: the career club's goes into its kit. */
static void keep(int32_t side)
{
    struct Choice *c = choice_of(&s_menu.team[side]->team);
    TeamFile *t = &s_menu.team[side]->team;
    if (c)
        c->edited = 1;
    if (!c || !keeps(side))
        return;
    if (!own_here()) {
        memset(&s_own, 0, sizeof s_own);
        KitArt_FromTeam(t, 0, &s_own.was[0]);
        KitArt_FromTeam(t, 1, &s_own.was[1]);
        s_own.kit[0] = s_own.was[0];
        s_own.kit[1] = s_own.was[1];
        s_own.team = _selTeamNumber;
        s_own.set = 1;
    }
    s_own.kit[s_menu.second] = c->look;
    Uniform_OwnApply();
}

/* RESET would give the club its old kits back (not only take a SWITCH back). */
static int32_t gives_back(int32_t side)
{
    const struct Choice *c = side >= 0 && s_menu.team[side] ? choice_of(&s_menu.team[side]->team) : NULL;
    return keeps(side) && own_here() && (!c || c->edited);
}

static MenuEntry *entry_of(int32_t side, int32_t leftOrdinal)
{
    return CalcMenuEntryAddress((uint16_t)(leftOrdinal + side * kSideEntries));
}

/* ---- drawing: each kit box is an ordinary entry, drawn on by its after-draw hook ---- */

/* The designs past the original's four are entries behind the menu's own: ten a side. */
enum { kMoreFirst = SelectUniformMenu_HelpMsg + 1, kMore = KIT_DESIGNS - 4 };
/* Over them, each side: an arrow, what they are of, an arrow (SHIRTS, SHORTS, SOCKS: these two in HD only). */
enum { kTabFirst = kMoreFirst + 2 * kMore, kTabs = 3 };
static int32_t side_at(int32_t at) { return at >= kTabFirst ? (at - kTabFirst) / kTabs : at >= kMoreFirst ? at >= kMoreFirst + kMore : at >= SelectUniformMenu_RightShirtType0; }
static int32_t side_of(const MenuEntry *e) { return side_at(e->ordinal); }
static int32_t design_entry(int32_t side, int32_t i)
{
    return i < 4 ? SelectUniformMenu_LeftShirtType0 + side * kSideEntries + i : kMoreFirst + side * kMore + i - 4;
}

static void draw_part(MenuEntry *e, int32_t part)
{
    KitArt_Draw(part, &s_menu.shown[side_of(e)], e->x, e->y, e->dwWidth, e->dwHeight);
}

/* The shirt, and above it the little player of the stadium screen wearing the lot. */
static void draw_shirt(MenuEntry *e)
{
    int32_t w, h;
    draw_part(e, KIT_ART_SHIRT);
    KitArt_Size(KIT_ART_PLAYER, &w, &h);
    KitArt_Draw(KIT_ART_PLAYER, &s_menu.shown[side_of(e)], e->x, e->y - h - 3, e->dwWidth, h);
}
static void draw_shorts(MenuEntry *e) { draw_part(e, KIT_ART_SHORTS); }
static void draw_socks(MenuEntry *e)  { draw_part(e, KIT_ART_SOCKS); }

/* The designs of the shorts or the socks are three of the shirts' boxes, the top ones, the plain one at the left; in the three
 * under them a -, the second colour and a +. */
static int32_t part_place(int32_t side, int32_t i, int32_t *row)        /* (from the left: 0..2) */
{
    *row = i % 5;
    return side ? i / 5 : 2 - i / 5;
}
static int32_t part_entry(int32_t side, int32_t place, int32_t row) { return design_entry(side, (side ? place : 2 - place) * 5 + row); }
static uint8_t *part_design(KitLook *k, int32_t tab) { return tab == 1 ? &k->parts.shorts : &k->parts.socks; }
static uint8_t *part_colour(KitLook *k, int32_t tab) { return tab == 1 ? &k->parts.shorts2 : &k->parts.socks2; }

static void draw_part_box(MenuEntry *e, int32_t side, int32_t i)
{
    int32_t row;
    const int32_t place = part_place(side, i, &row), tab = s_menu.tab[side];
    KitLook k = s_menu.shown[side];
    if (row == 0)
        KitArt_Part(tab == 1 ? HDART_SHORTS_ICON : HDART_SOCKS_ICON, place, e->x, e->y, e->dwWidth, e->dwHeight);
    else if (place == 1)
        KitArt_Box((uint8_t)TeamColors_MenuEntry(*part_colour(&k, tab)), e->x + 3, e->y + 3, e->dwWidth - 6, e->dwHeight - 6);
    else
        ModApi_DrawText(e->x + e->dwWidth / 2 - ModApi_TextWidth(place ? "+" : "-", 0) / 2, e->y + (e->dwHeight - 7) / 2, 2, place ? "+" : "-", 0);
}

static void draw_tab(MenuEntry *e)
{
    static const char *const kOf[3] = { "SHIRTS", "SHORTS", "SOCKS" };
    const int32_t n = (e->ordinal - kTabFirst) % kTabs;
    if (n == 1) {
        const char *t = kOf[s_menu.tab[side_of(e)]];
        ModApi_DrawText(e->x + (e->dwWidth - ModApi_TextWidth(t, 1)) / 2, e->y + (e->dwHeight - 5) / 2, 2, t, 1);
    } else
        KitArt_Arrow(n ? 1 : -1, e->x, e->y, e->dwWidth, e->dwHeight);
}

static void draw_icon(MenuEntry *e)
{
    const int32_t i = e->ordinal >= kMoreFirst ? (e->ordinal - kMoreFirst) % kMore + 4
                                               : (e->ordinal - SelectUniformMenu_LeftShirtType0) % kSideEntries;
    const uint8_t worn = s_menu.shown[side_of(e)].type;
    if (s_menu.tab[side_of(e)]) {
        draw_part_box(e, side_of(e), i);
        return;
    }
    KitArt_Design(KitDesign_Of(worn) == i ? worn : KitDesign_Type(i), e->x, e->y, e->dwWidth, e->dwHeight);
}

static void box(MenuEntry *e, MenuEntryFn draw)
{
    e->background = ENTRY_FRAME_AND_BACK_COLOR;
    e->bgColor = kBoxColour;
    e->content = 0;
    e->afterDrawCb = draw;
}

/* ---- layout ---- */

static void tab_next(MenuEntry *e);
static void tab_back(MenuEntry *e);

/* Rows of one side, as offsets from the .mnu's own (which suit the Amiga's art): the
 * Jaguar's shirt is 12 px taller than the Amiga's, its shorts 7 and its socks 10, and
 * its icons 4. Everything below the shirt moves down by what is above it. */
static void lay_out(void)
{
    int32_t side, i;

    if (s_menu.laidOut)
        return;
    s_menu.laidOut = 1;

    for (side = 0; side < kSides; side++) {
        MenuEntry *shirt  = entry_of(side, SelectUniformMenu_LeftShirts);
        MenuEntry *shorts = entry_of(side, SelectUniformMenu_LeftShorts);
        MenuEntry *socks  = entry_of(side, SelectUniformMenu_LeftSocks);

        box(shirt, draw_shirt);
        box(shorts, draw_shorts);
        box(socks, draw_socks);
        shirt->controlMask = shorts->controlMask = socks->controlMask = kFireCombos;
        /* the designs, three columns of five: each side's own first ones nearest its kit */
        const int16_t left = (int16_t)(entry_of(side, SelectUniformMenu_LeftStripesColor_Dec)->x + (side ? 74 : -66));
        const int16_t top = entry_of(side, SelectUniformMenu_LeftShirtType0)->y;
        for (i = 0; i < KIT_DESIGNS; i++) {
            static const int8_t kBeside[5] = { 0, 1, 2, 3, 3 };             /* the row of buttons level with it */
            MenuEntry *e = CalcMenuEntryAddress((uint16_t)design_entry(side, i));
            const int32_t col = i / 5, row = i % 5, next = i + 5 < KIT_DESIGNS ? i + 5 : col < 2 ? KIT_DESIGNS - 1 : -1;
            const int32_t kit = SelectUniformMenu_LeftStripesColor_Dec + (side ? 4 : 0) + kBeside[row] + side * kSideEntries;
            const int32_t out = next < 0 ? -1 : design_entry(side, next), in = col ? design_entry(side, i - 5) : kit;
            e->x = (int16_t)(left + (side ? col : 2 - col) * 19);
            e->y = (int16_t)(top + row * 19);
            e->dwWidth = 18;
            e->dwHeight = 18;
            e->upEntry = (int8_t)(row ? design_entry(side, i - 1) : -1);
            e->downEntry = (int8_t)(row < 4 && i + 1 < KIT_DESIGNS ? design_entry(side, i + 1) : SelectUniformMenu_Ok);
            e->leftEntry = (int8_t)(side ? in : out);
            e->rightEntry = (int8_t)(side ? out : in);
            box(e, draw_icon);
        }

        /* the bar over them */
        for (i = 0; i < kTabs; i++) {
            MenuEntry *e = CalcMenuEntryAddress((uint16_t)(kTabFirst + side * kTabs + i));
            *e = *CalcMenuEntryAddress((uint16_t)design_entry(side, 0));
            e->ordinal = (uint16_t)(kTabFirst + side * kTabs + i);
            e->x = (int16_t)(left + (i == 0 ? 0 : i == 1 ? 11 : 46));
            e->y = (int16_t)(top - 14);
            e->dwWidth = (uint16_t)(i == 1 ? 34 : 10);
            e->dwHeight = 12;
            box(e, draw_tab);
            e->onSelect = i ? tab_next : tab_back;
            e->isDisabled = i == 1;
            e->upEntry = -1;
        }

        if (KitArt_Jaguar()) {
            shirt->y -= 12;     shirt->dwHeight += 12;
            shorts->y += 0;     shorts->dwHeight += 7;
            socks->y += 7;      socks->dwHeight += 10;
            for (i = SelectUniformMenu_LeftStripesColor_Dec; i <= SelectUniformMenu_LeftSocksColor_Inc; i++) {
                static const int16_t k_rowY[4] = { -8, -3, 3, 14 };
                entry_of(side, i)->y += k_rowY[(i - SelectUniformMenu_LeftStripesColor_Dec) % 4];
            }
            entry_of(side, SelectUniformMenu_LeftSwitch)->y += 19;
            entry_of(side, SelectUniformMenu_LeftReset)->y += 19;
        }
    }
    if (KitArt_Jaguar())
        CalcMenuEntryAddress(SelectUniformMenu_HelpMsg)->y += 10;

    /* A side that cannot be changed keeps its drawings and loses its buttons, and the
     * links that led to them. */
    for (side = 0; side < kSides; side++) {
        if (s_menu.team[side] && s_menu.editable[side])
            continue;
        for (i = SelectUniformMenu_LeftShirtType0; i <= SelectUniformMenu_LeftReset; i++) {
            MenuEntry *e = entry_of(side, i);
            int32_t drawing = i <= SelectUniformMenu_LeftShirtType3 ||
                              (i >= SelectUniformMenu_LeftShirts && i <= SelectUniformMenu_LeftSocks);
            if (!s_menu.team[side] || !drawing)
                e->isInvisible = 1;
            e->isDisabled = 1;
        }
        CalcMenuEntryAddress((uint16_t)(side ? SelectUniformMenu_RightTeamName
                                             : SelectUniformMenu_LeftTeamName))->isInvisible = !s_menu.team[side];
        for (i = SelectUniformMenu_LeftShirtType0; i <= SelectUniformMenu_LeftReset; i++) {
            MenuEntry *e = entry_of(1 - side, i);
            if (side == kRight) { if (e->rightEntry >= SelectUniformMenu_RightShirtType0) e->rightEntry = -1; }
            else if (e->leftEntry >= 0 && e->leftEntry < SelectUniformMenu_RightShirtType0) e->leftEntry = -1;
        }
    }
    if (!s_menu.editable[kLeft] || !s_menu.team[kLeft])
        CalcMenuEntryAddress(SelectUniformMenu_Ok)->upEntry = SelectUniformMenu_RightReset;
    ((Menu *)_currentMenu)->numEntries = kTabFirst + 2 * kTabs;
}

/* Which boxes are up, and the ways between them: again each time the menu is drawn. */
static void lay_tabs(void)
{
    const int32_t hd = HdMenus_On() && !KitArt_Jaguar();
    for (int32_t side = 0; side < kSides; side++) {
        const int32_t mine = s_menu.team[side] && s_menu.editable[side], first = kTabFirst + side * kTabs;
        MenuEntry *back = CalcMenuEntryAddress((uint16_t)first), *next = CalcMenuEntryAddress((uint16_t)(first + 2));
        const int32_t kit = SelectUniformMenu_LeftStripesColor_Dec + (side ? 4 : 0) + side * kSideEntries;      /* (the button level with the top row) */
        if (!hd || !mine)
            s_menu.tab[side] = 0;
        const int32_t tab = s_menu.tab[side], more = tab && *part_design(&s_menu.shown[side], tab);
        for (int32_t i = 0; i < kTabs; i++)
            CalcMenuEntryAddress((uint16_t)(first + i))->isInvisible = !hd || !mine;
        if (!mine)
            continue;
        for (int32_t i = 0; i < KIT_DESIGNS; i++) {
            int32_t row;
            const int32_t place = part_place(side, i, &row);
            MenuEntry *e = CalcMenuEntryAddress((uint16_t)design_entry(side, i));
            e->isInvisible = tab && row > more;
            e->isDisabled = tab && row == 1 && place == 1;              /* (the colour itself) */
            if (row == 0)
                e->upEntry = (int8_t)(!hd ? -1 : first + (place == 0 ? 0 : 2));
            if (row == 0)
                e->downEntry = (int8_t)(!tab ? design_entry(side, i + 1) : more ? part_entry(side, place == 0 ? 0 : 2, 1) : SelectUniformMenu_Ok);
            if (row == 1)
                e->downEntry = (int8_t)(tab ? SelectUniformMenu_Ok : design_entry(side, i + 1));
            if (row == 1 && place != 1) {               /* (past the colour, between - and +) */
                const int32_t across = design_entry(side, 6);
                int8_t *const in = place ? &e->leftEntry : &e->rightEntry;
                *in = (int8_t)(tab ? part_entry(side, 2 - place, 1) : across);
            }
        }
        back->rightEntry = (int8_t)(first + 2);
        next->leftEntry = (int8_t)first;
        back->leftEntry = (int8_t)(side ? kit : -1);
        next->rightEntry = (int8_t)(side ? -1 : kit);
        back->downEntry = (int8_t)part_entry(side, 0, 0);
        next->downEntry = (int8_t)part_entry(side, 2, 0);
    }
}

static uint16_t name_colour(const TeamFileEx *team)
{
    return team->team.teamControls == 1 ? 10 : 13;     /* a computer's team red, a player's blue */
}

/* ---- menu handlers ---- */

static void selectUniformMenuOnInit(void)
{
    s_menu.laidOut = 0;
    if (!s_menu.team[kLeft]) {              /* shown without teams (--menu=): nothing to dress */
        SetExitMenuFlag();
        return;
    }
    refresh();
    which_kit();
}

static int32_t on_design(int32_t at)     /* (one of the menu's own four a side) */
{
    const int32_t i = at - SelectUniformMenu_LeftShirtType0;
    return i >= 0 && i < 2 * kSideEntries && i % kSideEntries < 4;
}

static void selectUniformMenuOnDraw(void)
{
    static char help[72];
    MenuEntry *e = CalcMenuEntryAddress(SelectUniformMenu_HelpMsg);
    int32_t at = ((Menu *)_currentMenu)->selectedEntry ? ((Menu *)_currentMenu)->selectedEntry->ordinal : -1;
    int32_t side, i, on;
    const char *text = "CHANGE COLOUR BY SELECTING - OR +";
    const int32_t own = at >= SelectUniformMenu_LeftShirtType0 && at != SelectUniformMenu_Ok && keeps(side_at(at));

    if (!s_menu.team[kLeft])
        return;
    KitArt_Lend();
    lay_out();
    lay_tabs();
    for (side = 0; side < kSides; side++) {
        MenuEntry *name = CalcMenuEntryAddress((uint16_t)(side ? SelectUniformMenu_RightTeamName
                                                               : SelectUniformMenu_LeftTeamName));
        if (!s_menu.team[side])
            continue;
        name->fg = (uintptr_t)s_menu.team[side]->team.teamName;
        name->bgColor = name_colour(s_menu.team[side]);
        MenuLook_Club(name, &s_menu.team[side]->team, 0);
        for (i = 0; i < KIT_DESIGNS; i++) {     /* the shirt type in use, picked out */
            int32_t row;
            const int32_t place = part_place(side, i, &row), tab = s_menu.tab[side];
            CalcMenuEntryAddress((uint16_t)design_entry(side, i))->bgColor =
                (tab ? row == 0 && *part_design(&s_menu.shown[side], tab) == place : KitDesign_Of(s_menu.shown[side].type) == i) ? kPickedColour : kBoxColour;
        }
    }

    const int32_t tab = at >= kTabFirst || (at >= kMoreFirst) || on_design(at) ? s_menu.tab[side_at(at)] : 0;
    on = at >= kTabFirst ? -2 : at >= kMoreFirst ? SelectUniformMenu_LeftShirtType0 : at >= SelectUniformMenu_RightShirtType0 ? at - kSideEntries : at;
    if (on == -2)
        text = "DESIGNS OF THE SHIRT, THE SHORTS OR THE SOCKS";
    else if (tab)
        text = tab == 1 ? "THE SHORTS: PLAIN, A TRIM, OR A BAR DOWN THE SIDES" : "THE SOCKS: PLAIN, TOPS OF ANOTHER COLOUR, OR HOOPS";
    else if (on == SelectUniformMenu_LeftShirts)
        text = "HOLD FIRE AND PRESS LEFT/RIGHT OR UP/DOWN TO CHANGE COLOUR";
    else if (on == SelectUniformMenu_LeftShorts || on == SelectUniformMenu_LeftSocks)
        text = "HOLD FIRE AND PRESS LEFT/RIGHT TO CHANGE COLOUR";
    else if (on == SelectUniformMenu_LeftSwitch)
        text = "CHANGE TO THE TEAM'S OTHER KIT";
    else if (on == SelectUniformMenu_LeftReset)
        text = own && gives_back(side_at(at)) ? "BACK TO YOUR CLUB'S ORIGINAL KITS" : "BACK TO THE KIT THE GAME WOULD PICK";
    else if (on >= SelectUniformMenu_LeftShirtType0 && on <= SelectUniformMenu_LeftShirtType3)
        text = own ? s_menu.second ? "SHIRT TYPE OF YOUR SECOND KIT - YOUR CLUB KEEPS IT" : "SHIRT TYPE OF YOUR FIRST KIT - YOUR CLUB KEEPS IT"
                   : "SELECT SHIRT TYPE";
    else if (at == SelectUniformMenu_Ok)
        text = "";
    else if (own)
        text = s_menu.second ? "COLOURS OF YOUR SECOND KIT - YOUR CLUB KEEPS THEM" : "COLOURS OF YOUR FIRST KIT - YOUR CLUB KEEPS THEM";
    if (s_menu.overruled)
        text = "THESE KITS ARE TOO ALIKE: THE GAME WILL CHANGE ONE";
    else if (s_menu.alike)
        text = "THESE KITS ARE ALIKE - THE GAME WILL NOT CHANGE THEM";
    snprintf(help, sizeof help, "%s", text);
    e->fg = (uintptr_t)help;
}

static void selectUniformMenuOnReturn(void) {}

static void selectUniformMenu_OkOnSelect(void)
{
    int32_t side;
    for (side = 0; side < kSides; side++)
        if (s_menu.team[side])
            fprintf(stderr, "[uniform] %.16s: %s, type %d colours %d/%d/%d/%d\n",
                    (const char *)s_menu.team[side]->team.teamName,
                    choice_of(&s_menu.team[side]->team) ? "chosen" : "the game's pick",
                    s_menu.shown[side].type, _kTeamColorsTable[KitColour_Legacy(s_menu.shown[side].stripes)],
                    _kTeamColorsTable[KitColour_Legacy(KitPattern_Base(s_menu.shown[side].type) == SHIRT_ORDINARY
                                                       ? s_menu.shown[side].stripes : s_menu.shown[side].basic)],
                    _kTeamColorsTable[KitColour_Legacy(s_menu.shown[side].shorts)],
                    _kTeamColorsTable[KitColour_Legacy(s_menu.shown[side].socks)]);
    SetExitMenuFlag();
}

/* ---- the buttons, for whichever side the selected entry is on ---- */

static int32_t selected_side(void)
{
    const MenuEntry *e = ((Menu *)_currentMenu)->selectedEntry;
    int32_t side = e && (e->ordinal >= kMoreFirst ? side_at(e->ordinal)
                         : e->ordinal >= SelectUniformMenu_RightShirtType0 && e->ordinal <= SelectUniformMenu_RightReset);
    return s_menu.team[side] && s_menu.editable[side] ? side : -1;
}

static void step(uint8_t *colour, int32_t by)
{
    const int32_t n = KitColour_StepCount();     /* (all the colours with the EXTENDED rule: kit_variants.h) */
    *colour = KitColour_FromStepIndex((KitColour_StepIndex(*colour) + n + by) % n);
}

enum { kStripes, kBasic, kShorts, kSocks };

static void change(int32_t what, int32_t by)
{
    int32_t side = selected_side();
    KitLook *look;

    if (side < 0)
        return;
    look = choose(side);
    switch (what) {
    case kStripes: step(&look->stripes, by); break;
    case kBasic:   step(&look->basic, by);   break;
    case kShorts:  step(&look->shorts, by);  break;
    case kSocks:   step(&look->socks, by);   break;
    }
    keep(side);
    refresh();
}

static void shirt_type(int32_t type)
{
    int32_t side = selected_side();
    if (side < 0)
        return;
    const int32_t tab = s_menu.tab[side], other = 1 - side;
    /* Shorts and socks settle no clash of shirts: the other side stays in what the game has it in. */
    if (tab && s_online < 0 && s_menu.team[other] && !choice_of(&s_menu.team[side]->team) && !choice_of(&s_menu.team[other]->team))
        Uniform_Choose(&s_menu.team[other]->team, &s_menu.shown[other]);
    KitLook *look = choose(side);
    if (tab) {
        int32_t row;
        const int32_t place = part_place(side, type, &row);
        uint8_t *design = part_design(look, tab), *colour = part_colour(look, tab);
        if (row == 0) {
            const uint8_t main = tab == 1 ? look->shorts : look->socks;
            if (place && !*design && *colour == 0)      /* (the first time: the shirt's, or its second where that is the same) */
                *colour = look->stripes != main ? look->stripes : look->basic != main ? look->basic : KitColour_FromLegacy(main == 1 ? 2 : 1);
            *design = (uint8_t)place;
        } else
            step(colour, place ? 1 : -1);
    } else
        look->type = KitDesign_Pressed(look->type, type);
    keep(side);
    refresh();
}

static void tab_step(MenuEntry *e, int32_t by)
{
    const int32_t side = side_of(e);
    s_menu.tab[side] = (s_menu.tab[side] + 3 + by) % 3;
    DrawMenu();
}
static void tab_next(MenuEntry *e) { tab_step(e, 1); }
static void tab_back(MenuEntry *e) { tab_step(e, -1); }

static void type0(void) { shirt_type(0); }
static void type1(void) { shirt_type(1); }
static void type2(void) { shirt_type(2); }
static void type3(void) { shirt_type(3); }
static void type4(void) { shirt_type(4); }
static void type5(void) { shirt_type(5); }
static void type6(void) { shirt_type(6); }
static void type7(void) { shirt_type(7); }
static void type8(void) { shirt_type(8); }
static void type9(void) { shirt_type(9); }
static void type10(void) { shirt_type(10); }
static void type11(void) { shirt_type(11); }
static void type12(void) { shirt_type(12); }
static void type13(void) { shirt_type(13); }
static void type14(void) { shirt_type(14); }
static void stripesDec(void) { change(kStripes, -1); }
static void stripesInc(void) { change(kStripes, 1); }
static void basicDec(void)   { change(kBasic, -1); }
static void basicInc(void)   { change(kBasic, 1); }
static void shortsDec(void)  { change(kShorts, -1); }
static void shortsInc(void)  { change(kShorts, 1); }
static void socksDec(void)   { change(kSocks, -1); }
static void socksInc(void)   { change(kSocks, 1); }

/* On the drawings themselves: FIRE with a direction, as on the EDIT TEAM screen
 * (EditTeamsChangeShirtsPrimary) -- left/right the shirt's colour, up/down its second,
 * which a plain shirt does not have, so there they change the one it has. */
static void on_shirt(void)
{
    int32_t side = selected_side();
    int32_t second = side >= 0 && KitPattern_Base(s_menu.shown[side].type) != SHIRT_ORDINARY ? kBasic : kStripes;

    if      (_controlMask == kFireLeft)  change(kStripes, -1);
    else if (_controlMask == kFireRight) change(kStripes, 1);
    else if (_controlMask == kFireUp)    change(second, -1);
    else if (_controlMask == kFireDown)  change(second, 1);
}

static void on_shorts(void)
{
    if      (_controlMask == kFireLeft)  change(kShorts, -1);
    else if (_controlMask == kFireRight) change(kShorts, 1);
}

static void on_socks(void)
{
    if      (_controlMask == kFireLeft)  change(kSocks, -1);
    else if (_controlMask == kFireRight) change(kSocks, 1);
}

/* SWITCH: the team's other kit -- its second if it is in its first, else its first. */
static void on_switch(void)
{
    int32_t side = selected_side();
    KitLook pr, sec, *look;

    if (side < 0)
        return;
    KitArt_FromTeam(&s_menu.team[side]->team, 0, &pr);
    KitArt_FromTeam(&s_menu.team[side]->team, 1, &sec);
    look = choose(side);
    if (keeps(side))
        s_menu.second = !s_menu.second;
    *look = keeps(side) ? (s_menu.second ? sec : pr) : same_look(look, &pr) ? sec : pr;
    refresh();
}

/* RESET: nobody has chosen for this side; it is the game's to dress again. */
static void on_reset(void)
{
    int32_t side = selected_side();
    struct Choice *c;

    if (side < 0)
        return;
    c = choice_of(&s_menu.team[side]->team);
    if (gives_back(side)) {
        s_own.kit[0] = s_own.was[0];
        s_own.kit[1] = s_own.was[1];
        Uniform_OwnApply();
        Uniform_OwnForget();
    }
    if (c)
        c->chosen = 0;
    refresh();
    which_kit();
}

#define HANDLER(fn)            { #fn, (void *)fn, SYM_FUNC }
#define HANDLER_AS(name, fn)   { name, (void *)fn, SYM_FUNC }
#define BOTH(name, fn)         HANDLER_AS("Left" name, fn), HANDLER_AS("Right" name, fn)

static const MenuSymbol k_handlers[] = {
    HANDLER(selectUniformMenuOnInit),
    HANDLER(selectUniformMenuOnDraw),
    HANDLER(selectUniformMenuOnReturn),
    HANDLER(selectUniformMenu_OkOnSelect),
    BOTH("ShirtType0_onSelect", type0),
    BOTH("ShirtType1_onSelect", type1),
    BOTH("ShirtType2_onSelect", type2),
    BOTH("ShirtType3_onSelect", type3),
    BOTH("ShirtType4_onSelect", type4),
    BOTH("ShirtType5_onSelect", type5),
    BOTH("ShirtType6_onSelect", type6),
    BOTH("ShirtType7_onSelect", type7),
    BOTH("ShirtType8_onSelect", type8),
    BOTH("ShirtType9_onSelect", type9),
    BOTH("ShirtType10_onSelect", type10),
    BOTH("ShirtType11_onSelect", type11),
    BOTH("ShirtType12_onSelect", type12),
    BOTH("ShirtType13_onSelect", type13),
    BOTH("ShirtType14_onSelect", type14),
    BOTH("StripesColor_Dec_onSelect", stripesDec),
    BOTH("StripesColor_Inc_onSelect", stripesInc),
    BOTH("BasicColor_Dec_onSelect", basicDec),
    BOTH("BasicColor_Inc_onSelect", basicInc),
    BOTH("ShortsColor_Dec_onSelect", shortsDec),
    BOTH("ShortsColor_Inc_onSelect", shortsInc),
    BOTH("SocksColor_Dec_onSelect", socksDec),
    BOTH("SocksColor_Inc_onSelect", socksInc),
    BOTH("Shirts_onSelect", on_shirt),
    BOTH("Shorts_onSelect", on_shorts),
    BOTH("Socks_onSelect", on_socks),
    BOTH("Switch_onSelect", on_switch),
    BOTH("Reset_onSelect", on_reset),
};

#undef BOTH
#undef HANDLER_AS
#undef HANDLER

void UniformMenu_Init(void)
{
    static int32_t registered;

    if (registered)
        return;
    registered = 1;
    MenuJson_RegisterSymbols(k_handlers, (int)(sizeof k_handlers / sizeof k_handlers[0]));
}

void UniformMenu_Open(TeamFileEx *left, TeamFileEx *right, int32_t leftIsTop)
{
    uint8_t *menu;
    int32_t i;

    UniformMenu_Init();
    menu = MenuJson_Load("swos2020/selectUniformMenu");
    if (!menu) {
        fprintf(stderr, "[uniform] the screen's menu did not load\n");
        return;
    }
    memset(&s_menu, 0, sizeof s_menu);
    s_menu.team[kLeft] = left;
    s_menu.team[kRight] = right;
    s_menu.editable[kLeft] = s_menu.editable[kRight] = 1;
    s_menu.leftIsTop = leftIsTop;
    if (s_online >= 0) {                    /* the lobby's team screen: the other side is not ours */
        s_menu.editable[kRight] = 0;
        s_menu.leftIsTop = s_onlineTop;
        if (!s_online)
            s_menu.team[kRight] = NULL;
    }
    /* A choice left over for a team that is not in this match is nobody's. */
    for (i = 0; i < kSides; i++)
        if (s_choice[i].chosen && s_choice[i].team != &left->team && (!right || s_choice[i].team != &right->team))
            s_choice[i].chosen = 0;

    ShowMenu(menu);
    KitArt_Return();        /* around ShowMenu: every way out gives the palette back */
}
