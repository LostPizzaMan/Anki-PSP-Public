#include <time.h>
#include "srs.h"

static const unsigned int learn_steps[] = { 60, 600 };
#define N_LEARN_STEPS 2
#define RELEARN_SECS  600
#define LEARN_AHEAD   3600
#define MAX_IVL_DAYS  36500

unsigned int srs_now(void)
{
    return (unsigned int)time(NULL);
}

int srs_today(void)
{
    return (int)(time(NULL) / 86400);
}

int srs_is_due(const Card *c, unsigned int now)
{
    switch (c->state) {
    case CARD_REVIEW:
        return c->due <= now;
    case CARD_LEARN:
    case CARD_RELEARN:
        return c->due <= now + LEARN_AHEAD;
    }
    return 0;
}

static int review_next_days(const Card *c, int grade)
{
    int ivl = c->interval < 1 ? 1 : c->interval;
    int next;

    switch (grade) {
    case GRADE_HARD: next = (int)(ivl * 1.2f + 0.5f); break;
    case GRADE_GOOD: next = (int)(ivl * c->ef + 0.5f); break;
    default:         next = (int)(ivl * c->ef * 1.3f + 0.5f); break; /* EASY */
    }
    if (next <= ivl) next = ivl + 1;
    if (next > MAX_IVL_DAYS) next = MAX_IVL_DAYS;
    return next;
}

unsigned int srs_preview(const Card *c, int grade)
{
    int state = c->state == CARD_NEW ? CARD_LEARN : c->state;
    int step = c->state == CARD_NEW ? 0 : c->step;

    if (state == CARD_LEARN) {
        switch (grade) {
        case GRADE_AGAIN: return learn_steps[0];
        case GRADE_HARD:  return learn_steps[step];
        case GRADE_GOOD:  return step + 1 >= N_LEARN_STEPS
                              ? 86400u : learn_steps[step + 1];
        default:          return 4 * 86400u; /* EASY */
        }
    }
    if (state == CARD_RELEARN) {
        unsigned int ivl = c->interval < 1 ? 1 : (unsigned int)c->interval;
        switch (grade) {
        case GRADE_AGAIN:
        case GRADE_HARD:  return RELEARN_SECS;
        case GRADE_GOOD:  return ivl * 86400u;
        default:          return (ivl + 1) * 86400u; /* EASY */
        }
    }
    if (grade == GRADE_AGAIN) return RELEARN_SECS;
    return (unsigned int)review_next_days(c, grade) * 86400u;
}

static void graduate(Card *c, int days, unsigned int now)
{
    c->state = CARD_REVIEW;
    c->step = 0;
    c->interval = days > MAX_IVL_DAYS ? MAX_IVL_DAYS : days;
    c->due = (now / 86400 + (unsigned int)c->interval) * 86400u;
}

void srs_answer(Card *c, int grade, unsigned int now)
{
    if (c->state == CARD_NEW) {
        c->state = CARD_LEARN;
        c->step = 0;
    }

    switch (c->state) {
    case CARD_LEARN:
        switch (grade) {
        case GRADE_AGAIN:
            c->step = 0;
            c->due = now + learn_steps[0];
            break;
        case GRADE_HARD:
            c->due = now + learn_steps[c->step];
            break;
        case GRADE_GOOD:
            c->step++;
            if (c->step >= N_LEARN_STEPS) {
                graduate(c, 1, now);
                c->reps = 1;
            } else {
                c->due = now + learn_steps[c->step];
            }
            break;
        case GRADE_EASY:
            graduate(c, 4, now);
            c->reps = 1;
            break;
        }
        break;

    case CARD_RELEARN:
        switch (grade) {
        case GRADE_AGAIN:
        case GRADE_HARD:
            c->due = now + RELEARN_SECS;
            break;
        case GRADE_GOOD:
            graduate(c, c->interval < 1 ? 1 : c->interval, now);
            c->reps = 1;
            break;
        case GRADE_EASY:
            graduate(c, (c->interval < 1 ? 1 : c->interval) + 1, now);
            c->reps = 1;
            break;
        }
        break;

    case CARD_REVIEW:
        if (grade == GRADE_AGAIN) {
            c->lapses++;
            c->reps = 0;
            c->ef -= 0.20f;
            c->interval = c->interval / 2 < 1 ? 1 : c->interval / 2;
            c->state = CARD_RELEARN;
            c->step = 0;
            c->due = now + RELEARN_SECS;
        } else {
            c->reps++;
            c->interval = review_next_days(c, grade);
            c->due = (now / 86400 + (unsigned int)c->interval) * 86400u;
            if (grade == GRADE_HARD) c->ef -= 0.15f;
            if (grade == GRADE_EASY) c->ef += 0.15f;
        }
        break;
    }
    if (c->ef < 1.3f) c->ef = 1.3f;
}
