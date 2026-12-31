/*
 * hd_menus.c -- the menus in HD (SuperSWOS): with HD Sprites and TV Menus on, their boxes, words and backdrop at the window's
 * own pixels, in the match's HD graphics' style (hd_tv.c). Copyright (C) 2026 Stu Magoo Games; GPL-3.0-or-later, as OpenSWOS.
 *
 * The game draws its menus as ever, in its own frame; TV Menus knows the boxes, and DrawMenuText tells of each word. At the
 * present the frame is asked what still stands: a box whose pixels are there is drawn in HD, a word whose letters are there as
 * well, and every pixel nobody can account for (a face, a kit, a dialog) is shown over them as it is. So a screen this does not
 * know looks as it did, and nothing that has gone is drawn. Drawing only.
 */
#ifdef SWOS_SDL_BUILD
#include "hd_menus.h"

#include "display.h"
#include "gfx.h"
#include "hd_art.h"
#include "hd_sprites.h"
#include "hd_tv.h"
#include "menu_look.h"
#include "platform_sdl.h"
#include "text_render.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

extern uint8_t  _frontbufferMaskBuffer[];
extern uint8_t *_spriteGraphicsPtr;
extern uint16_t _bigCharsTable[];

int32_t HdMenus_On(void) { return HdSprites_On() && MenuLook_On(); }

/* ---- the words ---- */

typedef struct {
    int16_t        x, y, w;
    uint8_t        colour, hd;
    int8_t         align;
    const uint8_t *chars;
    char           s[88];
} Word;
enum { WORDS = 1200 };
static Word    s_word[WORDS];
static int32_t s_words;

void HdMenus_Begin(void) { s_words = 0; HdArt_Begin(); }

void HdMenus_Word(int32_t x, int32_t y, int32_t w, int32_t colour, const uint8_t *text, const uint8_t *chars, int32_t align)
{
    if (!HdMenus_On() || w <= 0 || !*text)
        return;
    int32_t i = 0;
    x += _menu_draw_x_offset;
    while (i < s_words && !(s_word[i].y == y && s_word[i].x == x))
        i++;
    if (i == WORDS)
        return;
    if (i == s_words)
        s_words++;
    Word *q = &s_word[i];
    int32_t n = 0;
    *q = (Word){ .x = (int16_t)x, .y = (int16_t)y, .w = (int16_t)w, .colour = (uint8_t)colour, .align = (int8_t)align, .chars = chars };
    for (; *text && n < (int32_t)sizeof q->s - 1; text++)
        if (*text >= ' ')
            q->s[n++] = (char)(*text == '_' ? ' ' : *text);
    if (*text)                                  /* (longer than there is room for: as it was) */
        n = 0;
    q->s[n] = 0;
}

/* ---- what is there ---- */

static HdMenu  *s_m;
static int16_t *s_own;                          /* each pixel's shape, in the order they are drawn; -1 nobody's */
static int16_t *s_order;                        /* that order: which shape */
static uint8_t *s_art;                          /* each pixel: 1, 2 a small picture's (hd_art.h) */
static uint8_t *s_whole;                        /* by that order: 1 the shape stands */
static int32_t  s_ordered, s_backdrop;

static int32_t at(int32_t x, int32_t y)
{
    return x < 0 || y < 0 || x >= s_m->w || y >= s_m->h ? -1 : s_m->frame[(size_t)y * FRONTBUFFER_ROW_STRIDE_BYTES + (size_t)x];
}
static int32_t behind(int32_t x, int32_t y) { return _frontbufferMaskBuffer[(size_t)y * FRONTBUFFER_ROW_STRIDE_BYTES + (size_t)x]; }
static int32_t bare(int32_t x, int32_t y) { return at(x, y) == behind(x, y); }
static uint8_t *px(int32_t x, int32_t y) { return s_m->px + ((size_t)y * (size_t)s_m->w + (size_t)x) * 4; }

static void span(const MenuShape *s, int32_t r, int32_t *x0, int32_t *x1)
{
    const int32_t cut = MenuShape_Cut(s->h, s->flags);
    *x0 = s->x + (s->flags & CUT_L ? (s->h - 1 - r) * cut / s->h : 0);
    *x1 = s->x + s->w - (s->flags & CUT_R ? r * cut / s->h : 0);
    *x0 = *x0 < 0 ? 0 : *x0;
    *x1 = *x1 > s_m->w ? s_m->w : *x1;
}

static void shapes_look(void)
{
    const HdMenu *m = s_m;
    s_ordered = 0;
    memset(s_own, 0xFF, (size_t)m->w * (size_t)m->h * sizeof *s_own);
    for (int32_t pass = 0; pass < 3; pass++)
        for (int32_t i = 0; i < m->shapes; i++) {
            const MenuShape *s = &m->shape[i];
            if (MenuShape_Pass(s) != pass)
                continue;
            for (int32_t r = 0; r < s->h; r++) {
                const int32_t y = s->y + r;
                int32_t x0, x1;
                span(s, r, &x0, &x1);
                for (int32_t x = x0; y >= 0 && y < m->h && x < x1; x++)
                    if (s->flags & BARE ? bare(x, y) : at(x, y) == s->colour)
                        s_own[y * m->w + x] = (int16_t)s_ordered;
            }
            s_order[s_ordered++] = (int16_t)i;
        }
    for (int32_t k = 0; k < s_ordered; k++) {
        const MenuShape *s = &m->shape[s_order[k]];
        int32_t mine = 0, gone = 0, all = 0;
        for (int32_t r = 0; r < s->h; r++) {
            const int32_t y = s->y + r;
            int32_t x0, x1;
            span(s, r, &x0, &x1);
            for (int32_t x = x0; y >= 0 && y < m->h && x < x1; x++) {
                const int32_t o = s_own[y * m->w + x];
                all++;
                mine += o == k;
                gone += o >= 0 ? o < k : bare(x, y) && !(s->flags & BARE);
            }
        }
        s_whole[k] = (uint8_t)(mine > 0 && gone * 25 <= all);
    }
}

/* Each letter of a word: its sprite and where it is. */
#define LETTERS(q, body) do { \
        const CharsTableHeader *t_ = (const CharsTableHeader *)(q)->chars; \
        const uint16_t *of_ = (const uint16_t *)(t_ + 1); \
        int32_t lx = (q)->x; \
        for (const uint8_t *c_ = (const uint8_t *)(q)->s; *c_; c_++) { \
            if (*c_ == ' ') { lx += t_->spaceWidth; continue; } \
            const SpriteGraphics *g = ((SpriteGraphics **)(void *)_spriteGraphicsPtr)[of_[*c_ - ' '] + (uint16_t)t_->spriteIndexOffset]; \
            if (!g || !g->sprData) break; \
            for (int32_t j_ = 0; j_ < g->nlines; j_++) \
                for (int32_t i_ = 0; i_ < g->pixWidth; i_++) { \
                    const int32_t X = lx + i_, Y = (q)->y + j_, V = g->sprData[j_ * g->wquads * 16 + i_]; \
                    body \
                } \
            lx += g->pixWidth + t_->charSpacing; \
        } \
    } while (0)

/* The shape a word stands on, the last drawn; -1 none. */
static int32_t shape_under(const Word *q, int32_t high)
{
    const int32_t x = q->x + q->w / 2, y = q->y + high / 2;
    for (int32_t k = s_ordered - 1; k >= 0; k--) {
        const MenuShape *s = &s_m->shape[s_order[k]];
        if (s_whole[k] && x >= s->x && x < s->x + s->w && y >= s->y && y < s->y + s->h)
            return k;
    }
    return -1;
}

static int32_t on_shape(int32_t x, int32_t y)
{
    for (int32_t k = s_ordered - 1; k >= 0; k--) {
        const MenuShape *s = &s_m->shape[s_order[k]];
        if (s_whole[k] && x >= s->x && x < s->x + s->w && y >= s->y && y < s->y + s->h)
            return 1;
    }
    return 0;
}

static int32_t is_big(const Word *q) { return q->chars == (const uint8_t *)_bigCharsTable; }

/* The word as the HD letters have it: capitals, as the game's own are whatever is asked for, and Latin-1 for the PC's
 * old codes; a line for the typing's place. */
static const char *spelt(const Word *q)
{
    static char out[sizeof q->s];
    int32_t n = 0;
    for (const uint8_t *c = (const uint8_t *)q->s; *c; c++)
        out[n++] = (char)(*c == 0xFF ? '|' : *c == 0x9C ? 0xA3 : *c == 0x9D ? 0x80 : *c == 0x8E ? 0xC4 : *c == 0x99 ? 0xD6 : *c == 0x9A ? 0xDC : (*c >= 'a' && *c <= 'z') ||
                          (*c >= 0xE0 && *c != 0xF7) ? *c - 0x20 : *c);
    out[n] = 0;
    return out;
}

/* Its letters are all there still, on what is known; and they are letters there are in HD. */
static void word_look(Word *q)
{
    int32_t body = 0, there = 0, known = 0, strange = 0;
    q->hd = 0;
    for (const uint8_t *c = (const uint8_t *)spelt(q); *c; c++)
        if (!HdTv_Has(*c))
            return;
    LETTERS(q, {
        if (V & 2) {
            body++;
            there += at(X, Y) == q->colour;
        } else if (!(V & 8) && at(X, Y) >= 0) {
            if (bare(X, Y) || s_art[Y * s_m->w + X] || (s_own[Y * s_m->w + X] >= 0 && s_whole[s_own[Y * s_m->w + X]]))
                known++;
            else
                strange += at(X, Y) != 8 && at(X, Y) != q->colour;
        }
    });
    q->hd = (uint8_t)(body && there * 100 >= body * 97 && strange * 3 <= known);
}

/* The line-up screen's pitch, as mod_menus.c line_build has it. */
static void pitch(HdTvList *l, const HdMenu *m)
{
    const float x = (float)m->pitch.x, y = (float)m->pitch.y, w = (float)m->pitch.w, h = (float)m->pitch.h, thick = 0.75f;
    static const HdTvRgb kGrass[2] = { { 64, 126, 42 }, { 52, 110, 35 } }, kPaint = { 158, 190, 142 }, kEdge = { 60, 62, 70 }, kWhite = { 250, 250, 250 }, kDark = { 8, 14, 8 };
    HdTv_Block(l, x - 1, y - 1, x + w + 1, y + h + 1, 0, kEdge, kEdge, 255, HDTV_FLAT);
    for (int32_t i = 0; i * 10 < m->pitch.h; i++)
        HdTv_Block(l, x, y + (float)i * 10, x + w, fminf(y + (float)i * 10 + 10, y + h), 0, kGrass[i & 1], kGrass[i & 1], 255, HDTV_FLAT);
#define PAINT(a, b, c, d) HdTv_Line(l, x + (a), y + (b), x + (c), y + (d), thick, kPaint)
    PAINT(2.1f, 2.5f, w - 2.1f, 2.5f);
    PAINT(2.1f, h - 2.5f, w - 2.1f, h - 2.5f);
    PAINT(2.5f, 2.5f, 2.5f, h - 2.5f);
    PAINT(w - 2.5f, 2.5f, w - 2.5f, h - 2.5f);
    PAINT(2.5f, h / 2, w - 2.5f, h / 2);
    const float mid = w / 2;
    for (int32_t t = 0; t < 2; t++) {
#define END(v) (t ? h - (v) : (v))
        for (int32_t k = 0; k < 2; k++) {
            const float half = k ? 17 : 32, deep = k ? 8.5f : 20.5f;
            PAINT(mid - half, END(2.5f), mid - half, END(deep + 0.37f));
            PAINT(mid + half, END(2.5f), mid + half, END(deep + 0.37f));
            PAINT(mid - half, END(deep), mid + half, END(deep));
        }
        for (int32_t i = 0; i < 12; i++) {
            const float a = 3.14159265f * (float)i / 12, b = 3.14159265f * (float)(i + 1) / 12;
            PAINT(mid - 10 * cosf(a), END(20.5f + 6 * sinf(a)), mid - 10 * cosf(b), END(20.5f + 6 * sinf(b)));
        }
    }
    for (int32_t i = 0; i < 40; i++) {
        const float a = 6.2831853f * (float)i / 40, b = 6.2831853f * (float)(i + 1) / 40;
        PAINT(mid + 14.5f * cosf(a), h / 2 + 14.5f * sinf(a), mid + 14.5f * cosf(b), h / 2 + 14.5f * sinf(b));
    }
#define FINE(c) ((HdTvRgb){ (c).r, (c).g, (c).b })
    for (int32_t i = 0; i < 11; i++)
        HdTv_Shirt(l, !i, x + (float)m->pitch.man[i][0] + 0.5f - 6.5f * 0.95f, y + (float)m->pitch.man[i][1] - 0.4f, 0.95f, i ? m->pitch.type : 0,
                   i ? FINE(m->pitch.one) : FINE(m->pitch.keeper), i ? FINE(m->pitch.two) : FINE(m->pitch.keeper));
    for (int32_t i = 0; i < 11; i++) {
        const char *s = m->pitch.name[i];
        const float size = 7.6f, half = HdTv_TextWidth(size, s) / 2, at = fmaxf(half + 3, fminf(w - 3 - half, (float)m->pitch.man[i][0] + 0.5f)), foot = y + (float)m->pitch.man[i][1] + 13.4f;
        for (int32_t d = 0; d < 4; d++)         /* (a dark line round it, on the paint) */
            HdTv_Text(l, x + at + (d & 1 ? 0.45f : -0.45f), foot + (d & 2 ? 0.45f : -0.45f), size, s, kDark, 0);
        HdTv_Text(l, x + at, foot, size, s, kWhite, 0);
    }
}

static int32_t s_grown;
void HdMenus_Under(HdMenu *m)
{
    static HdTvList list;
    int bw, bh;
    uint32_t serial;
    const int32_t size = m->w * m->h;
    s_m = m;
    if (!s_order)
        s_order = malloc(2048 * sizeof *s_order), s_whole = malloc(2048);
    if (s_grown < size) {
        free(s_own);
        free(s_art);
        s_own = malloc((size_t)size * sizeof *s_own);
        s_art = malloc((size_t)size);
        s_grown = s_own && s_art ? size : 0;
    }
    if (!s_own || !s_art || !s_order || !s_whole || m->shapes > 2048)
        return;
    const uint8_t *backdrop = Platform_MenuBackdrop(&bw, &bh, &serial);
    s_backdrop = backdrop != NULL;
    shapes_look();
    memset(s_art, 0, (size_t)size);
    HdArt_Look(m->frame, m->w, m->h, s_art);
    for (int32_t i = 0; i < s_words; i++)
        word_look(&s_word[i]);
    /* what nobody accounts for, as it is */
    MenuRgb now[256];
    for (int32_t i = 0; i < 256; i++)
        Platform_PaletteRgb(i, &now[i].r, &now[i].g, &now[i].b);
    for (int32_t y = 0; y < m->h; y++)
        for (int32_t x = 0; x < m->w; x++) {
            const int32_t v = at(x, y);
            if (bare(x, y) || s_own[y * m->w + x] >= 0)
                continue;
            uint8_t *p = px(x, y);
            if (s_art[y * m->w + x]) {          /* (a small picture over them: what it stood on) */
                if (!s_backdrop && s_art[y * m->w + x] == 2 && !on_shape(x, y)) {
                    const MenuRgb c = now[behind(x, y)];
                    p[0] = c.r, p[1] = c.g, p[2] = c.b, p[3] = 255;
                }
                continue;
            }
            p[0] = now[v].r;
            p[1] = now[v].g;
            p[2] = now[v].b;
            p[3] = 255;
        }
    for (int32_t k = 0; k < s_ordered; k++)
        if (!s_whole[k])
            m->asBefore(&m->shape[s_order[k]]);
    for (int32_t i = 0; i < m->shapes; i++)
        if (m->shape[i].flags & INK)
            m->asBefore(&m->shape[i]);
    m->pictures();
    for (int32_t i = 0; i < s_words; i++) {     /* the letters shown in HD: what they stood on */
        const Word *q = &s_word[i];
        if (!q->hd)
            continue;
        const int32_t clear = s_backdrop || shape_under(q, 6) >= 0;
        LETTERS(q, {
            const int32_t v = at(X, Y);
            if (V && v >= 0 && (v == q->colour || v == 8)) {
                uint8_t *p = px(X, Y);
                const MenuRgb c = now[behind(X, Y)];
                p[0] = c.r;
                p[1] = c.g;
                p[2] = c.b;
                p[3] = clear || s_art[Y * m->w + X] ? 0 : 255;
            }
        });
    }

    /* under them: the backdrop whole, and the boxes */
    if (backdrop) {
        static GfxTexture *tex;
        static uint32_t have;
        static int tw, th;
        if (!tex || have != serial || tw != bw || th != bh) {
            if (tex)
                Gfx_DestroyTexture(tex);
            tex = Gfx_CreateTexture(bw, bh, 1);
            if (tex)
                Gfx_UpdateTexture(tex, backdrop, bw * 4);
            have = serial;
            tw = bw;
            th = bh;
        }
        float x, y, w, h;
        Gfx_PictureRect(&x, &y, &w, &h);
        if (tex && w > 0 && h > 0) {            /* (cropped to the picture's shape, its middle) */
            const float scale = fmaxf(w / (float)bw, h / (float)bh), cu = w / scale / (float)bw, cv = h / scale / (float)bh;
            static const uint8_t kOf[6][2] = { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
            GfxVertex v[6];
            const uint8_t l = (uint8_t)m->fade;
            for (int32_t i = 0; i < 6; i++) {
                v[i].position.x = (float)(kOf[i][0] * m->w);
                v[i].position.y = (float)(kOf[i][1] * m->h);
                v[i].color = (SDL_Color){ l, l, l, 255 };
                v[i].tex_coord.x = 0.5f + ((float)kOf[i][0] - 0.5f) * cu;
                v[i].tex_coord.y = 0.5f + ((float)kOf[i][1] - 0.5f) * cv;
            }
            Gfx_SetSpace(GFX_SPACE_PICTURE);
            Gfx_SetBlend(GFX_BLEND_NONE);
            Gfx_Geometry(tex, v, 6, NULL, 0);
            Gfx_SetBlend(GFX_BLEND_ALPHA);
        }
    }
    list.n = 0;
    int32_t grass = m->pitch.up;
    static const HdTvRgb kGold = { 226, 178, 62 }, kWhite = { 250, 250, 250 };
    for (int32_t k = 0; k < s_ordered; k++) {
        const MenuShape *s = &m->shape[s_order[k]];
        if (grass && !(s->flags & BARE)) {      /* (over the rows' strips, which run a little under it) */
            pitch(&list, m);
            grass = 0;
        }
        if (!s_whole[k])
            continue;
        const float cut = (float)MenuShape_Cut(s->h, s->flags), l = s->flags & CUT_L ? cut : 0, q = s->flags & CUT_R ? cut : 0;
        const float x0 = s->x, y0 = s->y, x1 = (float)(s->x + s->w) - q, y1 = (float)(s->y + s->h);
        const HdTvRgb a = FINE(s->a), b = FINE(s->b);
        if (!(s->flags & BARE) && (l > 0 || q > 0) && s->h >= 10)
            HdTv_Shadow(&list, x0 - 0.5f, y0, x1, y1, (l + q) / 2);
        if (s->flags & ACROSS)
            HdTv_BlockCut(&list, x0, y0, x1, y1, l, q, a, b, 255, HDTV_GLOSS);
        else if (s->flags & FLAT)
            HdTv_BlockCut(&list, x0, y0, x1, y1, l, q, a, a, 255, s->h >= 5 && s->h <= 26 ? HDTV_GLOSS : HDTV_FLAT);
        else if (s->h > 26 || s->h < 5)
            HdTv_BlockCut(&list, x0, y0, x1, y1, l, q, a, b, 255, HDTV_DOWN);
        else {                                  /* (between its light top and its dark foot: its own colour) */
            const HdTvRgb c = { (uint8_t)((s->a.r * 5 + s->b.r * 3) / 8), (uint8_t)((s->a.g * 5 + s->b.g * 3) / 8), (uint8_t)((s->a.b * 5 + s->b.b * 3) / 8) };
            HdTv_BlockCut(&list, x0, y0, x1, y1, l, q, c, c, 255, HDTV_GLOSS);
        }
        if (s->flags & SLASH)
            HdTv_BlockCut(&list, x1 - 2.4f, y0, x1, y1, q, q, kGold, kGold, 255, HDTV_GLOSS);
        if (s->flags & UNDER)
            HdTv_Block(&list, x0, y1 - 0.8f, x1, y1, 0, kGold, kGold, 255, HDTV_FLAT);
        if (s->flags & SLASHES) {
            HdTv_Block(&list, x0 - 8, y0, x0 - 2, y1, cut, kGold, kGold, 255, HDTV_GLOSS);
            HdTv_Block(&list, x1 + 2, y0, x1 + 8, y1, cut, kGold, kGold, 255, HDTV_GLOSS);
        }
        const HdTvRgb line = s->flags & WHITES ? kWhite : kGold;
        if (s->flags & LINES) {
            HdTv_Block(&list, x0, y0 - 0.9f, x1, y0, 0, line, line, 255, HDTV_FLAT);
            HdTv_Block(&list, x0, y1, x1, y1 + 0.9f, 0, line, line, 255, HDTV_FLAT);
        }
        if (s->flags & WHITES) {
            HdTv_Block(&list, x0 - 0.9f, y0 - 0.9f, x0, y1 + 0.9f, 0, line, line, 255, HDTV_FLAT);
            HdTv_Block(&list, x1, y0 - 0.9f, x1 + 0.9f, y1 + 0.9f, 0, line, line, 255, HDTV_FLAT);
        }
    }
    if (grass)
        pitch(&list, m);
    HdTv_ShowFaded(&list, (float)m->fade / 255);
    HdArt_Show((float)m->fade / 255, s_backdrop ? 3 : 1);
}

void HdMenus_Over(HdMenu *m)
{
    static HdTvList list;
    list.n = 0;
    if (!s_backdrop)                            /* (px has what is under them: over it) */
        HdArt_Show((float)m->fade / 255, 2);
    if (m->cursor.up) {                         /* a line round it, a little outside */
        const float cut = (float)MenuShape_Cut(m->cursor.h, m->cursor.tight), l = m->cursor.cutL ? cut : 0, q = m->cursor.cutR ? cut : 0, t = 1.1f;
        const float x0 = (float)m->cursor.x, y0 = (float)m->cursor.y, x1 = (float)(m->cursor.x + m->cursor.w) - q, y1 = (float)(m->cursor.y + m->cursor.h);
        const HdTvRgb c = FINE(m->cursor.c);
        HdTv_Block(&list, x0 + l - t, y0 - t, x1 + q + t, y0, 0, c, c, 255, HDTV_FLAT);
        HdTv_Block(&list, x0 - t, y1, x1 + t, y1 + t, 0, c, c, 255, HDTV_FLAT);
        HdTv_Block(&list, x0 - t, y0 - 0.1f, x0, y1 + 0.1f, l, c, c, 255, HDTV_FLAT);
        HdTv_Block(&list, x1, y0 - 0.1f, x1 + t, y1 + 0.1f, q, c, c, 255, HDTV_FLAT);
    }
    for (int32_t i = 0; i < s_words; i++) {
        const Word *q = &s_word[i];
        if (!q->hd)
            continue;
        const int32_t big = is_big(q), k = shape_under(q, big ? 7 : 5), high = k < 0 ? 0 : m->shape[s_order[k]].h;
        float size = big ? high && high < 10 ? 9.2f : 11.2f : !high || high > 26 ? 9.0f : high <= 8 ? 7.6f : high <= 11 ? 8.6f : 10.2f;
        float room = (float)q->w * 1.03f + (strlen(q->s) < 3 ? 4 : 1);      /* (the game's 11 is a narrow one) */
        if (k >= 0 && !q->align && !(m->shape[s_order[k]].flags & BARE) && m->shape[s_order[k]].flags & SLASH) {       /* (clear of the box's slants) */
            const MenuShape *s = &m->shape[s_order[k]];
            room = fminf(room, fmaxf((float)(s->w - MenuShape_Cut(s->h, s->flags)) - 5, room * 0.86f));
        }
        const float wide = HdTv_TextWidth(size, spelt(q));
        size = wide > room ? size * room / wide : size;
        MenuRgb c = { 250, 250, 250 };
        if (q->colour != 2 && !MenuLook_Ink(q->colour, &c)) {
            Platform_PaletteRgb(q->colour, &c.r, &c.g, &c.b);
            const int32_t f = m->fade > 40 ? m->fade : 255;
            c.r = (uint8_t)(c.r * 255 / f > 255 ? 255 : c.r * 255 / f);
            c.g = (uint8_t)(c.g * 255 / f > 255 ? 255 : c.g * 255 / f);
            c.b = (uint8_t)(c.b * 255 / f > 255 ? 255 : c.b * 255 / f);
        } else if (q->colour == 2 && k >= 0 && m->shape[s_order[k]].flags & PINK)
            c = (MenuRgb){ 255, 150, 150 };
        const float x = (float)q->x + (q->align < 0 ? 0.2f : q->align ? (float)q->w - 1 : (float)(q->w - 1) / 2);
        HdTv_Text(&list, x, (float)q->y + (big ? 3.5f : 2.6f), size, spelt(q), FINE(c), q->align);
    }
    HdTv_ShowFaded(&list, (float)m->fade / 255);
}

#endif /* SWOS_SDL_BUILD */
