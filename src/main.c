/* Ashline -- a highway-combat door game for BBS systems.
 * by StingRay - A-Net Online BBS
 *
 * Entry point: OpenDoors set-up, the title and its menu, the briefing,
 * options and the Hall of Wardens.  The game itself lives in game.c. */
#include "OpenDoor.h"
#include "term.h"
#include "game.h"
#include "scores.h"
#include "caps.h"
#include "snd.h"
#include "hd.h"
#include "prefs.h"
#include "files.h"
#include "ibbs.h"
#include "version.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#include <direct.h>
#include <process.h>
#include <io.h>
#define getpid _getpid
#define strcasecmp _stricmp
#else
#include <strings.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include "exepath.h"
#endif

#define MENU_IDLE_MS    (5 * 60 * 1000)

static char g_player[36] = "Warden";
static int  g_daily = 0;                /* the patrol under way is today's */

/* ------------------------------------------------------------------ */
/*  DOOR32.SYS fix-ups                         */
/* ------------------------------------------------------------------ */
/* 1. A negative handle (written by some BBSes for "use stdio") becomes a
 *    local/stdio session: lines 1-2 become 0 / 0.
 * 2. On Windows, comm type 0 still carries a baud rate, which makes
 *    OpenDoors try a serial port; line 3 becomes 0.
 * 3. OpenDoors keeps only 59 characters of the drop file's path, so a
 *    longer one was "Unable to read door information (drop) file": it gets
 *    a copy with a short name.
 * A real handle is never touched; OpenDoors gets a copy, not the BBS's file. */
static char g_fixed_drop[128];
#ifndef _WIN32
static char g_drop_dir[64];
#endif

/* the private copy goes as soon as OpenDoors has read it, and on any exit */
static void drop_cleanup(void)
{
    if (g_fixed_drop[0]) { remove(g_fixed_drop); g_fixed_drop[0] = 0; }
#ifndef _WIN32
    if (g_drop_dir[0]) { rmdir(g_drop_dir); g_drop_dir[0] = 0; }
#endif
}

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
            char line[256], l1[64] = "", l2[64] = "", l3[64] = "";
            int n = 0, neg, local_win = 0, no_speed, ok;
            int too_long = strlen(argv[i + 1]) >= sizeof od_control.info_path;
            if (!in) return;
            if (!is_door32(argv[i + 1])) { fclose(in); return; }
            if (!fgets(l1, sizeof l1, in) || !fgets(l2, sizeof l2, in)) { fclose(in); return; }
            if (!fgets(l3, sizeof l3, in)) l3[0] = 0;
            neg = atoi(l2) < 0;
            /* a caller on a socket whose speed is 0: OpenDoors would take that for
             * a local session, and the caller would see nothing */
            no_speed = atoi(l1) == 2 && atoi(l2) > 0 && atoi(l3) == 0;
#ifdef _WIN32
            local_win = neg || atoi(l1) == 0;
#endif
            if (!neg && !local_win && !too_long && !no_speed) { fclose(in); return; }
            rewind(in);
#ifdef _WIN32
            snprintf(g_fixed_drop, sizeof g_fixed_drop, "od%ddoor32.sys", (int)getpid());
            out = fopen(g_fixed_drop, "w");
#else
            /* a private folder and a file that must not exist yet: nothing
             * another account put in /tmp can be followed or read */
            strcpy(g_drop_dir, "/tmp/ashline-drop-XXXXXX");
            if (!mkdtemp(g_drop_dir)) { fclose(in); g_drop_dir[0] = 0; return; }
            snprintf(g_fixed_drop, sizeof g_fixed_drop, "%s/door32.sys", g_drop_dir);
            {
                int fd = open(g_fixed_drop, O_WRONLY | O_CREAT | O_EXCL, 0600);
                out = fd < 0 ? NULL : fdopen(fd, "w");
                if (fd >= 0 && !out) close(fd);
            }
#endif
            atexit(drop_cleanup);
            if (!out) { fclose(in); drop_cleanup(); return; }
            while (fgets(line, sizeof line, in)) {
                n++;
                if (n <= 2) fputs(neg ? "0\n" : line, out);
                else if (n == 3 && local_win) fputs("0\n", out);
                else if (n == 3 && no_speed) fputs("38400\n", out);
                else fputs(line, out);
            }
            ok = !ferror(in) && !ferror(out);
            fclose(in);
            if (fclose(out)) ok = 0;
            if (!ok) { drop_cleanup(); return; }
            argv[i + 1] = g_fixed_drop;
            return;
        }
    }
}

/* ------------------------------------------------------------------ */
/*  Start in the door's own folder                                     */
/* ------------------------------------------------------------------ */
/* Every file the door keeps (data/, hub/sync.json) is relative to the
 * working directory.  Synchronet starts a door in its own folder, but Mystic
 * and some others start it in the BBS's folder.  Unless the working folder
 * already holds the door's files (data/scores.txt, hub/sync.json) or its
 * program, move to the program's folder, first making the drop-file path
 * (and OpenDoors' DOORDROP_INI / BBSDEV_DRP) absolute so they still point at
 * the right files. */
static int exists(const char *p)
{
#ifdef _WIN32
    return _access(p, 0) == 0;
#else
    return access(p, F_OK) == 0;
#endif
}

static char g_abs_path[3][1100];

static const char *absolute(const char *path, int slot)
{
#ifdef _WIN32
    if (!_fullpath(g_abs_path[slot], path, sizeof g_abs_path[slot])) return path;
    return g_abs_path[slot];
#else
    char cwd[512];
    if (path[0] == '/' || !getcwd(cwd, sizeof cwd) || strlen(cwd) + strlen(path) + 2 > sizeof g_abs_path[slot]) return path;
    snprintf(g_abs_path[slot], sizeof g_abs_path[slot], "%s/%s", cwd, path);
    return g_abs_path[slot];
#endif
}

static void absolute_env(const char *var, int slot)
{
    const char *v = getenv(var);
    if (!v || !*v) return;
    v = absolute(v, slot);
#ifdef _WIN32
    {
        static char kv[2][1200];
        snprintf(kv[slot - 1], sizeof kv[0], "%s=%s", var, v);
        _putenv(kv[slot - 1]);
    }
#else
    setenv(var, v, 1);
#endif
}

static void go_home(int argc, char *argv[])
{
    char exe[1024], *slash;
    int i;
    if (exists("hub/sync.json") || exists("data/scores.txt")) return;
#ifdef _WIN32
    {
        DWORD n = GetModuleFileNameA(NULL, exe, sizeof exe);
        if (n == 0 || n >= sizeof exe) return;
        slash = strrchr(exe, '\\');
        if (!slash) slash = strrchr(exe, '/');
    }
#else
    {
        ssize_t n = ash_exe_path(exe, sizeof exe);
        if (n <= 0) return;
        exe[n] = 0;
        slash = strrchr(exe, '/');
    }
#endif
    if (!slash || exists(slash + 1)) return;           /* already in the program's folder */
    slash[slash == exe ? 1 : 0] = 0;
    for (i = 1; i < argc - 1; i++)
        if (strcasecmp(argv[i], "-D") == 0 || strcasecmp(argv[i], "-DROPFILE") == 0) { argv[i + 1] = (char *)absolute(argv[i + 1], 0); break; }
    absolute_env("DOORDROP_INI", 1);
    absolute_env("BBSDEV_DRP", 2);
#ifdef _WIN32
    if (_chdir(exe) != 0) return;
#else
    if (chdir(exe) != 0) return;
#endif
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
        snd_poll();                      /* keeps the music going round */
        snd_idle();
        k = term_key(left > 250 ? 250 : (int)left);
        if (k != KEY_NONE) return k;
    }
}

static void frame(const char *title)
{
    int x;
    if (caps_hd_on()) scr_invalidate();   /* a picture may be on the screen */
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
    "  Space or F     nose cannon        T   auto-fire on or off\n"
    "  X or Enter     use your special   Z   choose the next special\n"
    "  P              pause              M   sound on or off\n"
    "  Q              abandon the patrol (your score still counts)\n"
    "  SyncTERM 2.0: hold the keys down, or plug in a gamepad (A fires, B uses).\n",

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

static void show_hall(int page, int highlight)
{
    for (;;) {
        int pages = ibbs_enabled() ? 4 : 2, k, i, n;
        if (page < 2) {
            Score list[SCORES_MAX];
            n = scores_load(page, list);
            frame(page == BOARD_DAILY ? "TODAY'S PATROL" : "HALL OF WARDENS");
            scr_put(4, 3, "##  WARDEN                        SCORE  REACHED KILLS   MODE    DATE      ", ATTR(DGRAY, BLACK));
            if (!n) scr_center(10, page == BOARD_DAILY ? "Nobody has driven today's road yet." : "No wardens yet. The road is waiting.", ATTR(GRAY, BLACK));
            draw_score_rows(list, n, 4, 18, highlight);
        } else {
            IbbsRow rows[15];
            long age;
            n = ibbs_board(page == 2 ? IBBS_PATROL : IBBS_DAILY, rows, 15, &age);
            frame(page == 2 ? "INTERBBS: ALL WARDENS" : "INTERBBS: TODAY'S PATROL");
            scr_put(4, 3, "##  WARDEN                    BBS                              SCORE", ATTR(DGRAY, BLACK));
            if (!n) scr_center(10, "No scores yet: the board is fetched when the door starts and ends.", ATTR(GRAY, BLACK));
            for (i = 0; i < n; i++) scr_printf(4, 4 + i, i == 0 ? ATTR(YELLOW, BLACK) : i < 3 ? ATTR(WHITE, BLACK) : ATTR(GRAY, BLACK), "%2d  %-24.24s  %-26.26s %10ld", i + 1, rows[i].player, rows[i].bbs, rows[i].score);
            if (age >= 0) scr_printf(4, 21, ATTR(DGRAY, BLACK), "Fetched %ld minute%s ago.", age / 60, age / 60 == 1 ? "" : "s");
        }
        scr_center(24, "Left / Right: the other boards   any other key: back", ATTR(DGRAY, BLACK));
        scr_flush();
        k = wait_key(MENU_IDLE_MS);
        if (k == KEY_RIGHT || k == ' ') page = (page + 1) % pages;
        else if (k == KEY_LEFT) page = (page + pages - 1) % pages;
        else return;
        highlight = 0;
        snd_sfx(SFX_SELECT);
    }
}

/* ------------------------------------------------------------------ */
/*  After a patrol                                                     */
/* ------------------------------------------------------------------ */
static long s_day;                                          /* the daily road being driven */
static int record_score(const GameResult *r)
{
    Score s;
    if (r->score <= 0) return 0;
    if (g_daily && s_day != scores_today()) return 0;       /* home after midnight (UTC): that day is closed, and this score is not for the new road */
    memset(&s, 0, sizeof s);
    s.score = r->score; s.tier = r->tier; s.sector = r->sector; s.kills = r->kills; s.mode = g_daily ? MODE_NORMAL : g_prefs.mode;
    snprintf(s.name, sizeof s.name, "%s", g_player);
    ibbs_queue(g_player, r->score, g_daily ? IBBS_DAILY : IBBS_PATROL);
    return scores_add(g_daily ? BOARD_DAILY : BOARD_HALL, &s);
}

static void after_patrol(const GameResult *r)
{
    int rank = record_score(r), x = 6, y = 5, w = 49;
    char line[80];
    const char *where = g_daily ? "on today's road" : "in the Hall of Wardens";
    if (r->hangup) return;

    snd_music(MUS_RESULTS);
    snd_jingle(rank != 0);
    scr_fill(x, y, w, 14, ' ', ATTR(WHITE, BLUE));
    scr_box(x, y, w, 14, ATTR(YELLOW, BLUE), r->quit ? "PATROL ABANDONED" : "PATROL ENDED");
    scr_printf(x + 4, y + 2, ATTR(WHITE, BLUE),  "Final score     %ld", r->score);
    scr_printf(x + 4, y + 3, ATTR(GRAY, BLUE),   "Reached         sector %d-%d (%s)", r->tier, r->sector, sector_name(r->sector));
    scr_printf(x + 4, y + 4, ATTR(GRAY, BLUE),   "Gang kills      %d", r->kills);
    scr_printf(x + 4, y + 5, ATTR(GRAY, BLUE),   "Best chain      x%d", r->chain);
    scr_printf(x + 4, y + 6, ATTR(GRAY, BLUE),   "Juggernauts     %d", r->bosses);
    scr_printf(x + 4, y + 7, ATTR(GRAY, BLUE),   "Road covered    %ld km", r->distance / 40);
    if (rank == 1) snprintf(line, sizeof line, "NEW TOP WARDEN!  #1 %s", where);
    else if (rank) snprintf(line, sizeof line, "You placed #%d %s", rank, where);
    else snprintf(line, sizeof line, "The board wasn't reached this time.");
    scr_put(x + 4, y + 10, line, rank ? ATTR(YELLOW, BLUE) : ATTR(GRAY, BLUE));
    scr_put(x + 4, y + 12, "Press any key", ATTR(LCYAN, BLUE));
    scr_flush();
    term_sleep(900);                   /* don't let a held fire key skip this */
    while (term_key(0) != KEY_NONE) { }
    wait_key(60000);
    if (rank) show_hall(g_daily ? BOARD_DAILY : BOARD_HALL, rank);
}

/* ------------------------------------------------------------------ */
/*  Options                                                            */
/* ------------------------------------------------------------------ */
static void apply_sound(void)
{
    g_snd.sound = g_prefs.sound; g_snd.engine = g_prefs.engine; g_snd.music = g_prefs.music;
    snd_apply();
}

static void option(int y, char key, const char *name, const char *value)
{
    scr_printf(6, y, ATTR(YELLOW, BLACK), "%c", key);
    scr_put(9, y, name, ATTR(GRAY, BLACK));
    scr_put(24, y, value, ATTR(WHITE, BLACK));
}

static void options(void)
{
    for (;;) {
        int k;
        frame("OPTIONS");
        scr_put(6, 4, "Your terminal", ATTR(DGRAY, BLACK));
        scr_printf(24, 4, ATTR(LCYAN, BLACK), "%.54s", caps_describe());
        option(6, 'C', "Colors", caps_color_name(g_prefs.colors));
        if (caps_hd_why_not()) scr_put(24, 7, caps_hd_why_not(), ATTR(YELLOW, BLACK));
        option(9, 'S', "Sound", g_prefs.sound ? "On" : "Off");
        scr_printf(32, 9, ATTR(DGRAY, BLACK), "(%s)", snd_describe());
        option(10, 'E', "Engine", g_prefs.engine ? "On" : "Off");
        option(11, 'M', "Music", g_prefs.music ? "On" : "Off");
        option(13, 'T', "Auto-fire", g_prefs.autofire ? "On: the cannon fires by itself, and rests when it's hot" : "Off: Space or F fires");
        scr_put(6, 16, "Auto shows the most your terminal says it can.  HD (SyncTERM 1.10+):", ATTR(DGRAY, BLACK));
        scr_put(6, 17, "smooth scrolling, real vehicles and a dashboard.  24-bit and 256 colors", ATTR(DGRAY, BLACK));
        scr_put(6, 18, "use half-block pixels.  On a slow line, 16 colors sends the least.", ATTR(DGRAY, BLACK));
        scr_put(6, 20, g_caps.keys ? "Hold the keys down to steer, speed up and fire.  Gamepads work too." : "Tap or hold a key to steer.  SyncTERM 2.0 also takes a gamepad.", ATTR(DGRAY, BLACK));
        scr_center(24, "Press a letter to change it, any other key: back", ATTR(DGRAY, BLACK));
        scr_flush();
        k = wait_key(MENU_IDLE_MS);
        if (k == 'C') { g_prefs.colors = caps_next_color(g_prefs.colors); caps_set_color(g_prefs.colors); }
        else if (k == 'S') g_prefs.sound = !g_prefs.sound;
        else if (k == 'E') g_prefs.engine = !g_prefs.engine;
        else if (k == 'M') g_prefs.music = !g_prefs.music;
        else if (k == 'T') g_autofire = g_prefs.autofire = !g_prefs.autofire;
        else break;
        apply_sound();
        snd_music(MUS_TITLE);
        snd_sfx(SFX_SELECT);
        prefs_save(g_player);
    }
}

/* ------------------------------------------------------------------ */
/*  Title / menu                                                       */
/* ------------------------------------------------------------------ */
enum { M_START, M_TODAY, M_MODE, M_BRIEF, M_HALL, M_OPTIONS, M_QUIT, M_COUNT };
static const char *const ITEMS[M_COUNT] = { "Start a patrol", "Today's patrol", "Difficulty", "How to play", "Hall of Wardens", "Options", "Leave the Ashline" };
static const char HOT[M_COUNT] = { 'S', 'T', 'D', 'B', 'H', 'O', 'Q' };

static void menu_item(int i, int sel, int x, int y, int w)
{
    char buf[60], t[48];
    uint8_t a = i == sel ? ATTR(BLACK, CYAN) : ATTR(GRAY, BLACK);
    if (i == M_MODE) snprintf(t, sizeof t, "%s: %s", ITEMS[i], mode_name(g_prefs.mode));
    else snprintf(t, sizeof t, "%s", ITEMS[i]);
    snprintf(buf, sizeof buf, " %c  %-*.*s", HOT[i], w - 4, w - 4, t);
    scr_put(x, y, buf, a);
    scr_putc(x + 1, y, (unsigned char)HOT[i], i == sel ? ATTR(BLACK, CYAN) : ATTR(YELLOW, BLACK));
}

/* 16 colors: the lettering, and everything in boxes */
static void draw_title_text(int sel, const Score *list, int n)
{
    int i, x;
    scr_clear(ATTR(GRAY, BLACK));
    for (x = 1; x <= SCR_W; x++) scr_putc(x, 1, 0xDC, ATTR(RED, BLACK));
    draw_logo(2);
    scr_center(8, "H I G H W A Y   I N T E R D I C T I O N", ATTR(BROWN, BLACK));
    scr_box(4, 10, 34, 9, ATTR(RED, BLACK), "PATROL");
    for (i = 0; i < M_COUNT; i++) menu_item(i, sel, 6, 11 + i, 30);
    scr_box(41, 10, 37, 9, ATTR(RED, BLACK), "TOP WARDENS");
    if (!n) scr_put(44, 13, "No wardens yet. Be the first.", ATTR(DGRAY, BLACK));
    for (i = 0; i < n && i < 7; i++)
        scr_printf(43, 11 + i, i == 0 ? ATTR(YELLOW, BLACK) : ATTR(GRAY, BLACK), "%d %-20.20s %10ld", i + 1, list[i].name, list[i].score);
}

/* the painting in half blocks, with the name in square pixels */
static Color title_pixel(int x, int y)
{
    static const unsigned char GOLD[5][3] = { { 255, 246, 190 }, { 255, 208, 92 }, { 250, 140, 36 }, { 206, 66, 20 }, { 255, 170, 60 } };
    static const signed char BAYER[4][4] = { { -8, 0, -6, 2 }, { 4, -4, 6, -2 }, { -5, 3, -7, 1 }, { 7, -1, 5, -3 } };
    const unsigned char *p = g_lo_title[y][x];
    int c[3], i, row = (y - 3) >> 1;
    for (i = 0; i < 3; i++) c[i] = p[i];
    if (y >= 3 && logo_pixel(x - 2, row)) return TC(GOLD[row][0], GOLD[row][1], GOLD[row][2]);
    if (y >= 4 && logo_pixel(x - 3, (y - 4) >> 1)) return TC(c[0] / 5, c[1] / 6, c[2] / 5);
    if (!term_24bit()) for (i = 0; i < 3; i++) {           /* 256 colors: dithered, or the sky is all steps */
        c[i] += BAYER[y & 3][x & 3];
        c[i] = c[i] < 0 ? 0 : c[i] > 255 ? 255 : c[i];
    }
    return TC(c[0], c[1], c[2]);
}

/* the painting (HD, or half blocks), and a panel across its foot */
static void draw_title_picture(int sel, const Score *list, int n)
{
    int i, x, y;
    if (caps_hd_on()) { scr_invalidate(); scr_hole(1, 1, SCR_W, SCR_H); caps_draw_title(); }
    else for (y = 0; y < 18; y++) for (x = 0; x < SCR_W; x++) scr_putc2(x + 1, y + 1, 0xDF, title_pixel(x, y * 2), title_pixel(x, y * 2 + 1));
    scr_fill(1, 19, SCR_W, 6, ' ', ATTR(GRAY, BLACK));
    for (x = 1; x <= SCR_W; x++) scr_putc2(x, 19, 0xDF, TC(170 + x, 60 + x / 2, 20), 0);
    for (i = 0; i < M_COUNT; i++) menu_item(i, sel, i < 4 ? 2 : 27, 20 + (i < 4 ? i : i - 4), i < 4 ? 24 : 21);
    scr_put(51, 19, " TOP WARDENS ", ATTR(YELLOW, BLACK));
    if (!n) scr_put(51, 21, "No wardens yet. Be the first.", ATTR(DGRAY, BLACK));
    for (i = 0; i < n && i < 4; i++)
        scr_printf(50, 20 + i, i == 0 ? ATTR(YELLOW, BLACK) : ATTR(GRAY, BLACK), "%d %-16.16s %11ld", i + 1, list[i].name, list[i].score);
}

static const char *s_title_note;        /* shown once instead of the version line */

static void draw_title(int sel, int picture)
{
    Score list[SCORES_MAX];
    int n = scores_load(BOARD_HALL, list), x;
    long best = scores_best_for(g_player);
    char buf[80], disp[40];
    if (picture) draw_title_picture(sel, list, n);
    else draw_title_text(sel, list, n);
    if (!picture) {
        snprintf(buf, sizeof buf, "Welcome, %s.", g_player);
        scr_put(5, 20, buf, ATTR(WHITE, BLACK));
        if (best) scr_printf(5 + (int)strlen(buf) + 2, 20, ATTR(GRAY, BLACK), "Your best: %ld", best);
        scr_put(5, 21, "Arrows + Enter, or press a letter.", ATTR(DGRAY, BLACK));
        for (x = 1; x <= SCR_W; x++) scr_putc(x, 23, 0xDF, ATTR(RED, BLACK));
    }
    if (s_title_note) scr_printf(3, 24, ATTR(YELLOW, BLACK), "%s", s_title_note);
    else scr_printf(3, 24, ATTR(DGRAY, BLACK), "Ashline v%s  by StingRay - A-Net Online BBS", ASHLINE_VERSION);
    snprintf(disp, sizeof disp, "C display: %s", caps_display_name());
    scr_put(79 - (int)strlen(disp), 24, disp, ATTR(BROWN, BLACK));
    s_title_note = NULL;
}

static void patrol(int daily)
{
    GameResult r;
    Score list[SCORES_MAX];
    long hi = 0;
    g_daily = daily;
    if (scores_load(daily ? BOARD_DAILY : BOARD_HALL, list) > 0) hi = list[0].score;
    g_autofire = g_prefs.autofire;
    s_day = daily ? scores_today() : 0;
    game_run(daily ? MODE_NORMAL : g_prefs.mode, s_day, hi, &r);
    after_patrol(&r);
    if (r.hangup) return;
    scr_invalidate();
}

static void title_loop(void)
{
    int sel = 0, whole = 1;              /* whole: the painting too, not just the menu over it */
    for (;;) {
        int k, pick = -1, i;
        snd_music(MUS_TITLE);
        if (!whole && caps_hd_on()) { for (i = 0; i < M_COUNT; i++) menu_item(i, sel, i < 4 ? 2 : 27, 20 + (i < 4 ? i : i - 4), i < 4 ? 24 : 21); }
        else draw_title(sel, caps_hd_on() || term_256());
        scr_flush();
        whole = 0;
        k = wait_key(MENU_IDLE_MS);
        if (k == KEY_NONE) return;                       /* idle or hung up */
        if (k == KEY_UP || k == 'W' || k == '8') { sel = (sel + M_COUNT - 1) % M_COUNT; snd_sfx(SFX_SELECT); continue; }
        if (k == KEY_DOWN || k == '2') { sel = (sel + 1) % M_COUNT; snd_sfx(SFX_SELECT); continue; }
        if ((k == KEY_LEFT || k == KEY_RIGHT || k == '4' || k == '6') && (caps_hd_on() || term_256())) {
            /* the menu under the painting has two columns, of four and three */
            sel = sel >= 4 ? sel - 4 : sel + 4 < M_COUNT ? sel + 4 : M_COUNT - 1;
            snd_sfx(SFX_SELECT);
            continue;
        }
        if (k == 'C') {
            {
                int was = g_prefs.colors;
                g_prefs.colors = caps_next_color(was);
                caps_set_color(g_prefs.colors);
                if (was == COLOR_24BIT || was == COLOR_AUTO) s_title_note = caps_hd_why_not();      /* NULL once HD is on */
            }
            prefs_save(g_player);
            scr_invalidate();
            whole = 1;
            snd_sfx(SFX_SELECT);
            continue;
        }
        if (k == KEY_ENTER || k == ' ') pick = sel;
        else if ((k == KEY_LEFT || k == KEY_RIGHT) && sel == M_MODE) pick = M_MODE;
        else if (k == 'I') pick = M_BRIEF;
        else if (k == KEY_ESC) pick = M_QUIT;
        else for (i = 0; i < M_COUNT; i++) if (k == HOT[i]) pick = i;
        if (pick < 0) continue;
        sel = pick;
        snd_sfx(SFX_SELECT);
        if (pick == M_MODE) {
            g_prefs.mode = k == KEY_LEFT ? (g_prefs.mode + MODE_COUNT - 1) % MODE_COUNT : (g_prefs.mode + 1) % MODE_COUNT;
            prefs_save(g_player);
            continue;
        }
        switch (pick) {
            case M_START: patrol(0); break;
            case M_TODAY: patrol(1); break;
            case M_BRIEF: show_briefing(); break;
            case M_HALL: show_hall(0, 0); break;
            case M_OPTIONS: options(); break;
            case M_QUIT: return;
        }
        whole = 1;
        if (!term_online()) return;
    }
}

/* OpenDoors calls this on every exit, including a dropped line or an
 * expired time limit in the middle of a patrol: keep that score. */
static void before_exit(void)
{
    GameResult r;
    if (game_in_progress(&r)) record_score(&r);
    ibbs_spawn_sync();
    term_pads_stop();
    snd_stop();
    term_hold_stop();
    caps_stop();
    term_shutdown();
}

int main(int argc, char *argv[])
{
    if (argc == 2 && (!strcmp(argv[1], "--version") || !strcmp(argv[1], "-V"))) {
        printf("Ashline v%s\n", ASHLINE_VERSION);
        return 0;
    }
    go_home(argc, argv);
#ifndef _WIN32
    /* A caller hanging up must read as lost carrier, not kill the door: two of
     * OpenDoors' socket sends don't pass MSG_NOSIGNAL. */
    signal(SIGPIPE, SIG_IGN);
#endif
    make_dir("data");
    {
        int rc = ibbs_cli(argc, argv);       /* --enroll / --sync / --interbbs-test */
        if (rc >= 0) return rc;
    }
    fix_drop_file(argc, argv);
    od_parse_cmd_line(argc, argv);
    od_control.od_disable |= DIS_NAME_PROMPT | DIS_BPS_SETTING;
    snprintf(od_control.od_prog_name, sizeof od_control.od_prog_name, "Ashline");
    od_init();
    drop_cleanup();
    od_control.od_page_pausing = FALSE;
    od_control.od_inactivity = 0;        /* our own idle timers: a gamepad isn't typing */
    od_set_statusline(STATUS_NONE);      /* the game uses all 24 rows of the local window too */
    od_control.od_before_exit = before_exit;

    if (od_control.user_handle[0]) snprintf(g_player, sizeof g_player, "%s", od_control.user_handle);
    else if (od_control.user_name[0]) snprintf(g_player, sizeof g_player, "%s", od_control.user_name);

    if (!od_control.user_ansi && !od_control.user_avatar && !od_control.user_rip) {
        od_disp_str("\r\nAshline needs an ANSI terminal (80x24).\r\n"
                    "Press C to try anyway, any other key to go back.\r\n");
        if ((od_get_key(TRUE) | 0x20) != 'c') od_exit(0, FALSE);
    }

    prefs_load(g_player);
    ibbs_spawn_sync();
    term_init();
    caps_detect();
    caps_start(); term_pads_start();
    caps_set_color(g_prefs.colors);
    g_snd.sound = g_prefs.sound; g_snd.engine = g_prefs.engine; g_snd.music = g_prefs.music;
    snd_start();
    title_loop();
    od_exit(0, FALSE);
    return 0;
}
