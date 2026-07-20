#include <pspiofilemgr.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "deck.h"

unsigned int fnv1a(const char *s)
{
    unsigned int h = 2166136261u;
    while (*s) {
        h ^= (unsigned char)*s++;
        h *= 16777619u;
    }
    return h;
}

int deck_scan(const char *dir, char names[MAX_DECKS][64], char paths[MAX_DECKS][256])
{
    SceUID d;
    SceIoDirent entry;
    int count = 0;

    d = sceIoDopen(dir);
    if (d < 0) return 0;

    memset(&entry, 0, sizeof(entry));
    while (count < MAX_DECKS && sceIoDread(d, &entry) > 0) {
        const char *fn = entry.d_name;
        size_t len = strlen(fn);
        if (len > 4 && strcmp(fn + len - 4, ".txt") == 0) {
            size_t base = len - 4;
            if (base > 63) base = 63;
            memcpy(names[count], fn, base);
            names[count][base] = '\0';
            snprintf(paths[count], 256, "%s/%s", dir, fn);
            count++;
        }
        memset(&entry, 0, sizeof(entry));
    }
    sceIoDclose(d);
    return count;
}

static char *dupstr(const char *s)
{
    size_t n = strlen(s) + 1;
    char *p = malloc(n);
    if (p) memcpy(p, s, n);
    return p;
}

int deck_load(Deck *d, const char *path, const char *name)
{
    FILE *f;
    long size;
    char *buf, *line, *next;
    int cap = 64;

    memset(d, 0, sizeof(*d));
    strncpy(d->name, name, sizeof(d->name) - 1);
    strncpy(d->path, path, sizeof(d->path) - 1);

    f = fopen(path, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END);
    size = ftell(f);
    fseek(f, 0, SEEK_SET);
    buf = malloc(size + 1);
    if (!buf) { fclose(f); return -1; }
    fread(buf, 1, size, f);
    buf[size] = '\0';
    fclose(f);

    line = buf;
    /* skip UTF-8 BOM if the editor wrote one */
    if (size >= 3 && (unsigned char)buf[0] == 0xEF &&
        (unsigned char)buf[1] == 0xBB && (unsigned char)buf[2] == 0xBF)
        line = buf + 3;

    d->cards = malloc(cap * sizeof(Card));
    if (!d->cards) { free(buf); return -1; }

    for (; line; line = next) {
        char *sep, *end;
        Card *c;

        next = strchr(line, '\n');
        if (next) *next++ = '\0';
        end = line + strlen(line);
        while (end > line && (end[-1] == '\r' || end[-1] == ' ')) *--end = '\0';
        while (*line == ' ') line++;
        if (*line == '\0' || *line == '#') continue;

        sep = strchr(line, '\t');
        if (!sep) sep = strchr(line, '|');
        if (!sep) continue;
        *sep = '\0';
        end = sep;
        while (end > line && end[-1] == ' ') *--end = '\0';
        sep++;
        while (*sep == ' ') sep++;
        if (*line == '\0' || *sep == '\0') continue;

        if (d->count == cap) {
            Card *grown;
            cap *= 2;
            grown = realloc(d->cards, cap * sizeof(Card));
            if (!grown) break;
            d->cards = grown;
        }
        c = &d->cards[d->count];
        memset(c, 0, sizeof(*c));
        c->front = dupstr(line);
        c->back = dupstr(sep);
        if (!c->front || !c->back) {
            free(c->front);
            free(c->back);
            break;
        }
        c->id = fnv1a(c->front);
        c->ef = 2.5f;
        c->state = CARD_NEW;
        d->count++;
    }
    free(buf);
    return 0;
}

void deck_free(Deck *d)
{
    int i;
    for (i = 0; i < d->count; i++) {
        free(d->cards[i].front);
        free(d->cards[i].back);
    }
    free(d->cards);
    d->cards = NULL;
    d->count = 0;
}
