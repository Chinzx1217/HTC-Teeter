/* Teeter: ball, rules and flow. The arithmetic (whole numbers in 1/1024 pixel, order of the checks, rounding) follows the
   original's ball so that it feels the same; the step is always 20 ms, the pause the original asks for between two steps. */
#include "teeter.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "levels_data.h"

const TtBoard tt_board_hd = { 1280, 720, 36, 44, 44, 300, 20, 40000, 8000, 20, .45f, 1.49f, 1.f, 1.f, 2.13f, 1.46f, hd_levels, hd_walls, hd_holes, hd_facet };
const TtBoard tt_board_wvga = { 800, 480, 26, 30, 30, 300, 20, 40000, 8000, 20, .45f, 1.53f, 1.1f, 1.3f, 2.13f, 1.333f, wvga_levels, wvga_walls, wvga_holes, wvga_facet };

static char save_file[1024];
static const int vib_hole[6] = { 0, 25, 100, 50, 60, 40 }, vib_end[6] = { 0, 25, 100, 20, 80, 15 };
static const unsigned char tri[11][3] = { {3,10,5},{3,5,0},{3,0,1},{3,1,2},{3,2,4},{3,4,8},{3,8,10},{10,8,9},{10,9,7},{7,6,10},{10,6,5} };

static int len2(int x, int y) { return (int)sqrt((double)x * x + (double)y * y); }
static int iabs(int v) { return v < 0 ? -v : v; }
static int big(int v) { return v * 1024; }

/* ---- ball against walls ---- */
typedef struct { TtGame *g; int nx, ny, R, hit, stop; } Mv;   /* stop: second pass, contact takes the speed away */

static void hit_if(Mv *m, int speed, int limit) { if (!m->stop && iabs(speed) > limit) m->hit = 1; }
static int turned(const Mv *m, int v) { return m->stop ? 0 : (int)((float)v * -m->g->board->bounce); }

/* one face of a wall: base is where the ball's middle stops, dir -1 = the ball belongs below base, +1 = above */
static void face(Mv *m, int *p, int old, int *v, int base, int dir)
{
    int in = dir < 0 ? *p > base : *p < base;
    if (in && (iabs(base - *p) < m->R || (dir < 0 ? old < base : old > base))) {
        hit_if(m, *v, m->g->board->vib_speed);
        *v = turned(m, *v);
        *p = base;
    }
}

static void corner(Mv *m, int cx, int cy, int sx, int sy)
{
    TtGame *g = m->g;
    int R = m->R, lim = g->board->vib_speed, dx = m->nx - cx, dy = m->ny - cy;
    float k = g->board->bounce + 1.f;
    if (dx * sx >= 0 && dx * sx <= R && dy * sy >= 0 && dy * sy <= R) {
        float fx = (float)(cx - m->nx), fy = (float)(cy - m->ny);
        int dist = (int)(float)sqrt((double)(fx * fx + fy * fy));
        if (dist < R) {
            int tx = -dx, ty = -dy;
            float dot = (float)(tx * g->vx + ty * g->vy);
            if (dot > 0.f && dist > 0) {
                float q = dot / (float)(tx * tx + ty * ty), s;
                int px = (int)((float)tx * q), py = (int)((float)ty * q);
                if (m->stop) g->vx = g->vy = 0;
                else {
                    g->vx = (int)((float)g->vx - (float)px * k);
                    g->vy = (int)((float)g->vy - (float)py * k);
                }
                s = (float)R / (float)dist - 1.f;
                m->nx -= (int)((float)tx * s);
                m->ny -= (int)((float)ty * s);
                hit_if(m, len2(px, py), lim / 3);
            }
        }
    }
    if (m->stop) return;
    /* the middle of the ball jumps over the corner within one step: which face did it meet first? */
    if ((g->x - cx) * sx >= 0 && (g->y - cy) * sy >= 0 && (m->nx - cx) * sx <= 0 && (m->ny - cy) * sy <= 0) {
        int lv = len2(g->vx, g->vy), lc = len2(cx - g->x, cy - g->y), a, c;
        if (!lv || !lc) return;
        a = -sx * g->vx * 1000 / lv;
        c = (int)((long long)(-sx) * (cx - g->x) * 1000 / lc);
        if (a > c) hit_if(m, g->vy, lim);
        else if (a < c) hit_if(m, g->vx, lim);
        else hit_if(m, lv, lim / 3);
        if (a >= c) { g->vy = turned(m, g->vy); m->ny = cy + sy * R; }
        if (a <= c) { g->vx = turned(m, g->vx); m->nx = cx + sx * R; }
    }
}

static void walls(Mv *m, const TtRect *w, int n)
{
    TtGame *g = m->g;
    int R = m->R;
    for (; n--; w++) {
        int l = big(w->l), t = big(w->t), r = big(w->r), b = big(w->b);
        if (m->ny >= t && m->ny <= b) { face(m, &m->nx, g->x, &g->vx, l - R, -1); face(m, &m->nx, g->x, &g->vx, r + R, 1); }
        if (m->nx >= l && m->nx <= r) { face(m, &m->ny, g->y, &g->vy, t - R, -1); face(m, &m->ny, g->y, &g->vy, b + R, 1); }
        corner(m, l, t, -1, -1);
        corner(m, l, b, -1, 1);
        corner(m, r, t, 1, -1);
        corner(m, r, b, 1, 1);
    }
}

static void edge(Mv *m, int *p, int *v, int lo, int hi)
{
    if (*p < lo || *p > hi) {
        hit_if(m, *v, m->g->board->vib_speed);
        *v = turned(m, *v);
        *p = *p < lo ? lo : hi;
    }
}

static void edges(Mv *m)
{
    const TtBoard *b = m->g->board;
    edge(m, &m->nx, &m->g->vx, m->R, big(b->w - b->ball_r));
    edge(m, &m->ny, &m->g->vy, m->R, big(b->h - b->ball_r));
}

/* does the straight way of the ball's middle go through a wall? */
static int crosses(const TtRect *w, int x0, int y0, int x1, int y1)
{
    double t0 = 0, t1 = 1, d, a, b;
    int i;
    for (i = 0; i < 2; i++) {
        double p = i ? y0 : x0, lo = big(i ? w->t : w->l), hi = big(i ? w->b : w->r);
        d = (i ? y1 : x1) - p;
        if (d == 0) { if (p <= lo || p >= hi) return 0; continue; }
        a = (lo - p) / d; b = (hi - p) / d;
        if (a > b) { double q = a; a = b; b = q; }
        if (a > t0) t0 = a;
        if (b < t1) t1 = b;
    }
    return t0 < t1;
}

/* ---- the facet boards: every triangle pulls the ball its own way ---- */
static int in_tri(const TtBoard *b, int i, int px, int py)
{
    const int *A = b->facet[tri[i][0]], *B = b->facet[tri[i][1]], *C = b->facet[tri[i][2]];
    double cx = C[0] - A[0], cy = C[1] - A[1], bx = B[0] - A[0], by = B[1] - A[1], x = px - A[0], y = py - A[1];
    double cc = cx * cx + cy * cy, cb = cx * bx + cy * by, bb = bx * bx + by * by, cp = cx * x + cy * y, bp = bx * x + by * y;
    double k = 1. / (cc * bb - cb * cb), u = (bb * cp - cb * bp) * k, v = (cc * bp - cb * cp) * k;
    return u > 0 && v > 0 && u + v < 1;
}

static int zone_at(const TtGame *g, int px, int py, int vx, int vy)
{
    int i, n;
    for (n = 0; n < 200; n++) {
        for (i = 0; i < 11; i++) if (in_tri(g->board, i, px, py)) return i;
        vx >>= 10; vy >>= 10;                     /* exactly on an edge: look a little further along */
        if (!vx) vx = 5;
        if (!vy) vy = 5;
        px += vx; py += vy;
        if (px < 0) px = 0;
        if (py < 0) py = 0;
    }
    return g->zone_known ? g->zone : 0;
}

static void zone_pull(const TtBoard *b, int i, int *ax, int *ay)
{
    const int *A = b->facet[tri[i][0]], *B = b->facet[tri[i][1]], *C = b->facet[tri[i][2]];
    int ux = B[0] - A[0], uy = B[1] - A[1], uz = B[2] - A[2], wx = C[0] - B[0], wy = C[1] - B[1], wz = C[2] - B[2];
    int nx = (uy * wz - uz * wy) / 100, ny = (uz * wx - ux * wz) / 100, nz = (ux * wy - uy * wx) / 100;
    int flat = len2(nx, ny), n = (int)sqrt((double)nx * nx + (double)ny * ny + (double)nz * nz);
    double c;
    if (!flat || !n) { *ax = *ay = 0; return; }
    c = (double)((nx * nx + ny * ny) / flat) / n;
    *ax = (int)((double)((float)(nx * b->gravity) * 9.80665f) * c / n);
    *ay = (int)((double)((float)(ny * b->gravity) * 9.80665f) * c / n);
}

static int near_point(const TtGame *g, const TtPoint *p, int radius)
{
    float dx = (float)(big(p->x) - g->x), dy = (float)(big(p->y) - g->y), d = (float)sqrt((double)(dx * dx + dy * dy));
    return d > 0.f && d < (float)(int)(big(radius) * 0.8);
}

static void go(TtGame *g, int screen) { g->screen = screen; g->t = 0; }

static void turn_ball(TtGame *g)
{   /* the ball rolls without slipping: turn about the axis across its way */
    float dx = (float)(g->x - g->px), dy = (float)(g->y - g->py), d = sqrtf(dx * dx + dy * dy), a, c, s, ux, uy, m[9], o[9];
    int i, j;
    if (d < 1.f) return;
    a = d / (g->board->ball_r * 1024.f); c = cosf(a); s = sinf(a);
    ux = -dy / d; uy = dx / d;                    /* x right, y down, z to the viewer */
    m[0] = c + ux * ux * (1 - c); m[1] = ux * uy * (1 - c);     m[2] = uy * s;
    m[3] = ux * uy * (1 - c);     m[4] = c + uy * uy * (1 - c); m[5] = -ux * s;
    m[6] = -uy * s;               m[7] = ux * s;                m[8] = c;
    for (i = 0; i < 3; i++) for (j = 0; j < 3; j++) o[i * 3 + j] = m[i * 3] * g->roll[j] + m[i * 3 + 1] * g->roll[3 + j] + m[i * 3 + 2] * g->roll[6 + j];
    for (i = 0; i < 3; i++) {   /* keep it a pure turn */
        float *r = o + i * 3, n = sqrtf(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);
        for (j = 0; j < 3; j++) g->roll[i * 3 + j] = r[j] / n;
    }
}

void tt_step(TtGame *g)
{
    const TtBoard *b = g->board;
    const TtLevel *L = &b->levels[g->level - 1];
    const TtRect *w = b->walls + L->wall0;
    Mv m;
    int i, v, friction;
    float gx = g->g[0], gy = g->g[1];
    if (near_point(g, &L->end, b->end_r)) {
        g->level_tries++;
        g->total_ms += g->level_ms;
        g->total_tries += g->level_tries - 1;
        g->score_level = g->level;
        if (g->level >= TT_LEVELS) g->game_over = 1;
        plat_vibrate(vib_end, 6);
        plat_sound(g->game_over ? TT_SND_GAME : TT_SND_LEVEL);
        go(g, TT_END);
        return;
    }
    for (i = 0; i < L->holes; i++)
        if (near_point(g, &b->holes[L->hole0 + i], b->hole_r)) {
            int l = len2(g->ax, g->ay);
            g->hole_index = i;
            g->hole_degree = l ? (int)(acos((double)((float)g->ay / (float)l)) * 57.29577951308232) : 0;
            if (g->ax > 0) g->hole_degree = 360 - g->hole_degree;
            g->hole_degree += 30;
            g->level_tries++;
            plat_vibrate(vib_hole, 6);
            plat_sound(TT_SND_HOLE);
            go(g, TT_HOLE);
            return;
        }
    if (fabsf(gx) <= .2f && fabsf(gy) <= .2f) gx = gy = 0;
    g->ax = (int)(gx * (float)b->gravity);
    g->ay = (int)(gy * (float)b->gravity);
    memset(&m, 0, sizeof m);
    m.g = g; m.R = big(b->ball_r);
    if (L->facet) {
        int z = zone_at(g, g->x >> 10, g->y >> 10, g->vx, g->vy);
        if (z != g->zone || !g->zone_known) {
            int l;
            if (!g->zone_known) zone_pull(b, z, &g->zone_ax, &g->zone_ay);
            l = len2(g->zone_ax, g->zone_ay);
            v = l ? (int)(((long long)g->vx * g->zone_ax + (long long)g->vy * g->zone_ay) / l) : 0;
            if (v >= b->vib_speed / 2 || -v >= b->vib_speed) m.hit = 1;    /* rolls over an edge */
            zone_pull(b, z, &g->zone_ax, &g->zone_ay);
            g->zone = z; g->zone_known = 1;
        }
        g->ax += g->zone_ax;
        g->ay += g->zone_ay;
    }
    friction = (int)fabsf(g->g[2] * (float)b->friction);
    g->vx = (int)(g->vx + g->ax * TT_STEP_MS * 0.066);
    g->vy = (int)(g->vy + g->ay * TT_STEP_MS * 0.066);
    m.nx = g->x + g->vx;
    m.ny = g->y + g->vy;
    walls(&m, w, L->walls);
    edges(&m);
    m.stop = 1;
    walls(&m, w, L->walls);
    edges(&m);
    v = len2(g->vx, g->vy);
    if (v > b->max_speed) {
        float q = (float)b->max_speed / (float)v;
        g->vx = (int)((float)g->vx * q);
        g->vy = (int)((float)g->vy * q);
    }
    v = len2(g->vx, g->vy);
    if (v > friction) { g->vx -= (int)((long long)g->vx * friction / v); g->vy -= (int)((long long)g->vy * friction / v); }
    else g->vx = g->vy = 0;
    /* not in the original: should the checks above ever miss a wall, the ball stays where it was */
    for (i = 0; i < L->walls; i++)
        if (crosses(w + i, g->x, g->y, m.nx, m.ny)) { m.nx = g->x; m.ny = g->y; g->vx = g->vy = 0; g->guard_hits++; m.hit = 1; break; }
    g->px = g->x; g->py = g->y;
    g->x = m.nx; g->y = m.ny;
    turn_ball(g);
    if (m.hit) { int p[2]; p[0] = 0; p[1] = b->vib_hit; plat_vibrate(p, 2); }
}

/* ---- flow ---- */
static void place_ball(TtGame *g)
{
    const TtLevel *L = &g->board->levels[g->level - 1];
    int i;
    g->x = g->px = big(L->begin.x);
    g->y = g->py = big(L->begin.y);
    g->vx = g->vy = g->ax = g->ay = 0;
    for (i = 0; i < 9; i++) g->roll[i] = i % 4 == 0;
}

static void let_go(TtGame *g) { go(g, TT_PLAY); g->wait_ms = 1000; g->fade_ms = 0; g->acc_ms = 0; g->px = g->x; g->py = g->y; }

void tt_begin_level(TtGame *g, int level)
{
    g->level = level;
    g->level_ms = 0; g->level_tries = 0;
    place_ball(g);
    let_go(g);
}

static void new_game(TtGame *g)
{
    g->total_ms = 0; g->total_tries = 1; g->game_over = 0;
    tt_begin_level(g, 1);
    tt_save(g);
}

static void rank(TtGame *g)
{
    long long v = (long long)g->total_ms;
    int i, n = g->nranks;
    for (i = n; i > 0 && g->ranks[i - 1] > v; i--) if (i < TT_RANKS) g->ranks[i] = g->ranks[i - 1];
    g->rank_mark = -1;
    if (i < TT_RANKS) { g->ranks[i] = v; g->rank_mark = i; if (n < TT_RANKS) g->nranks = n + 1; }
}

int tt_save(const TtGame *g)
{   /* a finished level is saved as the next one's start */
    char tmp[1040];
    FILE *f;
    int i, ok, done = g->screen == TT_END || g->screen == TT_SCORE, over = g->game_over;
    if (!save_file[0] || g->screen == TT_COVER) return 0;
    snprintf(tmp, sizeof tmp, "%s.new", save_file);
    if (!(f = fopen(tmp, "w"))) return 0;
    if (done && !over) {
        const TtPoint *p = &g->board->levels[g->level].begin;
        fprintf(f, "TEETER1 %d %d %d 0 %.0f 0 %d %d %d 0 0", g->board->w, over, g->level + 1, g->total_ms, g->total_tries, big(p->x), big(p->y));
    } else if (g->screen == TT_HOLE) {
        const TtPoint *p = &g->board->levels[g->level - 1].begin;
        fprintf(f, "TEETER1 %d %d %d %.0f %.0f %d %d %d %d 0 0", g->board->w, over, g->level, g->level_ms, g->total_ms, g->level_tries, g->total_tries, big(p->x), big(p->y));
    } else
        fprintf(f, "TEETER1 %d %d %d %.0f %.0f %d %d %d %d %d %d", g->board->w, over, g->level, g->level_ms, g->total_ms, g->level_tries, g->total_tries, g->x, g->y, g->vx, g->vy);
    fprintf(f, " %d %d", g->view3d, g->nranks);
    for (i = 0; i < g->nranks; i++) fprintf(f, " %lld", g->ranks[i]);
    fprintf(f, " END\n");
    ok = !ferror(f);
    if (fclose(f)) ok = 0;
    if (!ok) { remove(tmp); return 0; }
#ifdef _WIN32
    remove(save_file);
#endif
    return rename(tmp, save_file) == 0;
}

static int load(TtGame *g)
{
    TtGame n = *g;
    FILE *f = fopen(save_file, "r");
    char end[8] = "";
    int i, w = 0, ok;
    const TtBoard *b = g->board;
    if (!f) return 0;
    ok = fscanf(f, "TEETER1 %d %d %d %lf %lf %d %d %d %d %d %d %d %d", &w, &n.game_over, &n.level, &n.level_ms, &n.total_ms, &n.level_tries, &n.total_tries,
                &n.x, &n.y, &n.vx, &n.vy, &n.view3d, &n.nranks) == 13 && w == b->w && n.level >= 1 && n.level <= TT_LEVELS && n.nranks >= 0 && n.nranks <= TT_RANKS;
    for (i = 0; ok && i < n.nranks; i++) ok = fscanf(f, "%lld", &n.ranks[i]) == 1;
    ok = ok && fscanf(f, "%7s", end) == 1 && !strcmp(end, "END");
    fclose(f);
    if (!ok) return 0;
    if (n.x < big(b->ball_r) || n.y < big(b->ball_r) || n.x > big(b->w - b->ball_r) || n.y > big(b->h - b->ball_r)) place_ball(&n);
    n.px = n.x; n.py = n.y;
    n.game_over = !!n.game_over;
    *g = n;
    /* a game that has only just been set up is started without a question */
    return n.game_over || n.level > 1 || n.level_tries || n.level_ms > 1500;
}

void tt_init(TtGame *g, const TtBoard *b, const char *path)
{
    memset(g, 0, sizeof *g);
    g->board = b;
    g->level = 1; g->total_tries = 1; g->rank_mark = -1;
    g->g[2] = 9.80665f;
    snprintf(save_file, sizeof save_file, "%s", path ? path : "");
    place_ball(g);
    g->loaded = path && load(g);
    go(g, TT_COVER);
}

void tt_tick(TtGame *g, double ms)
{
    double before = g->t;
    if (ms < 0) ms = 0;
    if (ms > 100) ms = 100;                       /* a hiccup must not throw the ball */
    if (g->dialog) return;
    g->t += ms;
    switch (g->screen) {
    case TT_COVER:                                /* 0.5 s still, 60 pictures (30 x 25 ms, 30 x 50 ms), 0.5 s, fade 1 s */
        if (before < 1250 && g->t >= 1250) plat_sound(TT_SND_LEVEL);
        if (g->t >= 4250) {
            if (!g->have_sensor) { go(g, TT_PLAY); g->dialog = TT_DLG_NOSENSOR; }
            else if (g->loaded) { let_go(g); g->dialog = TT_DLG_CONTINUE; }
            else new_game(g);
        }
        break;
    case TT_PLAY:
        g->level_ms += ms;
        g->fade_ms += (int)ms + 1;
        if (g->wait_ms > 0) { g->wait_ms -= (int)(ms + .5); break; }
        for (g->acc_ms += ms; g->acc_ms >= TT_STEP_MS && g->screen == TT_PLAY; g->acc_ms -= TT_STEP_MS) tt_step(g);
        break;
    case TT_HOLE:                                 /* 20 pictures: 45, 43 ... 7 ms */
        if (g->t >= 520) { place_ball(g); let_go(g); }
        break;
    case TT_END:                                  /* 32 pictures of 50 ms */
        if (g->t >= 1600) { go(g, TT_SCORE); tt_save(g); }
        break;
    case TT_SCORE:
        if (g->t >= 3000) {
            if (g->level < TT_LEVELS) { tt_begin_level(g, g->level + 1); tt_save(g); }
            else { rank(g); go(g, TT_RANK); tt_save(g); }
        }
        break;
    }
}

void tt_touch_board(TtGame *g)
{
    if (g->dialog == TT_DLG_NONE && (g->screen == TT_PLAY || g->screen == TT_HOLE)) {
        if (g->screen == TT_HOLE) { place_ball(g); let_go(g); }
        g->dialog = TT_DLG_QUIT;
        tt_save(g);
    }
}

void tt_leave(TtGame *g)
{
    if (g->screen == TT_HOLE) { place_ball(g); let_go(g); }
    if (g->screen == TT_PLAY && g->dialog == TT_DLG_NONE) g->dialog = TT_DLG_CONTINUE;
    tt_save(g);
}

void tt_enter(TtGame *g) { g->gyro_used = 0; }

int tt_buttons(const TtGame *g, int out[3])
{
    int n = 0;
    switch (g->dialog) {
    case TT_DLG_CONTINUE: if (!g->game_over) out[n++] = TT_BTN_RESUME; out[n++] = TT_BTN_RESTART; return n;
    case TT_DLG_QUIT: out[n++] = TT_BTN_YES; out[n++] = TT_BTN_OPTIONS; out[n++] = TT_BTN_NO; return n;
    case TT_DLG_OPTIONS: out[n++] = TT_BTN_VIEW; out[n++] = TT_BTN_BACK; return n;
    case TT_DLG_NOSENSOR: out[n++] = TT_BTN_QUIT; return n;
    }
    if (g->screen == TT_RANK) { out[n++] = TT_BTN_RESTART; out[n++] = TT_BTN_QUIT; }
    return n;
}

void tt_press(TtGame *g, int button)
{
    int b[3], n = tt_buttons(g, b), i;
    for (i = 0; i < n && b[i] != button; i++) ;
    if (i == n) return;
    switch (button) {
    case TT_BTN_RESUME: case TT_BTN_NO: g->dialog = TT_DLG_NONE; let_go(g); break;
    case TT_BTN_RESTART: g->dialog = TT_DLG_NONE; new_game(g); break;
    case TT_BTN_OPTIONS: g->dialog = TT_DLG_OPTIONS; break;
    case TT_BTN_BACK: g->dialog = TT_DLG_QUIT; tt_save(g); break;
    case TT_BTN_VIEW: g->view3d = !g->view3d; tt_save(g); break;
    case TT_BTN_YES: tt_save(g); plat_quit(); break;
    case TT_BTN_QUIT:
        if (g->screen == TT_RANK) { new_game(g); g->loaded = 0; }
        plat_quit();
        break;
    }
}

/* ---- tilt ---- */
static float up[3], raw[3];
static double last_gyro = -1;
static int rot_now;

static void to_screen(TtGame *g, const float *a)
{
    switch (rot_now & 3) {
    case 0: g->g[0] = -a[0]; g->g[1] = a[1]; break;
    case 1: g->g[0] = a[1]; g->g[1] = a[0]; break;
    case 2: g->g[0] = a[0]; g->g[1] = -a[1]; break;
    default: g->g[0] = -a[1]; g->g[1] = -a[0]; break;
    }
    g->g[2] = a[2];
}

void tt_accel(TtGame *g, float x, float y, float z, double t, int rotation)
{
    rot_now = rotation;
    raw[0] = x; raw[1] = y; raw[2] = z;
    if (!(x * x + y * y + z * z < 1e6f)) return;
    if (!g->have_sensor && g->dialog == TT_DLG_NOSENSOR) { g->dialog = TT_DLG_NONE; if (g->loaded) { let_go(g); g->dialog = TT_DLG_CONTINUE; } else new_game(g); }
    g->have_sensor = 1;
    if (g->gyro_used && (last_gyro < 0 || t - last_gyro > .5 || t < last_gyro - .5)) g->gyro_used = 0;
    if (!g->gyro_used) { memcpy(up, raw, sizeof up); to_screen(g, raw); }     /* as the original: the plain value */
}

/* with a gyroscope: follow its turning at once, let the accelerometer pull slowly, so that shaking the hand does not kick the ball */
void tt_gyro(TtGame *g, float x, float y, float z, double t)
{
    float dt = (float)(t - last_gyro), k, m, c[3];
    int i;
    if (!g->have_sensor || !(x * x + y * y + z * z < 1e4f)) return;
    if (!g->gyro_used || dt <= 0 || dt > .1f) { memcpy(up, raw, sizeof up); last_gyro = t; g->gyro_used = 1; to_screen(g, up); return; }
    last_gyro = t;
    c[0] = y * up[2] - z * up[1]; c[1] = z * up[0] - x * up[2]; c[2] = x * up[1] - y * up[0];
    m = fabsf(sqrtf(raw[0] * raw[0] + raw[1] * raw[1] + raw[2] * raw[2]) - 9.80665f);
    k = dt / (.25f + dt) / (1.f + m);
    for (i = 0; i < 3; i++) { up[i] -= c[i] * dt; up[i] += (raw[i] - up[i]) * k; }
    to_screen(g, up);
}

/* ---- texts ---- */
static const char *const texts[4][TT_S_COUNT] = {
{ "Do you want to continue playing?", "Do you want to quit?", "Restart", "Yes", "No", "Resume", "Quit", "Level %d completed", "Level time", "Level attempts",
  "Total time", "Total attempts", "High scores", "Teeter requires a G-Sensor (accelerometer) on the phone to play. Your phone does not have this feature. Teeter will now close.",
  "Options", "View: Original", "View: 3D", "Back", "Tilt", "accelerometer + gyroscope", "accelerometer" },
{ "是否继续进行游戏?", "是否退出?", "重新开始", "是", "否", "继续", "退出", "第 %d 关", "过关时间", "过关尝试次数",
  "总时间", "总次数", "最高得分", "Teeter 需要手机上装有 G-Sensor (重力感应器) 才能播放。您的手机无此功能。Teeter 将关闭。",
  "选项", "画面：原版", "画面：3D", "返回", "倾斜", "加速度计 + 陀螺仪", "加速度计" },
{ "是否要繼續進行遊戲？", "是否要離開？", "重新開始", "是", "否", "繼續", "離開", "第 %d 關過關", "過關時間", "闖關次數",
  "總時間", "總次數", "排行榜", "您的手機上必須要有 G-Sensor (加速感測器) 才能玩 Teeter。但由於您的手機沒有此功能，因此 Teeter 即將關閉。",
  "選項", "畫面：原版", "畫面：3D", "返回", "傾斜", "加速感測器 + 陀螺儀", "加速感測器" },
{ "ゲームを続けますか？", "終了しますか?", "初めから", "はい", "いいえ", "再開", "終了", "レベル %d 完了", "レベル時間", "試行レベル",
  "合計時間", "試行回数", "ハイスコア", "Teeter をプレイするには、電話に G-Sensor (加速度計) が必要です。この電話には、この機能がありません。Teeter は終了します。",
  "オプション", "表示：オリジナル", "表示：3D", "戻る", "傾き", "加速度計 + ジャイロ", "加速度計" } };
static int lang;

void tt_language(const char *c)
{
    lang = 0;
    if (!strncmp(c, "ja", 2)) lang = 3;
    else if (!strncmp(c, "zh", 2)) lang = strstr(c, "Hant") || strstr(c, "TW") || strstr(c, "HK") || strstr(c, "MO") ? 2 : 1;
}

const char *tt_text(int id) { return texts[lang][id]; }

int tt_button_text(const TtGame *g, int b)
{
    switch (b) {
    case TT_BTN_RESUME: return TT_S_RESUME;
    case TT_BTN_RESTART: return TT_S_RESTART;
    case TT_BTN_YES: return TT_S_YES;
    case TT_BTN_NO: return TT_S_NO;
    case TT_BTN_OPTIONS: return TT_S_OPTIONS;
    case TT_BTN_VIEW: return g->view3d ? TT_S_VIEW3 : TT_S_VIEW2;
    case TT_BTN_BACK: return TT_S_BACK;
    default: return TT_S_QUIT;
    }
}
