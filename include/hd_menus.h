/*
 * hd_menus.h -- the menus in HD (SuperSWOS, src/hd_menus.c): between it and TV Menus (src/mod_menus.c), whose boxes these are.
 */
#ifndef SWOS_HD_MENUS_H
#define SWOS_HD_MENUS_H

#include <stdint.h>

typedef struct { uint8_t r, g, b; } MenuRgb;
/* What a box is (MenuShape.flags). */
enum { CUT_L = 1, CUT_R = 2, SLASH = 4, ACROSS = 8, LINES = 16, WHITES = 32, SLASHES = 64, PINK = 128, FLAT = 256, UNDER = 512, BARE = 1024, TIGHT = 2048, INK = 4096 };
typedef struct { int16_t x, y, w, h; uint16_t flags; uint8_t colour; MenuRgb a, b; } MenuShape;
static inline int32_t MenuShape_Cut(int32_t h, int32_t flags) { return flags & TIGHT ? 2 : h * 2 / 5; }
/* When a shape is drawn: the rows' strips, the names' on them, the boxes, the letters. */
static inline int32_t MenuShape_Pass(const MenuShape *s) { return s->flags & INK ? 3 : !(s->flags & BARE) ? 2 : s->flags & FLAT ? 0 : 1; }

typedef struct {
    const MenuShape *shape;
    int32_t          shapes;
    uint8_t         *px;                /* w x h, R G B A: what is not in HD, over it */
    int32_t          w, h, fade;        /* (the menus fade: 255 as they are) */
    const uint8_t   *frame;             /* the frame shown */
    void           (*asBefore)(const MenuShape *s);     /* a shape into px, a pixel of the game's at a time */
    void           (*pictures)(void);                   /* the flags and the line-ups' pitch into px */
    /* the line-up screen's pitch, w x h (`pictures` fills it in): each man's shirt's middle and top, and his name */
    struct { int32_t up, x, y, w, h; int16_t man[11][2]; const char (*name)[16]; uint8_t type; MenuRgb one, two, keeper; } pitch;
    struct { int32_t up, x, y, w, h, cutL, cutR, tight; MenuRgb c; } cursor;
} HdMenu;

_Static_assert(sizeof(MenuRgb) == 3, "hd_menus.h");

int32_t HdMenus_On(void);
/* The words on the menus begin again. */
void    HdMenus_Begin(void);
/* px made, and what goes under it drawn; then, px shown, what goes over it. */
void    HdMenus_Under(HdMenu *m);
void    HdMenus_Over(HdMenu *m);
/* A word's colour on the menus' charcoal (mod_menus.c); 0: the palette's. */
int32_t MenuLook_Ink(int32_t colour, MenuRgb *c);

#endif
