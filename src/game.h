/* Ashline -- one patrol (a game) from start to game over. */
#ifndef ASH_GAME_H
#define ASH_GAME_H

enum { MODE_EASY, MODE_NORMAL, MODE_HARD, MODE_COUNT };

typedef struct {
    long score;
    int  sector;      /* 1-based sector reached within the tier */
    int  tier;        /* 1 = first lap of the four sectors */
    int  kills;
    int  bosses;
    long distance;    /* rows driven */
    int  quit;        /* player abandoned the patrol */
    int  hangup;      /* caller dropped */
} GameResult;

const char *mode_name(int mode);
const char *sector_name(int sector);
void game_run(int mode, long hiscore, GameResult *res);
/* the patrol in progress, if any (used to save a score when the caller drops) */
int  game_in_progress(GameResult *res);

#endif
