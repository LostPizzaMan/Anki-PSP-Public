#ifndef UNIFONT_DATA_H
#define UNIFONT_DATA_H

/* 16 rows of 1 byte (w==8) or 2 bytes big-endian (w==16), MSB leftmost */
typedef struct {
    unsigned short cp;
    unsigned char w;
    unsigned char rows[32];
} UfGlyph;

extern const UfGlyph uf_glyphs[];
extern const int uf_count;

#endif
