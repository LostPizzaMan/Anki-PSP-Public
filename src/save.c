#include <stdio.h>
#include <string.h>
#include "save.h"
#include "srs.h"

#define SAVE_MAGIC "ANKIPSP2"

static void sidecar_path(const Deck *d, char *out, size_t n)
{
    size_t len;
    snprintf(out, n, "%s", d->path);
    len = strlen(out);
    if (len > 4 && strcmp(out + len - 4, ".txt") == 0)
        strcpy(out + len - 4, ".srs");
    else
        snprintf(out, n, "%s.srs", d->path);
}

void save_load(Deck *d)
{
    char path[280];
    char line[128];
    FILE *f;

    sidecar_path(d, path, sizeof(path));
    f = fopen(path, "r");
    if (!f) return;

    if (!fgets(line, sizeof(line), f)) { fclose(f); return; }
    if (strncmp(line, SAVE_MAGIC, 8) != 0) { fclose(f); return; }

    while (fgets(line, sizeof(line), f)) {
        unsigned int id, due;
        int ef1000, interval, reps, lapses, state, step;
        int i;
        if (line[0] == '@') {
            sscanf(line, "@ %d", &d->last_day);
            continue;
        }
        if (sscanf(line, "%x %d %d %d %d %u %d %d", &id, &ef1000,
                   &interval, &reps, &lapses, &due, &state, &step) != 8)
            continue;
        if (state < CARD_LEARN || state > CARD_RELEARN)
            state = CARD_REVIEW;
        for (i = 0; i < d->count; i++) {
            Card *c = &d->cards[i];
            if (c->id != id || c->state != CARD_NEW) continue;
            c->ef = ef1000 / 1000.0f;
            c->interval = interval;
            c->reps = reps;
            c->lapses = lapses;
            c->due = due;
            c->state = state;
            c->step = step;
            break;
        }
    }
    fclose(f);
}

int save_write(const Deck *d)
{
    char path[280];
    FILE *f;
    int i;

    sidecar_path(d, path, sizeof(path));
    f = fopen(path, "w");
    if (!f) return -1;
    fprintf(f, SAVE_MAGIC "\n");
    fprintf(f, "@ %d\n", srs_today());
    for (i = 0; i < d->count; i++) {
        const Card *c = &d->cards[i];
        if (c->state == CARD_NEW) continue;
        fprintf(f, "%08x %d %d %d %d %u %d %d\n",
                c->id, (int)(c->ef * 1000.0f + 0.5f),
                c->interval, c->reps, c->lapses, c->due, c->state, c->step);
    }
    fclose(f);
    return 0;
}
