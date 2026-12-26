/* Ashline -- the Hall of Wardens.
 *
 * data/scores.txt holds one entry per line:
 *     score|tier|sector|kills|mode|date|name
 * It is rewritten through a temporary file that takes its place in one step,
 * so a node that reads it while another node is saving never sees half a
 * file, and under a lock, so two patrols ending together both count.
 *
 * data/today.txt is the same for Today's Patrol; entries of another day (UTC,
 * so that it's the same day on every BBS) don't count any more.
 *
 * The first time the door runs, the top-ten list left by the old A-Net
 * road-combat door (data/highscores.dat) is carried over, so nobody's
 * name drops off the board.  data/ashline-scores.ans is rewritten after
 * every placed score for sysops who want to show it in a bulletin. */
#include "scores.h"
#include "game.h"
#include "files.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <process.h>
#define getpid _getpid
#else
#include <unistd.h>
#endif

static const char *const SCORE_FILE[2] = { "data/scores.txt", "data/today.txt" };
#define LOCK_FILE   "data/scores.lock"
#define LEGACY_FILE "data/highscores.dat"
#define ANS_FILE    "data/ashline-scores.ans"

static void clean_name(char *dst, size_t n, const char *src)
{
    size_t i = 0;
    for (; *src && i + 1 < n; src++) {
        unsigned char c = (unsigned char)*src;
        if (c < 32 || c == 127 || c == 255 || c == '|') continue;
        dst[i++] = (char)c;
    }
    dst[i] = '\0';
    while (i && dst[i - 1] == ' ') dst[--i] = '\0';
    if (!dst[0]) snprintf(dst, n, "Unknown Warden");
}

static int cmp_score(const void *a, const void *b)
{
    long x = ((const Score *)a)->score, y = ((const Score *)b)->score;
    return x < y ? 1 : x > y ? -1 : 0;
}

static int write_list(int board, const Score *list, int n)
{
    char tmp[64];
    FILE *f;
    int i;
    make_dir("data");
    snprintf(tmp, sizeof tmp, "data/scores.%d.tmp", (int)getpid());
    f = fopen(tmp, "w");
    if (!f) return 0;
    for (i = 0; i < n; i++)
        fprintf(f, "%ld|%d|%d|%d|%d|%s|%s\n", list[i].score, list[i].tier, list[i].sector,
                list[i].kills, list[i].mode, list[i].date, list[i].name);
    if (fclose(f) != 0) { remove(tmp); return 0; }
    return replace_file(tmp, SCORE_FILE[board]);
}

/* Old door: fixed records of { char name[32]; long score; int env; }.
 * `long` was 4 bytes in the Windows build (40-byte records) and 8 bytes in
 * the 64-bit Linux build (48-byte records). */
static int import_legacy(Score *list)
{
    FILE *f = fopen(LEGACY_FILE, "rb");
    unsigned char rec[48];
    long size;
    int recsize, n = 0;
    if (!f) return 0;
    fseek(f, 0, SEEK_END); size = ftell(f); fseek(f, 0, SEEK_SET);
    recsize = (size > 0 && size % 48 == 0 && size % 40 != 0) ? 48 : 40;
    while (n < 10 && fread(rec, 1, (size_t)recsize, f) == (size_t)recsize) {
        char raw[33];
        long sc;
        memcpy(raw, rec, 32); raw[32] = '\0';
        if (recsize == 48) {
            long long v = 0; int k;
            for (k = 7; k >= 0; k--) v = (v << 8) | rec[32 + k];
            sc = (long)v;
        } else {
            sc = (long)((unsigned long)rec[32] | ((unsigned long)rec[33] << 8) |
                        ((unsigned long)rec[34] << 16) | ((unsigned long)rec[35] << 24));
        }
        if (sc <= 0) continue;
        memset(&list[n], 0, sizeof list[n]);
        clean_name(list[n].name, sizeof list[n].name, raw);
        list[n].score = sc; list[n].tier = 1; list[n].sector = 1; list[n].mode = MODE_NORMAL;
        snprintf(list[n].date, sizeof list[n].date, "earlier");
        n++;
    }
    fclose(f);
    qsort(list, (size_t)n, sizeof *list, cmp_score);
    return n;
}

long scores_today(void)
{
    time_t t = time(NULL);
    struct tm *tm = gmtime(&t);
    return tm ? (tm->tm_year + 1900) * 10000L + (tm->tm_mon + 1) * 100L + tm->tm_mday : 20260101L;
}
static void today_text(char out[16])
{
    long d = scores_today();
    snprintf(out, 16, "%04d-%02d-%02d", (int)(d / 10000 % 10000), (int)(d / 100 % 100), (int)(d % 100));
}

/* -1: the file is there but can't be read, so it must not be written over */
static int load(int board, Score *list, int locked)
{
    FILE *f = fopen(SCORE_FILE[board], "r");
    char line[256], today[16];
    int n = 0;
    if (!f) {
        if (errno != ENOENT) return -1;
        if (board != BOARD_HALL) return 0;
        n = import_legacy(list);
        if (locked) write_list(board, list, n);   /* creating the file also marks the import as done */
        return n;
    }
    today_text(today);
    while (n < SCORES_MAX && fgets(line, sizeof line, f)) {
        Score *s = &list[n];
        char *p = line, *field[7];
        int k;
        line[strcspn(line, "\r\n")] = '\0';
        for (k = 0; k < 7; k++) {
            field[k] = p;
            if (k < 6) { p = strchr(p, '|'); if (!p) break; *p++ = '\0'; }
        }
        if (k < 6) continue;
        memset(s, 0, sizeof *s);
        s->score = atol(field[0]); s->tier = atoi(field[1]); s->sector = atoi(field[2]);
        s->kills = atoi(field[3]); s->mode = atoi(field[4]);
        snprintf(s->date, sizeof s->date, "%.11s", field[5]);
        clean_name(s->name, sizeof s->name, field[6]);
        if (s->score > 0 && (board == BOARD_HALL || !strcmp(s->date, today))) n++;
    }
    fclose(f);
    qsort(list, (size_t)n, sizeof *list, cmp_score);
    return n;
}

int scores_load(int board, Score *list)
{
    int n = load(board, list, 0);
    return n < 0 ? 0 : n;
}

static void write_ans(const Score *list, int n)
{
    FILE *f = fopen(ANS_FILE, "wb");
    int i;
    if (!f) return;
    fputs("\x1b[0m\x1b[2J\x1b[H\r\n", f);
    fputs("  \x1b[1;33m\xDC\xDC \x1b[1;37mA S H L I N E \x1b[1;33m\xDC\xDC  \x1b[0;33mHall of Wardens\r\n", f);
    fputs("  \x1b[0;31m", f);
    for (i = 0; i < 70; i++) fputc(0xC4, f);
    fputs("\r\n", f);
    fputs("  \x1b[1;30m##  WARDEN                         SCORE    REACHED  KILLS  MODE\r\n", f);
    for (i = 0; i < n && i < 15; i++)
        fprintf(f, "  %s%2d  %-26.26s %11ld      %d-%d  %5d  %s\r\n",
                i == 0 ? "\x1b[1;33m" : i < 3 ? "\x1b[1;37m" : "\x1b[0;37m",
                i + 1, list[i].name, list[i].score, list[i].tier, list[i].sector, list[i].kills,
                mode_name(list[i].mode));
    if (!n) fputs("  \x1b[0;37mNo wardens yet.  The road is waiting.\r\n", f);
    fputs("\x1b[0m\r\n", f);
    fclose(f);
}

int scores_add(int board, const Score *in)
{
    Score list[SCORES_MAX + 1];
    int n, i, rank = 0;
    void *lock;
    Score s = *in;
    time_t t = time(NULL);
    struct tm *tm = localtime(&t);
    if (s.score <= 0) return 0;
    clean_name(s.name, sizeof s.name, in->name);
    if (board == BOARD_DAILY) today_text(s.date);
    else if (tm) strftime(s.date, sizeof s.date, "%Y-%m-%d", tm);
    make_dir("data");
    lock = lock_file(LOCK_FILE);
    n = load(board, list, 1);
    if (n < 0) { unlock_file(lock); return 0; }
    list[n++] = s;
    qsort(list, (size_t)n, sizeof *list, cmp_score);
    if (n > SCORES_MAX) n = SCORES_MAX;
    for (i = 0; i < n; i++)
        if (list[i].score == s.score && strcmp(list[i].name, s.name) == 0 && strcmp(list[i].date, s.date) == 0) { rank = i + 1; break; }
    if (rank && !write_list(board, list, n)) rank = 0;
    if (rank && board == BOARD_HALL) write_ans(list, n);
    unlock_file(lock);
    return rank;
}

long scores_best_for(const char *name)
{
    Score list[SCORES_MAX];
    char clean[36];
    int n = scores_load(BOARD_HALL, list), i;
    clean_name(clean, sizeof clean, name);
    for (i = 0; i < n; i++) if (strcmp(list[i].name, clean) == 0) return list[i].score;
    return 0;
}
