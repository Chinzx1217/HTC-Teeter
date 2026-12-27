/* PC test of the game without pictures: reachability, a full game driven by a small pilot, walls at speed, save and restore. */
#include "../engine/teeter.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int snd[3], vib, quits, fails;
void plat_sound(int i) { snd[i]++; }
void plat_vibrate(const int *p, int n) { (void)p; (void)n; vib++; }
void plat_quit(void) { quits++; }
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL: "); printf(__VA_ARGS__); printf("\n"); } } while (0)

enum { G = 4, GW = 1280 / G, GH = 720 / G };
static unsigned short dist[GW * GH];
static unsigned char bad[GW * GH];

static double pt_rect(double x, double y, const TtRect *r)
{
    double dx = x < r->l ? r->l - x : x > r->r ? x - r->r : 0, dy = y < r->t ? r->t - y : y > r->b ? y - r->b : 0;
    return sqrt(dx * dx + dy * dy);
}

/* way to the goal for the ball's middle, `room` pixels away from where a hole takes it; 0 = none */
static int field(const TtBoard *b, int level, double room)
{
    const TtLevel *L = &b->levels[level - 1];
    static int q[GW * GH];
    int i, k, x, y, h = 0, t = 0, w = b->w / G, hh = b->h / G;
    memset(dist, 255, sizeof dist);
    for (y = 0; y < hh; y++) for (x = 0; x < w; x++) {
        double X = x * G + G / 2., Y = y * G + G / 2.;
        int no = X < b->ball_r || Y < b->ball_r || X > b->w - b->ball_r || Y > b->h - b->ball_r;
        for (k = 0; !no && k < L->walls; k++) no = pt_rect(X, Y, &b->walls[L->wall0 + k]) < b->ball_r;
        for (k = 0; !no && k < L->holes; k++) no = hypot(X - b->holes[L->hole0 + k].x, Y - b->holes[L->hole0 + k].y) < b->hole_r * .8 + room;
        bad[y * GW + x] = (unsigned char)no;
        if (!no && hypot(X - L->end.x, Y - L->end.y) < b->end_r * .8) { dist[y * GW + x] = 0; q[t++] = y * GW + x; }
    }
    while (h < t) {
        i = q[h++]; x = i % GW; y = i / GW;
        for (k = 0; k < 4; k++) {
            int X = x + (k == 0) - (k == 1), Y = y + (k == 2) - (k == 3), n = Y * GW + X;
            if (X < 0 || Y < 0 || X >= w || Y >= hh || bad[n] || dist[n] != 65535) continue;
            dist[n] = (unsigned short)(dist[i] + 1); q[t++] = n;
        }
    }
    for (y = -2; y <= 2; y++) for (x = -2; x <= 2; x++) { i = (L->begin.y / G + y) * GW + L->begin.x / G + x; if (i >= 0 && i < GW * GH && dist[i] != 65535) return dist[i] + 1; }
    return 0;
}

static void steer(TtGame *g)
{   /* follow the field a few cells ahead, brake */
    int cx = (g->x >> 10) / G, cy = (g->y >> 10) / G, i, k, best = -1, bx = cx, by = cy, r;
    double ex, ey, vx = g->vx / 1024., vy = g->vy / 1024., tx, ty, zx = 0, zy = 0;
    for (r = 0; r < 14 && best < 0; r++) for (i = -r; i <= r; i++) for (k = -r; k <= r; k++) {
        int X = cx + i, Y = cy + k, n = Y * GW + X;
        if (X < 0 || Y < 0 || X >= GW || Y >= GH || dist[n] == 65535) continue;
        if (best < 0 || dist[n] < best) { best = dist[n]; bx = X; by = Y; }
    }
    for (r = 0; r < 7; r++) {
        int m = dist[by * GW + bx], X = bx, Y = by;
        for (i = -1; i <= 1; i++) for (k = -1; k <= 1; k++) {
            int a = bx + i, c = by + k;
            if (a >= 0 && c >= 0 && a < GW && c < GH && dist[c * GW + a] < m) { m = dist[c * GW + a]; X = a; Y = c; }
        }
        bx = X; by = Y;
    }
    ex = bx * G + G / 2. - g->x / 1024.; ey = by * G + G / 2. - g->y / 1024.;
    if (g->board->levels[g->level - 1].facet && g->zone_known) { zx = g->zone_ax / (double)g->board->gravity; zy = g->zone_ay / (double)g->board->gravity; }
    tx = ex * .10 - vx * 1.0; ty = ey * .10 - vy * 1.0;
    { double l = hypot(tx, ty); if (l > 4) { tx *= 4 / l; ty *= 4 / l; } if (l < 1.1 && l > .01 && hypot(vx, vy) < 1) { tx *= 1.1 / l; ty *= 1.1 / l; } }
    g->g[0] = (float)(tx - zx); g->g[1] = (float)(ty - zy); g->g[2] = 9.f;
}

static int inside(const TtGame *g)
{
    const TtLevel *L = &g->board->levels[g->level - 1];
    int k;
    double worst = 1e9;
    for (k = 0; k < L->walls; k++) { double d = pt_rect(g->x / 1024., g->y / 1024., &g->board->walls[L->wall0 + k]); if (d < worst) worst = d; }
    return worst < g->board->ball_r - 12;        /* how deep the original lets the ball sink into a bar's edge */
}

static int cross(const TtRect *r, double x0, double y0, double x1, double y1)
{
    int i;
    if ((x0 <= r->l && x1 <= r->l) || (x0 >= r->r && x1 >= r->r) || (y0 <= r->t && y1 <= r->t) || (y0 >= r->b && y1 >= r->b)) return 0;
    for (i = 1; i < 60; i++) { double x = x0 + (x1 - x0) * i / 60, y = y0 + (y1 - y0) * i / 60; if (x > r->l && x < r->r && y > r->t && y < r->b) return 1; }
    return 0;
}

int main(int argc, char **argv)
{
    const TtBoard *boards[2] = { &tt_board_hd, &tt_board_wvga };
    static TtGame g, h;
    const char *path = argc > 1 ? argv[1] : "teeter-test.sav";
    int b, l, i, one = argc > 2 ? atoi(argv[2]) : -1;
    setvbuf(stdout, NULL, _IONBF, 0);
    for (b = 0; b < 2; b++) {
        long steps = 0; if (one >= 0 && one != b) continue;
        long deep = 0, through = 0, guard = 0;
        for (l = 1; l <= 32; l++) {
            double room = 14;
            int w = 0;
            while (!(w = field(boards[b], l, room)) && room > 0) room -= 1;
            CHECK(w, "board %d level %d: no way to the goal", b, l);
            if (room < 14) printf("board %d level %d: narrow, %g px to spare beside a hole\n", b, l, room);
        }
        /* a whole game */
        remove(path);
        tt_init(&g, boards[b], path);
        g.have_sensor = 1;
        for (i = 0; i < 300; i++) tt_tick(&g, 16.7);
        CHECK(g.screen == TT_PLAY && !g.dialog && g.level == 1, "new game does not start: %d %d", g.screen, g.dialog);
        {
            int lev = 0; double ms = 0;
            memset(snd, 0, sizeof snd);
            for (i = 0; i < 4000000 && g.screen != TT_RANK; i++) {
                if (g.level != lev && g.screen == TT_PLAY) {
                    double room = 14;
                    lev = g.level; ms = 0;
                    while (!field(boards[b], lev, room) && room > 0) room -= 1;
                }
                if (g.screen == TT_PLAY) steer(&g);
                ms += 10;
                tt_tick(&g, 10);
                if (ms > 200000) { CHECK(0, "board %d level %d: the pilot does not get there (%d falls) at %d,%d", b, lev, g.level_tries, g.x >> 10, g.y >> 10); tt_begin_level(&g, lev + 1); if (lev == 32) break; }
            }
            printf("board %d: whole game %s, %d tries, %.0f s, sounds hole %d level %d end %d, guard %d\n", b, g.screen == TT_RANK ? "played to the high scores" : "NOT finished", g.total_tries, g.total_ms / 1000, snd[0], snd[1], snd[2], g.guard_hits);
            CHECK(g.screen == TT_RANK && g.nranks == 1 && g.rank_mark == 0 && snd[2] == 1, "end of the game: screen %d ranks %d", g.screen, g.nranks);
            CHECK(g.total_tries == snd[0] + 1, "attempts %d, falls %d", g.total_tries, snd[0]);
        }
        /* walls at speed: hard random tilts, holes and goal ignored by moving on */
        srand(7);
        for (l = 1; l <= 32; l++) {
            const TtLevel *L = &boards[b]->levels[l - 1];
            int n;
            tt_begin_level(&g, l);
            for (n = 0; n < 20000; n++) {
                int x, y, k;
                if (n % (5 + rand() % 60) == 0) { double a = rand() * 6.2831853 / RAND_MAX, f = rand() % 4 ? 9.8 : 40; g.g[0] = (float)(cos(a) * f); g.g[1] = (float)(sin(a) * f); g.g[2] = 1; }
                if (n % 400 == 0) { /* anywhere free */
                    int tries2 = 0;
                    do { g.x = (40 + rand() % (boards[b]->w - 80)) * 1024; g.y = (40 + rand() % (boards[b]->h - 80)) * 1024; } while (inside(&g) && ++tries2 < 200);
                    g.vx = rand() % 56000 - 28000; g.vy = rand() % 56000 - 28000;
                }
                x = g.x; y = g.y;
                g.screen = TT_PLAY;
                tt_step(&g);
                steps++;
                deep += inside(&g);
                for (k = 0; k < L->walls; k++) through += cross(&boards[b]->walls[L->wall0 + k], x / 1024., y / 1024., g.x / 1024., g.y / 1024.);
                CHECK(g.x >= boards[b]->ball_r * 1024 && g.y >= boards[b]->ball_r * 1024 && g.x <= (boards[b]->w - boards[b]->ball_r) * 1024 && g.y <= (boards[b]->h - boards[b]->ball_r) * 1024, "outside the board");
                if (fails > 20) return 1;
            }
            guard += g.guard_hits; g.guard_hits = 0;
        }
        printf("board %d: %ld hard steps, through a wall %ld, more than 12 px into a bar %ld, extra guard acted %ld\n", b, steps, through, deep, guard);
        CHECK(!through, "ball went through a wall");
        /* save and restore */
        g.game_over = 0; tt_begin_level(&g, 17); g.g[0] = 1.5f; g.g[1] = -2; g.g[2] = 9;
        for (i = 0; i < 90; i++) tt_tick(&g, 16.7);
        g.view3d = 1;
        tt_leave(&g);
        tt_init(&h, boards[b], path); h.have_sensor = 1;
        for (i = 0; i < 300; i++) tt_tick(&h, 16.7);
        CHECK(h.level == 17 && h.x == g.x && h.y == g.y && h.vx == g.vx && h.dialog == TT_DLG_CONTINUE && h.view3d && h.nranks == g.nranks, "restore: level %d dialog %d", h.level, h.dialog);
        tt_press(&h, TT_BTN_RESUME);
        CHECK(!h.dialog && h.level == 17, "resume");
        tt_touch_board(&h); CHECK(h.dialog == TT_DLG_QUIT, "touch");
        tt_press(&h, TT_BTN_OPTIONS); tt_press(&h, TT_BTN_VIEW); CHECK(!h.view3d, "view"); tt_press(&h, TT_BTN_BACK); tt_press(&h, TT_BTN_NO); CHECK(!h.dialog, "no");
        { FILE *f = fopen(path, "w"); fputs("TEETER1 1280 0 99 rubbish", f); fclose(f); }
        tt_init(&h, boards[b], path); CHECK(!h.loaded && h.level == 1, "damaged save");
        remove(path);
    }
    {   /* sensor directions: left landscape edge down etc. */
        tt_init(&g, &tt_board_hd, NULL);
        tt_accel(&g, 9.f, 0, 1, 0, 1); CHECK(g.g[1] == 9.f && g.g[0] == 0, "rotation 1: upright = down");
        tt_accel(&g, 0, 9.f, 1, 0, 0); CHECK(g.g[1] == 9.f, "rotation 0: upright = down");
        tt_accel(&g, -9.f, 0, 1, 0, 3); CHECK(g.g[1] == 9.f, "rotation 3: upright = down");
        /* gyro: device turning about its y axis (rot 0: right side goes down for a positive turn) */
        tt_accel(&g, 0, 0, 9.81f, 10, 0);
        for (i = 0; i < 100; i++) { double a = i * .005; tt_accel(&g, (float)(-9.81 * sin(a)), 0, (float)(9.81 * cos(a)), 10 + i * .01, 0); tt_gyro(&g, 0, .5f, 0, 10 + i * .01); }
        printf("gyro: screen right %.2f, true %.2f, used %d\n", g.g[0], 9.81 * sin(.495), g.gyro_used);
        CHECK(fabs(g.g[0] - 9.81 * sin(.495)) < .15 && g.gyro_used, "gyro mix");
        tt_accel(&g, 0, 0, 9.81f, 12, 0); CHECK(!g.gyro_used && g.g[0] == 0, "gyro gone: plain accelerometer");
    }
    printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails != 0;
}
