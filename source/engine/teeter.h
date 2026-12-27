/* Teeter: the game itself (game.c) knows nothing about drawing or about the phone; view_gl.c draws it with OpenGL ES 2.0. */
#ifndef TEETER_H
#define TEETER_H
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef struct { int x, y; } TtPoint;
typedef struct { int l, t, r, b; } TtRect;
typedef struct { TtPoint begin, end; int wall0, walls, hole0, holes, facet; } TtLevel;
typedef struct {
    int w, h, ball_r, hole_r, end_r, gravity, friction, max_speed, vib_speed, vib_hit;
    float bounce, ball_ratio, hole_ratio, end_ratio, end_anim_ratio, hole_anim_ratio;
    const TtLevel *levels; const TtRect *walls; const TtPoint *holes; const int (*facet)[3];
} TtBoard;

enum { TT_COVER, TT_PLAY, TT_HOLE, TT_END, TT_SCORE, TT_RANK };             /* what is on the screen */
enum { TT_DLG_NONE, TT_DLG_CONTINUE, TT_DLG_QUIT, TT_DLG_OPTIONS, TT_DLG_NOSENSOR };
enum { TT_SND_HOLE, TT_SND_LEVEL, TT_SND_GAME };
enum { TT_BTN_NONE, TT_BTN_RESUME, TT_BTN_RESTART, TT_BTN_YES, TT_BTN_NO, TT_BTN_OPTIONS, TT_BTN_VIEW, TT_BTN_BACK, TT_BTN_QUIT };
enum { TT_LEVELS = 32, TT_STEP_MS = 20, TT_RANKS = 5 };

typedef struct {
    const TtBoard *board;
    int screen, dialog;
    int level;                      /* 1..32 */
    double t;                       /* ms since the current screen began (stands still under a dialog) */
    int fade_ms;                    /* ball: ms since it appeared */
    /* ball, in 1/1024 board pixels, as the original counts */
    int x, y, px, py, vx, vy, ax, ay;
    int zone, zone_ax, zone_ay, zone_known;
    int hole_index, hole_degree;
    double acc_ms;                  /* left over time of the fixed step */
    int wait_ms;                    /* the second before the ball is let go */
    /* score */
    double level_ms, total_ms;
    int level_tries, total_tries, score_level;
    int game_over;
    long long ranks[TT_RANKS]; int nranks, rank_mark;
    /* sensor, already turned to the screen: right, down, out of the screen */
    float g[3];
    int have_sensor, gyro_used;
    int view3d;
    float roll[9];                  /* how the ball has turned (3D view) */
    int guard_hits;                 /* the extra wall guard had to act (tests) */
    int loaded;                     /* a saved game was found */
} TtGame;

extern const TtBoard tt_board_hd, tt_board_wvga;

void tt_init(TtGame *g, const TtBoard *b, const char *save_path);
void tt_tick(TtGame *g, double ms);              /* call once per frame */
void tt_press(TtGame *g, int button);            /* a button of the shown dialog / page */
void tt_touch_board(TtGame *g);                  /* a touch anywhere while playing, or Back */
void tt_leave(TtGame *g);                        /* the app goes to the background */
void tt_enter(TtGame *g);                        /* ... and comes back */
int tt_save(const TtGame *g);
int tt_buttons(const TtGame *g, int out[3]);     /* the buttons of the shown dialog / page */
void tt_step(TtGame *g);                         /* one 20 ms step of the ball (used by the tests) */
void tt_begin_level(TtGame *g, int level);
/* raw sensor values in the device's own axes, Android's signs (flat on a table: z = +9.81), rotation = quarter turns of the screen */
void tt_accel(TtGame *g, float x, float y, float z, double t, int rotation);
void tt_gyro(TtGame *g, float x, float y, float z, double t);

/* texts: the original's own strings, plus the few new ones */
enum { TT_S_CONTINUE, TT_S_QUIT_Q, TT_S_RESTART, TT_S_YES, TT_S_NO, TT_S_RESUME, TT_S_QUIT, TT_S_LEVEL, TT_S_LTIME, TT_S_LTRIES,
       TT_S_TTIME, TT_S_TTRIES, TT_S_RANKS, TT_S_NOSENSOR, TT_S_OPTIONS, TT_S_VIEW2, TT_S_VIEW3, TT_S_BACK, TT_S_SENSOR, TT_S_GYRO, TT_S_NOGYRO, TT_S_COUNT };
void tt_language(const char *code);              /* "zh-Hans", "zh_TW", "ja-JP", "en" ... */
const char *tt_text(int id);
int tt_button_text(const TtGame *g, int button);

/* the phone's side */
void plat_sound(int id);
void plat_vibrate(const int *off_on_ms, int n);
void plat_quit(void);
/* white text on nothing: one byte of cover per pixel, malloc'ed; max_w > 0 breaks lines */
unsigned char *plat_text(const char *utf8, int px, int bold, int max_w, int *w, int *h);

/* view_gl.c */
void view_gl_start(const void *pak, size_t size);                       /* a new GL context: everything is loaded again */
void view_resize(int w, int h, int left, int top, int right, int bottom);
void view_draw(const TtGame *g);
int view_hit(const TtGame *g, float x, float y);                        /* button under a touch */
#ifdef __cplusplus
}
#endif
#endif
