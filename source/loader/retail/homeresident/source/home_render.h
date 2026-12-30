#ifndef HOME_RENDER_H
#define HOME_RENDER_H
#include <stdbool.h>
#include <stdint.h>
#include "theme_pack.h"

extern int hr_clip_y0, hr_clip_tail;
#define hr_clip_y1 (192 - hr_clip_tail)
void hr_clip_rows(int y0, int y1);

#define HR_MAX_TEXT_BYTES 4096u
/* Caller owns at least stride*height pixels; stride must be >= width. */
typedef struct { uint16_t *pixels; uint16_t width, height, stride; } hr_surface_t;
typedef struct { int16_t x, y; uint16_t width, height; } hr_rect_t;

void hr_fill_background(hr_surface_t surface, const thpk_section_t *background, hr_rect_t clip);
void hr_blit_sprite(hr_surface_t surface, const thpk_section_t *sprite, hr_rect_t dst,
                    uint16_t frame, uint16_t frame_width, uint16_t frame_height);
uint16_t hr_text_width(const thpk_section_t *font, const char *utf8, uint16_t limit);
uint16_t hr_draw_text(hr_surface_t surface, const thpk_section_t *font, int16_t x, int16_t y,
                      const char *utf8, uint16_t color, hr_rect_t clip, uint16_t limit);
uint16_t hr_draw_text_ellipsis(hr_surface_t surface, const thpk_section_t *font, int16_t x,
                               int16_t y, const char *utf8, uint16_t color, hr_rect_t clip,
                               uint16_t limit);

/* Palette entries1..3 retain native NFTR indices;0 is transparent.
 * Sprite destination width/height crop, never scale. Text is single-line,
 * UTF-8 limited to4096bytes; return value is fitted advance, not ink extent.
 * Ellipsis reserves actual three-dot advance and clips overhanging ink. */
uint16_t hr_draw_text_palette(hr_surface_t,const thpk_section_t*,int16_t,int16_t,
    const char*,const uint16_t[4],hr_rect_t,uint16_t);
uint16_t hr_draw_text_ellipsis_palette(hr_surface_t,const thpk_section_t*,int16_t,int16_t,
    const char*,const uint16_t[4],hr_rect_t,uint16_t);
#endif
