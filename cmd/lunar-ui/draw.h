/* SPDX-License-Identifier: MIT */
#ifndef LUNAR_UI_DRAW_H
#define LUNAR_UI_DRAW_H
#include "assets.h"

struct lunar_canvas { unsigned *pixels; int width, height, stride; };
static unsigned lunar_logo_pixels[512 * 512];
static int lunar_logo_ready;

static unsigned lunar_blend(unsigned bg, unsigned fg, unsigned alpha)
{
    unsigned rb = (((fg & 0xff00ff) * alpha + (bg & 0xff00ff) * (255-alpha)) >> 8) & 0xff00ff;
    unsigned g = (((fg & 0x00ff00) * alpha + (bg & 0x00ff00) * (255-alpha)) >> 8) & 0x00ff00;
    return 0xff000000 | rb | g;
}

static void lunar_pixel(struct lunar_canvas *c, int x, int y, unsigned color, unsigned alpha)
{
    unsigned *p;
    if (x < 0 || y < 0 || x >= c->width || y >= c->height || !alpha) return;
    p = c->pixels + y * c->stride + x;
    *p = alpha == 255 ? (0xff000000 | color) : lunar_blend(*p, color, alpha);
}

static void lunar_rect(struct lunar_canvas *c, int x, int y, int w, int h, unsigned color)
{
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) lunar_pixel(c, x+i, y+j, color, 255);
}

static void lunar_round(struct lunar_canvas *c, int x, int y, int w, int h, int r, unsigned color)
{
    for (int j = 0; j < h; j++) {
        for (int i = 0; i < w; i++) {
            int dx = i < r ? r-i : i >= w-r ? i-(w-r-1) : 0;
            int dy = j < r ? r-j : j >= h-r ? j-(h-r-1) : 0;
            int d = dx*dx + dy*dy;
            if (d <= r*r) lunar_pixel(c, x+i, y+j, color, 255);
            else if (d < (r+1)*(r+1)) lunar_pixel(c, x+i, y+j, color, 96);
        }
    }
}

static void lunar_circle(struct lunar_canvas *c, int x, int y, int r, unsigned color)
{
    for (int j = -r; j <= r; j++)
        for (int i = -r; i <= r; i++)
            if (i*i+j*j <= r*r) lunar_pixel(c, x+i, y+j, color, 255);
}

static void lunar_texture(struct lunar_canvas *c, const struct lunar_texture *texture,
                          int center, int y, unsigned color)
{
    const unsigned char *data = texture->data;
    unsigned pos = 0;
    int x = center-texture->width/2;
    while (pos < (unsigned)texture->width*texture->height) {
        unsigned count = *data++, alpha = *data++;
        while (count--) {
            lunar_pixel(c, x+pos%texture->width, y+pos/texture->width, color, alpha);
            pos++;
        }
    }
}

static void lunar_logo(struct lunar_canvas *c, int x, int y, int size)
{
    if (!lunar_logo_ready) {
        unsigned at = 0;
        for (unsigned i = 0; i < sizeof(lunar_logo_runs)/sizeof(lunar_logo_runs[0]); i += 2)
            for (unsigned n = 0; n < lunar_logo_runs[i]; n++)
                lunar_logo_pixels[at++] = lunar_logo_palette[lunar_logo_runs[i+1]];
        lunar_logo_ready = 1;
    }
    for (int j = 0; j < size; j++) {
        for (int i = 0; i < size; i++) {
            unsigned sx = i*511u*256u/(size-1), sy = j*511u*256u/(size-1);
            unsigned ix = sx>>8, iy = sy>>8, fx = sx&255, fy = sy&255;
            unsigned nx = ix < 511 ? ix+1 : ix, ny = iy < 511 ? iy+1 : iy;
            unsigned values[4] = {lunar_logo_pixels[iy*512+ix], lunar_logo_pixels[iy*512+nx],
                                  lunar_logo_pixels[ny*512+ix], lunar_logo_pixels[ny*512+nx]};
            unsigned weights[4] = {(256-fx)*(256-fy), fx*(256-fy), (256-fx)*fy, fx*fy};
            unsigned alpha = 0;
            unsigned long rr = 0, gg = 0, bb = 0;
            for (unsigned k = 0; k < 4; k++) {
                unsigned a = (values[k]>>24)*weights[k];
                alpha += a;
                rr += ((values[k]>>16)&255)*(unsigned long)a;
                gg += ((values[k]>>8)&255)*(unsigned long)a;
                bb += (values[k]&255)*(unsigned long)a;
            }
            if (alpha) lunar_pixel(c, x+i, y+j,
                (unsigned)(rr/alpha)<<16 | (unsigned)(gg/alpha)<<8 | (unsigned)(bb/alpha), alpha>>16);
        }
    }
}

static void lunar_android(struct lunar_canvas *c, int center, int top)
{
    unsigned green = 0x91d9a1;
    for (int y = -84; y <= 0; y++)
        for (int x = -100; x <= 100; x++)
            if (x*x*84*84 + y*y*100*100 <= 100*100*84*84)
                lunar_pixel(c, center+x, top+84+y, green, 255);
    lunar_round(c, center-100, top+94, 200, 115, 22, green);
    lunar_round(c, center-136, top+96, 26, 94, 13, green);
    lunar_round(c, center+110, top+96, 26, 94, 13, green);
    lunar_round(c, center-65, top+187, 32, 68, 15, green);
    lunar_round(c, center+33, top+187, 32, 68, 15, green);
    for (int n = 0; n < 40; n++) {
        lunar_circle(c, center-63-n/2, top+22-n, 3, green);
        lunar_circle(c, center+63+n/2, top+22-n, 3, green);
    }
    lunar_circle(c, center-43, top+44, 7, 0x101219);
    lunar_circle(c, center+43, top+44, 7, 0x101219);
}

static void lunar_background(struct lunar_canvas *c)
{
    lunar_rect(c, 0, 0, c->width, c->height, 0x0b0c10);
}

static void lunar_draw_splash(struct lunar_canvas *c)
{
    lunar_background(c);
    lunar_logo(c, (c->width-256)/2, c->height/2-180, 256);
    lunar_texture(c, &lunar_text_title, c->width/2, c->height/2+110, 0xf5f3ec);
}

static void lunar_draw_menu(struct lunar_canvas *c, int selected, int seconds, int progress)
{
    const int centers[2] = {310, 770};
    lunar_background(c);
    lunar_logo(c, 500, 480, 80);
    lunar_texture(c, &lunar_text_title, 540, 612, 0xf5f3ec);
    lunar_texture(c, &lunar_text_subtitle, 540, 697, 0x959bad);
    for (int i = 0; i < 2; i++) {
        int x = centers[i]-200;
        lunar_round(c, x-3, 942, 406, 426, 42, selected == i ? 0xffd46a : 0x292c37);
        lunar_round(c, x, 945, 400, 420, 39, selected == i ? 0x191c26 : 0x101219);
        if (i == 0) lunar_logo(c, centers[i]-100, 1008, 200);
        else lunar_android(c, centers[i], 1015);
        lunar_texture(c, i == 0 ? &lunar_text_lunar : &lunar_text_android, centers[i], 1277,
                          selected == i ? 0xf5f3ec : 0xa3a9ba);
    }
    lunar_round(c, centers[selected]-24, 1401, 48, 6, 3, 0xffd46a);
    lunar_texture(c, seconds < 0 ? &lunar_text_ready :
        (selected ? lunar_count_android : lunar_count_lunar)[seconds > 10 ? 10 : seconds],
        540, 1620, 0xa3a9ba);
    if (progress >= 0) {
        lunar_round(c, 360, 1678, 360, 4, 2, 0x292c37);
        if (progress > 0) lunar_round(c, 360, 1678, progress*360/100, 4, 2, 0xffd46a);
    }
    lunar_texture(c, &lunar_text_footer, 540, 2010, 0x7f8597);
}

static void lunar_draw_error(struct lunar_canvas *c)
{
    lunar_draw_splash(c);
    lunar_texture(c, &lunar_text_error, c->width/2, c->height/2+250, 0xa3a9ba);
}
#endif
