/* Ashline -- the Hall of Wardens (high scores), shared by every node. */
#ifndef ASH_SCORES_H
#define ASH_SCORES_H

#define SCORES_MAX 25

typedef struct {
    long score;
    int  tier, sector, kills, mode;
    char date[16];      /* YYYY-MM-DD */
    char name[36];
} Score;

enum { BOARD_HALL, BOARD_DAILY };              /* everyone's best patrols; Today's Patrol */
long scores_today(void);                       /* yyyymmdd, UTC */
int  scores_load(int board, Score *list);      /* returns count, best first */
int  scores_add(int board, const Score *s);    /* returns 1-based rank, 0 if it didn't place */
long scores_best_for(const char *name);        /* best listed score for this name, 0 if none */

#endif
