#ifndef DECK_H
#define DECK_H

#define MAX_DECKS 32

enum {
    CARD_NEW     = 0,
    CARD_LEARN   = 1,
    CARD_REVIEW  = 2,
    CARD_RELEARN = 3
};

typedef struct {
    char *front;
    char *back;
    unsigned int id;   /* FNV-1a hash of front text; */
    float ef;          /* ease factor */
    int interval;      /* days (review state) */
    int reps;          /* successful reviews since last lapse */
    int lapses;
    unsigned int due;  /* seconds since Unix epoch; unset while CARD_NEW */
    int state;
    int step;
} Card;

typedef struct {
    char name[64];
    char path[256];
    Card *cards;
    int count;
    int last_day;
} Deck;

int deck_scan(const char *dir, char names[MAX_DECKS][64], char paths[MAX_DECKS][256]);
int deck_load(Deck *d, const char *path, const char *name);
void deck_free(Deck *d);

unsigned int fnv1a(const char *s);

#endif
