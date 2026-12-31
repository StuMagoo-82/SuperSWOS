/* hd_ground_art.h -- the figures of hd_ground.c, from our own drawings */
#ifndef HD_GROUND_ART_H
#define HD_GROUND_ART_H

#include <stdint.h>

enum {
    HDART_REF_BACK,
    HDART_REF_BACK1,
    HDART_REF_BACK2,
    HDART_REF_FRONT,
    HDART_REF_FRONT1,
    HDART_REF_FRONT2,
    HDART_REF_STAND,
    HDART_REF_YELLOW,
    HDART_REF_RED,
    HDART_REF_BOOK1,
    HDART_REF_BOOK2,
    HDART_MAN0_SIT_POINT,
    HDART_MAN0_SIT_A,
    HDART_MAN0_SIT_B,
    HDART_MAN0_UP_POINT,
    HDART_MAN0_UP_FOLD,
    HDART_MAN0_UP_POINT2,
    HDART_MAN1_SIT_POINT,
    HDART_MAN1_SIT_A,
    HDART_MAN1_SIT_B,
    HDART_MAN1_UP_POINT,
    HDART_MAN1_UP_FOLD,
    HDART_MAN1_UP_POINT2,
    HDART_SUB_SIT0,
    HDART_SUB_UP0,
    HDART_PRESS_FAR,
    HDART_PRESS_FAR_T,
    HDART_PRESS_NEAR,
    HDART_PRESS_NEAR_T,
    HDART_POLICE_FAR,
    HDART_POLICE_NEAR,
    HDART_FLAG0,
    HDART_FLAG1,
    HDART_FLAG2,
    HDART_FLAG3,
    HDART_DUG_FLOOR,
    HDART_DUG_ROOF,
    HDART_COUNT,
    HDART_SLOTS = 175
};
typedef struct { const uint8_t *runs; uint8_t w, h; int8_t dx, dy; } HdArt;       /* (w, h, dx, dy in the game's pixels, four of the picture's each) */
extern const HdArt   kHdArt[HDART_COUNT];
extern const uint8_t kHdPalette[170][3];

#endif
