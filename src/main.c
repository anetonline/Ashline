/* Ashline -- a highway-combat door game for BBS systems.
 * by StingRay - A-Net Online BBS
 *
 * Entry point: OpenDoors set-up, the title/menu, the briefing pages and
 * the Hall of Wardens.  The game itself lives in game.c. */
#include "OpenDoor.h"
#include "term.h"
#include "game.h"
#include "scores.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#include <process.h>
#define getpid _getpid
#define strcasecmp _stricmp
#else
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#define ASHLINE_VERSION "1.0.2"
#define MENU_IDLE_MS    (5 * 60 * 1000)

static char g_player[36] = "Warden";
static int  g_mode = MODE_NORMAL;

/* ------------------------------------------------------------------ */
/*  DOOR32.SYS fix-ups                                                 */
/* ------------------------------------------------------------------ */
/* 1. Some BBS packages (Synchronet with standard I/O among them) write a
 *    negative handle to mean "use stdio".  OpenDoors treats any non-zero
 *    handle as a real socket or port, so it would talk to handle -1 (a
 *    silent black screen) or refuse to start.  Lines 1-2 become 0 / 0.
 * 2. On Windows, comm type 0 (a local session) still carries a baud rate,
 *    which makes OpenDoors try to open a serial port and quit with "Unable
 *    to access serial port".  Line 3 becomes 0, which OpenDoors reads as a
 *    local session.
 * A real socket or port handle (always >= 0) is never touched.  The
 * BBS's own file is left alone; OpenDoors is handed a copy with a short
 * name, because od_control.info_path is only 60 bytes. */
static char g_fixed_drop[64];

/* Only a file named *door32.sys is ever rewritten: a DOOR.SYS starts with
   "COM0:", which also reads as 0, and turning it into a DOOR32.SYS copy
   made the door quit at once (errorlevel 3) on Windows. */
static int is_door32(const char *path)
{
    size_t n = strlen(path);
    return n >= 10 && strcasecmp(path + n - 10, "door32.sys") == 0;
}

static void fix_drop_file(int argc, char *argv[])
{
    int i;
    for (i = 1; i < argc - 1; i++) {
        if (strcasecmp(argv[i], "-D") == 0 || strcasecmp(argv[i], "-DROPFILE") == 0) {
            FILE *in = fopen(argv[i + 1], "r"), *out;
            char line[256], l1[64] = "", l2[64] = "";
            int n = 0, neg, local_win = 0;
            if (!in) return;
            if (!is_door32(argv[i + 1])) { fclose(in); return; }
            if (!fgets(l1, sizeof l1, in) || !fgets(l2, sizeof l2, in)) { fclose(in); return; }
            neg = atoi(l2) < 0;
#ifdef _WIN32
            local_win = neg || atoi(l1) == 0;
#endif
            if (!neg && !local_win) { fclose(in); return; }
            rewind(in);
#ifdef _WIN32
            snprintf(g_fixed_drop, sizeof g_fixed_drop, "od%ddoor32.sys", (int)getpid());
#else
            snprintf(g_fixed_drop, sizeof g_fixed_drop, "/tmp/od%ddoor32.sys", (int)getpid());
#endif
            out = fopen(g_fixed_drop, "w");
            if (!out) { fclose(in); g_fixed_drop[0] = '\0'; return; }
            while (fgets(line, sizeof line, in)) {
                n++;
                if (n <= 2) fputs(neg ? "0\n" : line, out);
                else if (n == 3 && local_win) fputs("0\n", out);
                else fputs(line, out);
            }
            fclose(in); fclose(out);
            argv[i + 1] = g_fixed_drop;
            return;
        }
    }
}

/* ------------------------------------------------------------------ */
/*  Title logo: a 5x5 pixel font, each pixel a 2-column block, with a  */
/*  drop shadow.  76 columns wide, 6 rows tall.                        */
/* ------------------------------------------------------------------ */
static const char *const LOGO_FONT[7][5] = {
    { ".###.", "#...#", "#####", "#...#", "#...#" },   /* A */
    { ".####", "#....", ".###.", "....#", "####." },   /* S */
    { "#...#", "#...#", "#####", "#...#", "#...#" },   /* H */
    { "#....", "#....", "#....", "#....", "#####" },   /* L */
    { "#####", "..#..", "..#..", "..#..", "#####" },   /* I */
    { "#...#", "##..#", "#.#.#", "#..##", "#...#" },   /* N */
    { "#####", "#....", "####.", "#....", "#####" },   /* E */
};

static int logo_pixel(int col, int row)      /* col/row in pixel units */
{
    int letter = col / 11, px = (col % 11) / 2;
    if (col < 0 || row < 0 || row > 4 || letter > 6 || (col % 11) >= 10) return 0;
    return LOGO_FONT[letter][row][px] == '#';
}

static void draw_logo(int y)
{
    static const int shade[5] = { YELLOW, YELLOW, LRED, LRED, RED };
    int row, col, x0 = 3;
    for (row = 0; row <= 5; row++)
        for (col = 0; col < 77; col++) {
            if (row < 5 && logo_pixel(col, row))
                scr_putc(x0 + col, y + row, 0xDB, ATTR(shade[row], BLACK));
            else if (logo_pixel(col - 1, row - 1))
                scr_putc(x0 + col, y + row, 0xB1, ATTR(DGRAY, BLACK));
        }
}

/* ------------------------------------------------------------------ */
/*  Small helpers                                                      */
/* ------------------------------------------------------------------ */
static int wait_key(int ms)
{
    uint64_t end = term_now() + (uint64_t)ms;
    for (;;) {
        int k;
        int64_t left = (int64_t)(end - term_now());
        if (left <= 0 || !term_online()) return KEY_NONE;
        k = term_key(left > 500 ? 500 : (int)left);
        if (k != KEY_NONE) return k;
    }
}

static void frame(const char *title)
{
    int x;
    scr_clear(ATTR(GRAY, BLACK));
    for (x = 1; x <= SCR_W; x++) { scr_putc(x, 1, 0xDC, ATTR(RED, BLACK)); scr_putc(x, 23, 0xDF, ATTR(RED, BLACK)); }
    scr_put(3, 1, "\xDC\xDC ASHLINE \xDC\xDC", ATTR(YELLOW, BLACK));
    if (title) scr_printf(SCR_W - (int)strlen(title) - 3, 1, ATTR(WHITE, BLACK), " %s ", title);
}

/* wrap `text` (paragraphs separated by \n) into `width` columns */
static int wrap(const char *text, int width, char lines[][82], int max)
{
    int n = 0;
    const char *p = text;
    while (*p && n < max) {
        int len = 0, brk = -1;
        while (p[len] && p[len] != '\n' && len < width) { if (p[len] == ' ') brk = len; len++; }
        if (p[len] && p[len] != '\n' && brk > 0) len = brk;
        memcpy(lines[n], p, (size_t)len); lines[n][len] = '\0';
        n++;
        p += len;
        if (*p == ' ' || *p == '\n') p++;
    }
    return n;
}

/* ------------------------------------------------------------------ */
/*  Briefing                                                           */
/* ------------------------------------------------------------------ */
static const char *BRIEF[] = {
    "THE ASHLINE\n"
    "The fires took the interior years ago. One highway still crosses the burn: the Ashline. Fuel, medicine and seed move along it in convoys, and the Cinder Gangs want every drop.\n"
    "\n"
    "You drive a Warden rig - armored, fast, with a nose cannon. Your job is to keep the road open: clear out the gangs, leave the civilian traffic alone, and bring down the Juggernaut war-rig that guards the end of every sector.\n"
    "\n"
    "CONTROLS\n"
    "  Left / Right (or A D, 4 6)   steer\n"
    "  Up / Down    (or W S, 8 2)   throttle up / brake\n"
    "  Space or F                   nose cannon\n"
    "  X or Enter                   use your selected special\n"
    "  Z                            choose the next special\n"
    "  P                            pause\n"
    "  Q                            abandon the patrol (your score still counts)\n",

    "THE CINDER GANGS\n"
    "  Scrapper    red bike        Comes up from behind, often in pairs, and\n"
    "                              swipes at your sides.\n"
    "  Ram         brown truck     Pulls alongside, then slams into you.\n"
    "                              Keep moving.\n"
    "  Spitter     purple buggy    Sits up ahead and fires back down the road.\n"
    "  Hauler      green armor     Slow and tough. Always carries supplies -\n"
    "                              break it open.\n"
    "  Wasp        yellow drone    Flies over everything and drops mines.\n"
    "  Juggernaut  war-rig         The sector boss: turrets, mines and a garage\n"
    "                              full of bikes.\n"
    "\n"
    "CIVILIANS\n"
    "  Blue, green, white and gray cars are just people trying to get home.\n"
    "  Hitting one costs 500 points and breaks your chain.\n",

    "THE ROAD\n"
    "  Sector 1  DUSTBOWL     Wide desert road. Driving in the dust grinds your\n"
    "                         armor down.\n"
    "  Sector 2  RUST CITY    Walls and median barriers. Hitting them hurts.\n"
    "  Sector 3  SPILLWAY     A narrow bridge. Over the rail and you're swimming.\n"
    "  Sector 4  BLACKPINE    Night forest, tight curves, trees that don't move.\n"
    "  After Blackpine the run starts again one tier hotter: tougher gangs and\n"
    "  more points for everything.\n"
    "\n"
    "SUPPLIES\n"
    "  Airdrops float down onto the road ahead. Drive over a crate to grab it.\n"
    "    F  fuel +40        +  armor +30        S  shield (soaks 40 damage)\n"
    "    R  rockets +4      C  caltrops +3      E  EMP +1        N  nitro +1\n"
    "  Haulers always drop a crate when you break them open.\n",

    "SPECIALS\n"
    "  Rockets     Home in on the nearest gang vehicle ahead and splash\n"
    "              anything close to it.\n"
    "  Caltrops    Dropped behind you. Anything that runs over them spins out.\n"
    "  EMP         Stuns every gang vehicle on screen and wipes out their shots.\n"
    "  Nitro       Three seconds of top speed. Anything you hit takes the damage.\n"
    "  Vehicles that spin off the road are wrecked - and worth a bonus.\n"
    "\n"
    "KEEP AN EYE ON\n"
    "  FUEL    Burns as you drive. Run dry and you lose a rig.\n"
    "  HEAT    The cannon overheats if you hold the trigger. Use short bursts.\n"
    "  CHAIN   Kills close together multiply their points, up to x8.\n"
    "  SPEED   Faster driving scores more distance points.\n"
    "  Each sector you clear fills the tank and repairs 50 armor.\n",
};

static void show_briefing(void)
{
    int page = 0, pages = (int)(sizeof BRIEF / sizeof BRIEF[0]);
    while (page < pages) {
        char lines[24][82];
        int n = wrap(BRIEF[page], 76, lines, 20), i, k;
        char foot[60];
        frame("BRIEFING");
        for (i = 0; i < n; i++) {
            int heading = lines[i][0] >= 'A' && lines[i][0] <= 'Z' && lines[i][1] >= 'A' && lines[i][1] <= 'Z' &&
                          strchr(lines[i], '.') == NULL && strchr(lines[i], ',') == NULL && strlen(lines[i]) < 30;
            scr_put(4, 3 + i, lines[i], heading ? ATTR(YELLOW, BLACK) : ATTR(GRAY, BLACK));
        }
        snprintf(foot, sizeof foot, "Page %d of %d  -  any key: next   Q: back", page + 1, pages);
        scr_center(24, foot, ATTR(DGRAY, BLACK));
        scr_flush();
        k = wait_key(MENU_IDLE_MS);
        if (k == KEY_NONE || k == 'Q' || k == KEY_ESC) return;
        if ((k == KEY_LEFT || k == KEY_UP) && page > 0) page--;
        else page++;
    }
}

/* ------------------------------------------------------------------ */
/*  Hall of Wardens                                                    */
/* ------------------------------------------------------------------ */
static void draw_score_rows(const Score *list, int n, int y, int count, int highlight)
{
    int i;
    for (i = 0; i < count && i < n; i++) {
        uint8_t a = i + 1 == highlight ? ATTR(BLACK, CYAN) : i == 0 ? ATTR(YELLOW, BLACK) : i < 3 ? ATTR(WHITE, BLACK) : ATTR(GRAY, BLACK);
        char reached[16];
        snprintf(reached, sizeof reached, "  %d-%d", list[i].tier, list[i].sector);
        scr_printf(4, y + i, a, "%2d  %-24.24s %10ld  %-7s %5d   %-6s  %-10s",
                   i + 1, list[i].name, list[i].score, reached,
                   list[i].kills, mode_name(list[i].mode), list[i].date);
    }
}

static void show_hall(int highlight)
{
    Score list[SCORES_MAX];
    int n = scores_load(list);
    frame("HALL OF WARDENS");
    scr_put(4, 3, "##  WARDEN                        SCORE  REACHED KILLS   MODE    DATE      ", ATTR(DGRAY, BLACK));
    if (!n) scr_center(10, "No wardens yet. The road is waiting.", ATTR(GRAY, BLACK));
    draw_score_rows(list, n, 4, 19, highlight);
    scr_center(24, "Press any key", ATTR(DGRAY, BLACK));
    scr_flush();
    wait_key(MENU_IDLE_MS);
}

/* ------------------------------------------------------------------ */
/*  After a patrol                                                     */
/* ------------------------------------------------------------------ */
static void after_patrol(const GameResult *r)
{
    Score s;
    int rank = 0, x = 7, y = 6, w = 46;
    char line[80];
    memset(&s, 0, sizeof s);
    s.score = r->score; s.tier = r->tier; s.sector = r->sector; s.kills = r->kills; s.mode = g_mode;
    snprintf(s.name, sizeof s.name, "%s", g_player);
    if (r->score > 0) rank = scores_add(&s);
    if (r->hangup) return;

    scr_fill(x, y, w, 12, ' ', ATTR(WHITE, BLUE));
    scr_box(x, y, w, 12, ATTR(YELLOW, BLUE), r->quit ? "PATROL ABANDONED" : "PATROL ENDED");
    scr_printf(x + 4, y + 2, ATTR(WHITE, BLUE),  "Final score     %ld", r->score);
    scr_printf(x + 4, y + 3, ATTR(GRAY, BLUE),   "Reached         sector %d-%d (%s)", r->tier, r->sector, sector_name(r->sector));
    scr_printf(x + 4, y + 4, ATTR(GRAY, BLUE),   "Gang kills      %d", r->kills);
    scr_printf(x + 4, y + 5, ATTR(GRAY, BLUE),   "Juggernauts     %d", r->bosses);
    scr_printf(x + 4, y + 6, ATTR(GRAY, BLUE),   "Road covered    %ld km", r->distance / 40);
    if (rank == 1) snprintf(line, sizeof line, "NEW TOP WARDEN!  #1 in the Hall");
    else if (rank) snprintf(line, sizeof line, "You placed #%d in the Hall of Wardens", rank);
    else snprintf(line, sizeof line, "The Hall wasn't reached this time.");
    scr_put(x + 4, y + 8, line, rank ? ATTR(YELLOW, BLUE) : ATTR(GRAY, BLUE));
    scr_put(x + 4, y + 10, "Press any key", ATTR(LCYAN, BLUE));
    scr_flush();
    term_sleep(900);                   /* don't let a held fire key skip this */
    while (term_key(0) != KEY_NONE) { }
    wait_key(60000);
    if (rank) show_hall(rank);
}

/* ------------------------------------------------------------------ */
/*  Title / menu                                                       */
/* ------------------------------------------------------------------ */
enum { M_START, M_MODE, M_BRIEF, M_HALL, M_QUIT, M_COUNT };

static void draw_title(int sel)
{
    static const char *items[M_COUNT] = { "Start a patrol", "Difficulty", "Briefing - how to play", "Hall of Wardens", "Leave the Ashline" };
    static const char hot[M_COUNT] = { 'S', 'D', 'B', 'H', 'Q' };
    Score list[SCORES_MAX];
    int n = scores_load(list), i, x;
    long best = scores_best_for(g_player);
    char buf[80];

    scr_clear(ATTR(GRAY, BLACK));
    for (x = 1; x <= SCR_W; x++) scr_putc(x, 1, 0xDC, ATTR(RED, BLACK));
    draw_logo(2);
    scr_center(8, "H I G H W A Y   I N T E R D I C T I O N", ATTR(BROWN, BLACK));

    scr_box(4, 10, 34, 9, ATTR(RED, BLACK), "PATROL");
    for (i = 0; i < M_COUNT; i++) {
        uint8_t a = i == sel ? ATTR(BLACK, CYAN) : ATTR(GRAY, BLACK);
        if (i == M_MODE) snprintf(buf, sizeof buf, " %c  %s: %-6s ", hot[i], items[i], mode_name(g_mode));
        else snprintf(buf, sizeof buf, " %c  %-26s", hot[i], items[i]);
        scr_put(6, 12 + i, buf, a);
        scr_putc(7, 12 + i, (unsigned char)hot[i], i == sel ? ATTR(BLACK, CYAN) : ATTR(YELLOW, BLACK));
    }

    scr_box(41, 10, 37, 9, ATTR(RED, BLACK), "TOP WARDENS");
    if (!n) scr_put(44, 13, "No wardens yet. Be the first.", ATTR(DGRAY, BLACK));
    for (i = 0; i < n && i < 7; i++)
        scr_printf(43, 11 + i, i == 0 ? ATTR(YELLOW, BLACK) : ATTR(GRAY, BLACK), "%d %-20.20s %10ld", i + 1, list[i].name, list[i].score);

    snprintf(buf, sizeof buf, "Welcome, %s.", g_player);
    scr_put(5, 20, buf, ATTR(WHITE, BLACK));
    if (best) scr_printf(5 + (int)strlen(buf) + 2, 20, ATTR(GRAY, BLACK), "Your best: %ld", best);
    scr_put(5, 21, "Arrows + Enter, or press a letter.", ATTR(DGRAY, BLACK));
    for (x = 1; x <= SCR_W; x++) scr_putc(x, 23, 0xDF, ATTR(RED, BLACK));
    scr_printf(3, 24, ATTR(DGRAY, BLACK), "Ashline v%s  by StingRay - A-Net Online BBS", ASHLINE_VERSION);
}

static void title_loop(void)
{
    int sel = 0;
    for (;;) {
        int k;
        draw_title(sel);
        scr_flush();
        k = wait_key(MENU_IDLE_MS);
        if (k == KEY_NONE) return;                       /* idle or hung up */
        if (k == KEY_UP || k == 'W' || k == '8') sel = (sel + M_COUNT - 1) % M_COUNT;
        else if (k == KEY_DOWN || k == '2') sel = (sel + 1) % M_COUNT;
        else {
            int pick = -1;
            if (k == KEY_ENTER || k == ' ') pick = sel;
            else if (k == 'S') pick = M_START;
            else if (k == 'D' || ((k == KEY_LEFT || k == KEY_RIGHT) && sel == M_MODE)) pick = M_MODE;
            else if (k == 'B' || k == 'I') pick = M_BRIEF;
            else if (k == 'H') pick = M_HALL;
            else if (k == 'Q' || k == KEY_ESC) pick = M_QUIT;
            if (pick >= 0) sel = pick;
            switch (pick) {
                case M_START: {
                    GameResult r;
                    long hi = 0;
                    Score list[SCORES_MAX];
                    if (scores_load(list) > 0) hi = list[0].score;
                    game_run(g_mode, hi, &r);
                    after_patrol(&r);
                    if (r.hangup) return;
                    break;
                }
                case M_MODE:
                    g_mode = k == KEY_LEFT ? (g_mode + MODE_COUNT - 1) % MODE_COUNT : (g_mode + 1) % MODE_COUNT;
                    break;
                case M_BRIEF: show_briefing(); break;
                case M_HALL: show_hall(0); break;
                case M_QUIT: return;
            }
        }
        if (!term_online()) return;
    }
}

static void record_score(const GameResult *r)
{
    Score s;
    memset(&s, 0, sizeof s);
    s.score = r->score; s.tier = r->tier; s.sector = r->sector; s.kills = r->kills; s.mode = g_mode;
    snprintf(s.name, sizeof s.name, "%s", g_player);
    (void)scores_add(&s);
}

/* OpenDoors calls this on every exit, including a dropped line or an
 * expired time limit in the middle of a patrol: keep that score. */
static void before_exit(void)
{
    GameResult r;
    if (game_in_progress(&r) && r.score > 0) record_score(&r);
    term_shutdown();
}

int main(int argc, char *argv[])
{
#ifdef _WIN32
    _mkdir("data");
#else
    mkdir("data", 0755);
#endif

    fix_drop_file(argc, argv);
    od_parse_cmd_line(argc, argv);
    od_control.od_disable |= DIS_NAME_PROMPT | DIS_BPS_SETTING;
    snprintf(od_control.od_prog_name, sizeof od_control.od_prog_name, "Ashline");
    od_init();
    if (g_fixed_drop[0]) remove(g_fixed_drop);
    od_control.od_page_pausing = FALSE;
    od_set_statusline(STATUS_NONE);      /* the game uses all 24 rows of the local window too */
    od_control.od_before_exit = before_exit;

    if (od_control.user_handle[0]) snprintf(g_player, sizeof g_player, "%s", od_control.user_handle);
    else if (od_control.user_name[0]) snprintf(g_player, sizeof g_player, "%s", od_control.user_name);

    if (!od_control.user_ansi && !od_control.user_avatar && !od_control.user_rip) {
        od_disp_str("\r\nAshline needs an ANSI terminal (80x24).\r\n"
                    "Press C to try anyway, any other key to go back.\r\n");
        if ((od_get_key(TRUE) | 0x20) != 'c') od_exit(0, FALSE);
    }

    term_init();
    title_loop();
    od_exit(0, FALSE);
    return 0;
}
