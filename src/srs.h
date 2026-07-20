#ifndef SRS_H
#define SRS_H

#include "deck.h"

enum {
    GRADE_AGAIN = 0,
    GRADE_HARD  = 1,
    GRADE_GOOD  = 2,
    GRADE_EASY  = 3
};

unsigned int srs_now(void);
int srs_today(void);
int srs_is_due(const Card *c, unsigned int now);
void srs_answer(Card *c, int grade, unsigned int now);
unsigned int srs_preview(const Card *c, int grade);

#endif
