#include <pspdisplay.h>
#include <pspge.h>
#include <string.h>
#include "gfx.h"
#include "font8x8_basic.h"
#include "unifont_data.h"

#define BUF_WIDTH 512
#define FRAME_BYTES (BUF_WIDTH * SCR_HEIGHT * 4)

static u32_t *vram_base;
static u32_t *draw_buf;
static int    draw_index;

void gfx_init(void)
{
    /* Uncached pointer into VRAM so CPU writes hit memory immediately */
    vram_base = (u32_t *)(0x40000000 | (u32_t)sceGeEdramGetAddr());
    sceDisplaySetMode(0, SCR_WIDTH, SCR_HEIGHT);
    sceDisplaySetFrameBuf(sceGeEdramGetAddr(), BUF_WIDTH,
                          PSP_DISPLAY_PIXEL_FORMAT_8888,
                          PSP_DISPLAY_SETBUF_NEXTFRAME);
    draw_index = 1;
    draw_buf = vram_base + (BUF_WIDTH * SCR_HEIGHT);
}

void gfx_swap(void)
{
    sceDisplayWaitVblankStart();
    /* Flip inside vblank; NEXTFRAME here would leave the old buffer on
       screen for another frame while we draw into it (tears on hardware) */
    sceDisplaySetFrameBuf((void *)((char *)sceGeEdramGetAddr() + draw_index * FRAME_BYTES),
                          BUF_WIDTH, PSP_DISPLAY_PIXEL_FORMAT_8888,
                          PSP_DISPLAY_SETBUF_IMMEDIATE);
    draw_index ^= 1;
    draw_buf = vram_base + draw_index * (BUF_WIDTH * SCR_HEIGHT);
}

void gfx_clear(u32_t color)
{
    int i;
    for (i = 0; i < BUF_WIDTH * SCR_HEIGHT; i++)
        draw_buf[i] = color;
}

void gfx_rect(int x, int y, int w, int h, u32_t color)
{
    int px, py;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > SCR_WIDTH)  w = SCR_WIDTH - x;
    if (y + h > SCR_HEIGHT) h = SCR_HEIGHT - y;
    if (w <= 0 || h <= 0) return;
    for (py = y; py < y + h; py++) {
        u32_t *row = draw_buf + py * BUF_WIDTH;
        for (px = x; px < x + w; px++)
            row[px] = color;
    }
}

static void draw_glyph(int x, int y, unsigned char c, u32_t color, int scale)
{
    int row, col, sy, sx;
    const char *glyph;
    if (c > 127) c = '?';
    glyph = font8x8_basic[c];
    for (row = 0; row < 8; row++) {
        unsigned char bits = (unsigned char)glyph[row];
        for (col = 0; col < 8; col++) {
            if (!(bits >> col & 1)) continue;
            for (sy = 0; sy < scale; sy++) {
                int py = y + row * scale + sy;
                if (py < 0 || py >= SCR_HEIGHT) continue;
                for (sx = 0; sx < scale; sx++) {
                    int px = x + col * scale + sx;
                    if (px < 0 || px >= SCR_WIDTH) continue;
                    draw_buf[py * BUF_WIDTH + px] = color;
                }
            }
        }
    }
}

void gfx_text(int x, int y, const char *s, u32_t color, int scale)
{
    while (*s) {
        unsigned char c = (unsigned char)*s++;
        if (c >= 0x80) c = '?';
        draw_glyph(x, y, c, color, scale);
        x += 8 * scale;
    }
}

int gfx_text_width(const char *s, int scale)
{
    return (int)strlen(s) * 8 * scale;
}

unsigned int utf8_next(const char **p)
{
    const unsigned char *s = (const unsigned char *)*p;
    unsigned int cp;
    int extra, i;

    if (s[0] < 0x80)       { cp = s[0];        extra = 0; }
    else if ((s[0] & 0xE0) == 0xC0) { cp = s[0] & 0x1F; extra = 1; }
    else if ((s[0] & 0xF0) == 0xE0) { cp = s[0] & 0x0F; extra = 2; }
    else if ((s[0] & 0xF8) == 0xF0) { cp = s[0] & 0x07; extra = 3; }
    else { (*p)++; return 0xFFFD; }

    for (i = 1; i <= extra; i++) {
        if ((s[i] & 0xC0) != 0x80) { (*p)++; return 0xFFFD; }
        cp = (cp << 6) | (s[i] & 0x3F);
    }
    *p += extra + 1;
    return cp;
}

static const UfGlyph *uf_lookup(unsigned int cp)
{
    int lo = 0, hi = uf_count - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (uf_glyphs[mid].cp == cp) return &uf_glyphs[mid];
        if (uf_glyphs[mid].cp < cp) lo = mid + 1;
        else hi = mid - 1;
    }
    return NULL;
}

int uf_advance(unsigned int cp)
{
    const UfGlyph *g;
    if (cp > 0xFFFF) return 16;
    g = uf_lookup(cp);
    if (g) return g->w;
    return cp >= 0x2E80 ? 16 : 8;
}

static void put_px_scaled(int x, int y, u32_t color, int scale)
{
    int sx, sy;
    for (sy = 0; sy < scale; sy++) {
        int py = y + sy;
        if (py < 0 || py >= SCR_HEIGHT) continue;
        for (sx = 0; sx < scale; sx++) {
            int px = x + sx;
            if (px < 0 || px >= SCR_WIDTH) continue;
            draw_buf[py * BUF_WIDTH + px] = color;
        }
    }
}

static int draw_uglyph(int x, int y, unsigned int cp, u32_t color, int scale)
{
    const UfGlyph *g = cp <= 0xFFFF ? uf_lookup(cp) : NULL;
    int row, col;

    if (!g) {
        /* tofu box */
        int w = (cp >= 0x2E80 ? 16 : 8) * scale;
        gfx_rect(x + scale, y + scale, w - 2 * scale, scale, color);
        gfx_rect(x + scale, y + 14 * scale, w - 2 * scale, scale, color);
        gfx_rect(x + scale, y + scale, scale, 14 * scale, color);
        gfx_rect(x + w - 2 * scale, y + scale, scale, 14 * scale, color);
        return w;
    }
    for (row = 0; row < 16; row++) {
        unsigned int bits;
        if (g->w == 8)
            bits = g->rows[row] << 8;
        else
            bits = (g->rows[row * 2] << 8) | g->rows[row * 2 + 1];
        for (col = 0; col < g->w; col++) {
            if (bits & (0x8000u >> col))
                put_px_scaled(x + col * scale, y + row * scale, color, scale);
        }
    }
    return g->w * scale;
}

void gfx_utext(int x, int y, const char *s, int nbytes, u32_t color, int scale)
{
    const char *end = nbytes < 0 ? s + strlen(s) : s + nbytes;
    while (s < end && *s) {
        unsigned int cp = utf8_next(&s);
        if (cp == '\r' || cp == '\n') continue;
        x += draw_uglyph(x, y, cp, color, scale);
    }
}

int gfx_utext_width(const char *s, int nbytes, int scale)
{
    const char *end = nbytes < 0 ? s + strlen(s) : s + nbytes;
    int w = 0;
    while (s < end && *s) {
        unsigned int cp = utf8_next(&s);
        if (cp == '\r' || cp == '\n') continue;
        w += uf_advance(cp) * scale;
    }
    return w;
}
