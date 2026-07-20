#ifndef GFX_H
#define GFX_H

typedef unsigned int u32_t;

#define SCR_WIDTH  480
#define SCR_HEIGHT 272

/* Colors are 0xAABBGGRR (ABGR8888) */
#define RGB(r, g, b) (0xFF000000u | ((u32_t)(b) << 16) | ((u32_t)(g) << 8) | (u32_t)(r))

void gfx_init(void);
void gfx_swap(void);
void gfx_clear(u32_t color);
void gfx_rect(int x, int y, int w, int h, u32_t color);
void gfx_text(int x, int y, const char *s, u32_t color, int scale);
int  gfx_text_width(const char *s, int scale);

/* Unifont face; nbytes -1 for the whole string */
void gfx_utext(int x, int y, const char *s, int nbytes, u32_t color, int scale);
int  gfx_utext_width(const char *s, int nbytes, int scale);

/* advances *p; bad bytes yield U+FFFD */
unsigned int utf8_next(const char **p);
int uf_advance(unsigned int cp);

#endif
