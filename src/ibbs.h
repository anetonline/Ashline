/* Ashline -- InterBBS score sharing through the A-Net Score Hub
 * (https://scores.a-net.online), the same hub and protocol PUMPKO uses.
 *
 * The door only appends to data/interbbs-outbox.tsv and reads the cached
 * leaderboards; the network work is done by `ashline --sync`, which the door
 * starts in the background on launch and on exit (and a sysop may also run
 * from cron or the Task Scheduler).  Hub configuration: hub/sync.json. */
#ifndef ASH_IBBS_H
#define ASH_IBBS_H

#define IBBS_GAME     "ashline"
#define IBBS_HUB      "https://scores.a-net.online"
#define IBBS_CONFIG   "hub/sync.json"
#define IBBS_OUTBOX   "data/interbbs-outbox.tsv"

/* the hub keeps two boards per game; Ashline uses them for: */
#define IBBS_PATROL   "story"     /* the best patrols */
#define IBBS_DAILY    "daily"     /* the Daily Patrol */

typedef struct { char bbs[33], player[33]; long score; } IbbsRow;

int  ibbs_enabled(void);                                    /* hub/sync.json present */
void ibbs_queue(const char *player, long score, const char *board);
int  ibbs_board(const char *board, IbbsRow *rows, int max, long *age_s);   /* cached copy */
void ibbs_spawn_sync(void);                                 /* background, never blocks */

/* command-line tools; returns the exit code, or -1 if argv isn't one */
int  ibbs_cli(int argc, char *argv[]);

#endif
