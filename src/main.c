#include <pspkernel.h>
#include <pspdisplay.h>
#include <pspctrl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gfx.h"
#include "deck.h"
#include "srs.h"
#include "save.h"

PSP_MODULE_INFO("AnkiPSP", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);
PSP_HEAP_SIZE_KB(-1024);

#define MAX_NEW_PER_SESSION 20
#define MAX_LINES 12

#define COL_BG      RGB(24, 26, 32)
#define COL_BAR     RGB(40, 44, 58)
#define COL_TEXT    RGB(235, 238, 245)
#define COL_DIM     RGB(140, 146, 160)
#define COL_ACCENT  RGB(120, 180, 255)
#define COL_AGAIN   RGB(235, 95, 95)
#define COL_HARD    RGB(235, 165, 80)
#define COL_GOOD    RGB(120, 205, 120)
#define COL_EASY    RGB(110, 170, 250)

typedef enum { SCR_DECKS, SCR_FRONT, SCR_BACK, SCR_DONE } Screen;

static int running = 1;

static int exit_cb(int arg1, int arg2, void *common)
{
    running = 0;
    return 0;
}

static int cb_thread(SceSize args, void *argp)
{
    int cbid = sceKernelCreateCallback("exit_cb", exit_cb, NULL);
    sceKernelRegisterExitCallback(cbid);
    sceKernelSleepThreadCB();
    return 0;
}

static void setup_callbacks(void)
{
    int thid = sceKernelCreateThread("cb_thread", cb_thread, 0x11, 0xFA0, 0, 0);
    if (thid >= 0)
        sceKernelStartThread(thid, 0, 0);
}

typedef struct { int off, len, px; } ULine;

static int is_cjk(unsigned int cp)
{
    return (cp >= 0x3000 && cp <= 0x30FF) ||
           (cp >= 0x4E00 && cp <= 0x9FFF) ||
           (cp >= 0xFF00 && cp <= 0xFFEF);
}

/* kinsoku: characters a line must not start with */
static int no_break_before(unsigned int cp)
{
    switch (cp) {
    case 0x3001: case 0x3002: case 0x300D: case 0x300F: case 0x3011:
    case 0x30FB: case 0x30FC: case 0xFF01: case 0xFF09: case 0xFF0C:
    case 0xFF0E: case 0xFF1F:
    case ')': case ',': case '.': case '!': case '?': case ';': case ':':
        return 1;
    }
    return 0;
}

static int uwrap(const char *s, int max_px, int scale, ULine *lines, int max_lines)
{
    const char *p = s;
    int n = 0;

    while (*p && n < max_lines) {
        const char *start = p, *q = p;
        const char *end = NULL, *resume = NULL;
        const char *bk_end = NULL, *bk_resume = NULL;
        int px = 0, bk_px = 0, end_px = 0;

        while (*q) {
            const char *ch = q;
            unsigned int cp = utf8_next(&q);
            int adv;

            if (cp == '\n') { end = ch; resume = q; end_px = px; break; }
            adv = uf_advance(cp) * scale;
            if (px + adv > max_px && px > 0) {
                if (bk_end) { end = bk_end; resume = bk_resume; end_px = bk_px; }
                else        { end = ch; resume = ch; end_px = px; }
                break;
            }
            px += adv;

            if (cp == ' ') {
                bk_end = ch; bk_resume = q; bk_px = px - adv;
            } else if (is_cjk(cp)) {
                const char *t = q;
                unsigned int nc = *t ? utf8_next(&t) : 0;
                if (!no_break_before(nc)) { bk_end = q; bk_resume = q; bk_px = px; }
            }
        }
        if (!end) { end = q; resume = q; end_px = px; }

        lines[n].off = (int)(start - s);
        lines[n].len = (int)(end - start);
        lines[n].px = end_px;
        n++;
        p = resume;
        while (*p == ' ') p++;
    }
    return n;
}

static void draw_centered_ulines(const char *s, const ULine *lines, int n,
                                 int y, int scale, unsigned int color)
{
    int i, lh = 16 * scale + 4;
    for (i = 0; i < n; i++)
        gfx_utext((SCR_WIDTH - lines[i].px) / 2, y + i * lh,
                  s + lines[i].off, lines[i].len, color, scale);
}

typedef struct {
    Deck deck;
    int *queue; /* ring buffer of card indices; each card at most once */
    int qhead, qlen, qcap;
    int reviewed;
    int new_in_session;
} Session;

static void queue_push(Session *s, int idx)
{
    s->queue[(s->qhead + s->qlen) % s->qcap] = idx;
    s->qlen++;
}

static int queue_pop(Session *s)
{
    int idx = s->queue[s->qhead];
    s->qhead = (s->qhead + 1) % s->qcap;
    s->qlen--;
    return idx;
}

static int session_start(Session *s, const char *path, const char *name)
{
    int i, new_added = 0;
    unsigned int now = srs_now();

    memset(s, 0, sizeof(*s));
    if (deck_load(&s->deck, path, name) != 0)
        return -1;
    save_load(&s->deck);

    s->qcap = s->deck.count + 1;
    s->queue = malloc(s->qcap * sizeof(int));
    if (!s->queue) { deck_free(&s->deck); return -1; }

    for (i = 0; i < s->deck.count; i++)
        if (srs_is_due(&s->deck.cards[i], now))
            queue_push(s, i);
    for (i = 0; i < s->deck.count && new_added < MAX_NEW_PER_SESSION; i++)
        if (s->deck.cards[i].state == CARD_NEW) {
            queue_push(s, i);
            new_added++;
        }
    s->new_in_session = new_added;
    return 0;
}

static void session_end(Session *s)
{
    save_write(&s->deck);
    deck_free(&s->deck);
    free(s->queue);
    s->queue = NULL;
}

static void draw_frame_chrome(const char *title, const char *right, const char *footer)
{
    gfx_clear(COL_BG);
    gfx_rect(0, 0, SCR_WIDTH, 22, COL_BAR);
    gfx_text(10, 7, title, COL_TEXT, 1);
    if (right)
        gfx_text(SCR_WIDTH - 10 - gfx_text_width(right, 1), 7, right, COL_DIM, 1);
    gfx_rect(0, SCR_HEIGHT - 26, SCR_WIDTH, 26, COL_BAR);
    if (footer)
        gfx_text(10, SCR_HEIGHT - 17, footer, COL_DIM, 1);
}

static int deck_new_count[MAX_DECKS], deck_due_count[MAX_DECKS];
static int clock_back_days;

static void refresh_counts(char names[MAX_DECKS][64], char paths[MAX_DECKS][256], int count)
{
    int i, j, today = srs_today(), last = 0;
    unsigned int now = srs_now();
    for (i = 0; i < count; i++) {
        Deck d;
        deck_new_count[i] = deck_due_count[i] = 0;
        if (deck_load(&d, paths[i], names[i]) != 0) continue;
        save_load(&d);
        if (d.last_day > last) last = d.last_day;
        for (j = 0; j < d.count; j++) {
            if (d.cards[j].state == CARD_NEW) deck_new_count[i]++;
            else if (srs_is_due(&d.cards[j], now)) deck_due_count[i]++;
        }
        deck_free(&d);
    }
    clock_back_days = last > today ? last - today : 0;
}

static void draw_deck_list(char names[MAX_DECKS][64], int count, int sel)
{
    int i, first = 0, visible = 10;
    char buf[80];

    draw_frame_chrome("Anki PSP", "spaced repetition", "UP/DOWN Select   X Open   HOME Quit");
    if (count == 0) {
        gfx_text(40, 110, "No decks found.", COL_TEXT, 2);
        gfx_text(40, 140, "Put .txt files in the decks/ folder:", COL_DIM, 1);
        gfx_text(40, 154, "one card per line, front|back", COL_DIM, 1);
        return;
    }
    gfx_text(24, 32, "DECKS", COL_ACCENT, 1);
    if (clock_back_days > 0) {
        snprintf(buf, sizeof(buf), "! clock is %dd behind - check date/time",
                 clock_back_days);
        gfx_text(SCR_WIDTH - 24 - gfx_text_width(buf, 1), 32, buf, COL_AGAIN, 1);
    }
    if (sel >= visible) first = sel - visible + 1;
    for (i = first; i < count && i - first < visible; i++) {
        int y = 48 + (i - first) * 19;
        if (i == sel) {
            gfx_rect(16, y - 3, SCR_WIDTH - 32, 17, COL_BAR);
            gfx_text(24, y, ">", COL_ACCENT, 1);
        }
        snprintf(buf, sizeof(buf), "%s", names[i]);
        gfx_text(40, y, buf, i == sel ? COL_TEXT : COL_DIM, 1);

        if (deck_due_count[i] > 0) {
            snprintf(buf, sizeof(buf), "%d due", deck_due_count[i]);
            gfx_text(SCR_WIDTH - 120 - gfx_text_width(buf, 1), y, buf, COL_GOOD, 1);
        }
        snprintf(buf, sizeof(buf), "%4d new", deck_new_count[i]);
        gfx_text(SCR_WIDTH - 24 - gfx_text_width(buf, 1), y, buf,
                 deck_new_count[i] > 0 ? COL_DIM : COL_BAR, 1);
    }
}

static void draw_grade_hint(int x, const char *btn, const char *label,
                            const char *ivl, unsigned int color)
{
    gfx_text(x, SCR_HEIGHT - 21, btn, color, 1);
    gfx_text(x + gfx_text_width(btn, 1) + 6, SCR_HEIGHT - 21, label, COL_TEXT, 1);
    gfx_text(x + 8, SCR_HEIGHT - 11, ivl, COL_DIM, 1);
}

static void fmt_ivl(char *out, size_t n, unsigned int secs)
{
    unsigned int days = secs / 86400;
    if (secs < 60) snprintf(out, n, "now");
    else if (secs < 3600) snprintf(out, n, "%um", secs / 60);
    else if (secs < 86400) snprintf(out, n, "%uh", secs / 3600);
    else if (days < 30) snprintf(out, n, "%ud", days);
    else if (days < 365) snprintf(out, n, "%.1fmo", days / 30.0);
    else snprintf(out, n, "%.1fy", days / 365.0);
}

static void draw_review(Session *s, int card_idx, int show_back)
{
    Card *c = &s->deck.cards[card_idx];
    char right[64];
    ULine fl[MAX_LINES], bl[MAX_LINES];
    int nf = 0, nb = 0, scale, rows_cap, lh = 20, total_h = 0, y;

    snprintf(right, sizeof(right), "left %d  done %d", s->qlen + 1, s->reviewed);
    gfx_clear(COL_BG);
    gfx_rect(0, 0, SCR_WIDTH, 22, COL_BAR);
    gfx_text(10, 7, s->deck.name, COL_TEXT, 1);
    gfx_text(SCR_WIDTH - 10 - gfx_text_width(right, 1), 7, right, COL_DIM, 1);
    gfx_rect(0, SCR_HEIGHT - 26, SCR_WIDTH, 26, COL_BAR);

    for (scale = 2; scale >= 1; scale--) {
        rows_cap = scale == 2 ? 5 : 8;
        lh = 16 * scale + 4;
        nf = uwrap(c->front, SCR_WIDTH - 40, scale, fl, rows_cap);
        total_h = nf * lh;
        if (show_back) {
            int back_cap = rows_cap - nf;
            if (back_cap < 1) back_cap = 1;
            nb = uwrap(c->back, SCR_WIDTH - 40, scale, bl, back_cap);
            total_h += 16 + nb * lh;
        }
        if (total_h <= 190 || scale == 1) break;
    }

    if (!show_back) {
        y = 24 + (196 - nf * lh) / 2;
        if (y < 26) y = 26;
        draw_centered_ulines(c->front, fl, nf, y, scale, COL_TEXT);
        if (c->state == CARD_NEW)
            gfx_text(10, 30, "NEW", COL_ACCENT, 1);
        else if (c->state == CARD_LEARN || c->state == CARD_RELEARN)
            gfx_text(10, 30, "LEARN", COL_HARD, 1);
        gfx_text(10, SCR_HEIGHT - 17, "X Show answer", COL_TEXT, 1);
        gfx_text(SCR_WIDTH - 10 - gfx_text_width("SELECT Decks", 1),
                 SCR_HEIGHT - 17, "SELECT Decks", COL_DIM, 1);
    } else {
        char ivl[4][16];
        int g;

        y = 24 + (196 - total_h) / 2;
        if (y < 26) y = 26;
        draw_centered_ulines(c->front, fl, nf, y, scale, COL_DIM);
        y += nf * lh + 6;
        gfx_rect(60, y, SCR_WIDTH - 120, 1, COL_BAR);
        y += 10;
        draw_centered_ulines(c->back, bl, nb, y, scale, COL_TEXT);

        for (g = 0; g < 4; g++)
            fmt_ivl(ivl[g], sizeof(ivl[g]), srs_preview(c, g));
        draw_grade_hint(14,  "[]", "Again", ivl[0], COL_AGAIN);
        draw_grade_hint(134, "/\\", "Hard",  ivl[1], COL_HARD);
        draw_grade_hint(254, "X",  "Good",  ivl[2], COL_GOOD);
        draw_grade_hint(374, "O",  "Easy",  ivl[3], COL_EASY);
    }
}

static void draw_done(Session *s)
{
    char buf[64];
    const char *msg = s->reviewed > 0 ? "Session complete!" : "Nothing due today";
    draw_frame_chrome(s->deck.name, NULL, "X Back to decks");
    gfx_text((SCR_WIDTH - gfx_text_width(msg, 2)) / 2, 90, msg, COL_GOOD, 2);
    if (s->reviewed > 0) {
        snprintf(buf, sizeof(buf), "%d answers, %d new cards", s->reviewed, s->new_in_session);
        gfx_text((SCR_WIDTH - gfx_text_width(buf, 1)) / 2, 130, buf, COL_TEXT, 1);
    } else {
        gfx_text((SCR_WIDTH - gfx_text_width("Come back tomorrow.", 1)) / 2, 130,
                 "Come back tomorrow.", COL_DIM, 1);
    }
}

int main(void)
{
    char names[MAX_DECKS][64];
    char paths[MAX_DECKS][256];
    int deck_count, sel = 0;
    Screen screen = SCR_DECKS;
    Session sess;
    int cur_card = -1;
    SceCtrlData pad;
    unsigned int prev = 0, pressed;

    setup_callbacks();
    gfx_init();
    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_DIGITAL);

    memset(&sess, 0, sizeof(sess));
    deck_count = deck_scan("decks", names, paths);
    refresh_counts(names, paths, deck_count);

    while (running) {
        sceCtrlReadBufferPositive(&pad, 1);
        pressed = pad.Buttons & ~prev;
        prev = pad.Buttons;

        switch (screen) {
        case SCR_DECKS:
            if (deck_count > 0) {
                if (pressed & PSP_CTRL_UP)   sel = (sel + deck_count - 1) % deck_count;
                if (pressed & PSP_CTRL_DOWN) sel = (sel + 1) % deck_count;
                if (pressed & PSP_CTRL_CROSS) {
                    if (session_start(&sess, paths[sel], names[sel]) == 0) {
                        if (sess.qlen > 0) {
                            cur_card = queue_pop(&sess);
                            screen = SCR_FRONT;
                        } else {
                            screen = SCR_DONE;
                        }
                    }
                }
            }
            draw_deck_list(names, deck_count, sel);
            break;

        case SCR_FRONT:
            if (pressed & PSP_CTRL_CROSS)
                screen = SCR_BACK;
            if (pressed & PSP_CTRL_SELECT) {
                session_end(&sess);
                refresh_counts(names, paths, deck_count);
                screen = SCR_DECKS;
                break;
            }
            draw_review(&sess, cur_card, 0);
            break;

        case SCR_BACK: {
            int grade = -1;
            if (pressed & PSP_CTRL_SQUARE)   grade = GRADE_AGAIN;
            if (pressed & PSP_CTRL_TRIANGLE) grade = GRADE_HARD;
            if (pressed & PSP_CTRL_CROSS)    grade = GRADE_GOOD;
            if (pressed & PSP_CTRL_CIRCLE)   grade = GRADE_EASY;
            if (pressed & PSP_CTRL_SELECT) {
                session_end(&sess);
                refresh_counts(names, paths, deck_count);
                screen = SCR_DECKS;
                break;
            }
            if (grade >= 0) {
                Card *c = &sess.deck.cards[cur_card];
                srs_answer(c, grade, srs_now());
                sess.reviewed++;
                if (c->state == CARD_LEARN || c->state == CARD_RELEARN)
                    queue_push(&sess, cur_card);
                save_write(&sess.deck);
                if (sess.qlen > 0) {
                    cur_card = queue_pop(&sess);
                    screen = SCR_FRONT;
                } else {
                    screen = SCR_DONE;
                }
                break;
            }
            draw_review(&sess, cur_card, 1);
            break;
        }

        case SCR_DONE:
            if (pressed & (PSP_CTRL_CROSS | PSP_CTRL_SELECT)) {
                session_end(&sess);
                refresh_counts(names, paths, deck_count);
                screen = SCR_DECKS;
                break;
            }
            draw_done(&sess);
            break;
        }

        gfx_swap();
    }

    if (screen != SCR_DECKS)
        session_end(&sess);
    sceKernelExitGame();
    return 0;
}
