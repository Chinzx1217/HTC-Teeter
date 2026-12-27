/* Teeter: picture with OpenGL ES 2.0. Original look = HTC's pictures, laid out as the original does; 3D view = the same board with depth. */
#include "teeter.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>
#if defined(TT_TEST_GL)
#include TT_TEST_GL
#elif defined(__APPLE__)
#include <OpenGLES/ES2/gl.h>
#else
#include <GLES2/gl2.h>
#endif

typedef struct { float x, y, z, u, v, nx, ny, nz; unsigned char c[4]; } Vtx;
typedef struct { GLuint id; int w, h; } Tex;
enum { MAXV = 6000, TEXTS = 40 };

static const unsigned char *pak;
static size_t pak_size;
static Vtx vb[MAXV];
static int nv;
static GLuint cur, white, flat, solid, hole_p, ball_p;
static Tex maze, facet, cover, ball, goal, hole, shadow, endanim, holeanim, splash;
static int splash_n;
static struct { char s[400]; int px, bold, max; Tex t; unsigned used; } tc[TEXTS];
static unsigned tick;
static int SW = 1, SH = 1;
static float S = 1, OX, OY;               /* board pixel -> screen pixel */
static float tilt[9], cam[3];             /* 3D: board -> world, camera seen from the board */
static const float DIST = 1500.f;
static void flush(void);

/* ---- textures ---- */
static unsigned rd(const unsigned char *p) { return p[0] | p[1] << 8 | p[2] << 16 | (unsigned)p[3] << 24; }

static Tex upload(int w, int h, int ch, const void *px, GLuint reuse)
{
    Tex t;
    flush();                                  /* what waits still needs the texture that is bound now */
    t.w = w; t.h = h; t.id = reuse;
    if (!t.id) glGenTextures(1, &t.id);
    glBindTexture(GL_TEXTURE_2D, t.id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, ch == 4 ? GL_RGBA : GL_RGB, w, h, 0, ch == 4 ? GL_RGBA : GL_RGB, GL_UNSIGNED_BYTE, px);
    cur = 0;
    return t;
}

static Tex picture(const char *name, GLuint reuse)
{
    Tex none = { 0, 0, 0 };
    unsigned i, n;
    if (!pak || pak_size < 8 || memcmp(pak, "TTPK", 4)) return none;
    n = rd(pak + 4);
    for (i = 0; i < n && 8 + 44 * (i + 1) <= pak_size; i++) {
        const unsigned char *e = pak + 8 + 44 * i;
        if (!strncmp((const char *)e, name, 24)) {
            int w = (int)rd(e + 24), h = (int)rd(e + 28), ch = (int)rd(e + 32), y, x;
            uLongf len = (uLongf)w * h * ch;
            unsigned char *px = (unsigned char *)malloc(len);
            Tex t = none;
            if (px && rd(e + 40) + (size_t)rd(e + 36) <= pak_size && uncompress(px, &len, pak + rd(e + 40), rd(e + 36)) == Z_OK) {
                for (y = 0; y < h; y++) { unsigned char *r = px + (size_t)y * w * ch; for (x = ch; x < w * ch; x++) r[x] = (unsigned char)(r[x] + r[x - ch]); }
                t = upload(w, h, ch, px, reuse);
            }
            free(px);
            return t;
        }
    }
    return none;
}

static void drop(Tex *t) { if (t->id) flush(), glDeleteTextures(1, &t->id); memset(t, 0, sizeof *t); }
static Tex *want(Tex *t, const char *name) { if (!t->id) *t = picture(name, 0); return t; }

/* ---- programs ---- */
#define HEAD "#ifdef GL_ES\nprecision mediump float;\n#endif\n"
static const char VS[] =
    "attribute vec3 p; attribute vec2 t; attribute vec3 n; attribute vec4 c;"
    "uniform mat3 tilt; uniform vec4 fit; uniform float dist; uniform vec3 at; uniform float r;"
    "varying vec2 uv; varying vec4 col; varying vec3 nw; varying vec3 pb;"
    "void main(){ vec3 b=p*r+at; vec3 w=tilt*b; float d=1.0-w.z*dist;"
    " gl_Position=vec4(w.x*fit.x+fit.z*d, w.y*fit.y+fit.w*d, -w.z*0.001, d); uv=t; col=c; nw=tilt*n; pb=p; }";
static const char FS_FLAT[] = HEAD "varying vec2 uv; varying vec4 col; uniform sampler2D s; void main(){ gl_FragColor=texture2D(s,uv)*col; }";
static const char FS_SOLID[] = HEAD
    "varying vec2 uv; varying vec4 col; varying vec3 nw; uniform sampler2D s;"
    "void main(){ vec3 n=normalize(nw); float l=max(dot(n,vec3(-0.371,0.557,0.743)),0.0); float g=pow(max(dot(n,normalize(vec3(-0.371,0.557,1.743))),0.0),24.0);"
    " vec4 t=texture2D(s,uv)*col; gl_FragColor=vec4(t.rgb*(0.55+1.0*l)+vec3(0.10*g)*col.a, t.a); }";
/* a look into a round hole: follow the eye's ray down to the floor or the inner wall */
static const char FS_HOLE[] = HEAD
    "varying vec2 uv; varying vec4 col; uniform vec3 eye; uniform float deep; uniform float glow;"
    "void main(){ float e=length(uv); if(e>1.0) discard; vec3 d=normalize(vec3(uv,0.0)-eye);"
    " float a=dot(d.xy,d.xy)+0.00001, b=dot(uv,d.xy), k=(-b+sqrt(max(b*b+a*(1.0-e*e),0.0)))/a; float f=deep/max(-d.z,0.05); vec3 c;"
    " if(k<f){ vec2 q=uv+d.xy*k; float z=k*-d.z/deep; c=mix(vec3(0.30),vec3(0.02),z)*(0.55+0.45*dot(q,vec2(0.55,-0.83))); c+=glow*vec3(0.18,0.42,0.0)*z; }"
    " else { vec2 q=uv+d.xy*f; float o=smoothstep(1.0,0.55,length(q)); c=mix(vec3(0.015),vec3(0.05),o); c=mix(c,mix(vec3(0.20,0.50,0.0),vec3(0.55,0.90,0.12),0.5+0.5*dot(q,vec2(-0.4,0.6)))*(0.45+0.55*o),glow); }"
    " c+=vec3(0.22)*smoothstep(0.94,0.98,e)*(0.6+0.6*dot(uv,vec2(0.55,-0.83)));"
    " gl_FragColor=vec4(c,1.0)*smoothstep(1.0,0.975,e); }";
static const char FS_BALL[] = HEAD
    "varying vec3 nw; varying vec3 pb; varying vec4 col; uniform mat3 roll; uniform vec4 pit; uniform float r;"
    "void main(){ if(pit.w>0.0){ vec3 q=pb*r+vec3(pit.xy,pit.z); if(q.z<0.0 && length(q.xy)>pit.w) discard; }"
    " vec3 n=normalize(nw); vec3 v=vec3(0.0,0.0,1.0); vec3 m=reflect(-v,n);"
    " float up=m.y*0.6-m.x*0.4+m.z*0.35; float s=mix(0.10,0.62,smoothstep(-0.7,0.9,up)); s+=0.30*smoothstep(0.50,0.62,up)*(1.0-smoothstep(0.75,0.95,up));"
    " s*=0.55+0.45*n.z; s+=0.10*(1.0-n.z);"
    " vec3 o=roll*pb; float g=min(min(abs(o.x),abs(o.y)),abs(o.z)); s*=0.72+0.28*smoothstep(0.02,0.045,g);"
    " float h=pow(max(dot(m,vec3(-0.371,0.557,0.743)),0.0),60.0); gl_FragColor=vec4(vec3(s)*vec3(0.97,0.99,1.03)+vec3(h),1.0)*col; }";

static GLuint shader(GLenum kind, const char *src)
{
    GLuint s = glCreateShader(kind);
    GLint ok = 0;
    glShaderSource(s, 1, &src, NULL);
    glCompileShader(s);
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) { char log[600] = ""; glGetShaderInfoLog(s, sizeof log, NULL, log); fprintf(stderr, "teeter shader: %s\n", log); }
    return s;
}

static GLuint program(const char *fs)
{
    static const char *names[4] = { "p", "t", "n", "c" };
    GLuint p = glCreateProgram();
    int i;
    glAttachShader(p, shader(GL_VERTEX_SHADER, VS));
    glAttachShader(p, shader(GL_FRAGMENT_SHADER, fs));
    for (i = 0; i < 4; i++) glBindAttribLocation(p, (GLuint)i, names[i]);
    glLinkProgram(p);
    return p;
}

/* fit: board units (x right, y up, middle of the board = 0) to the screen */
static void use(GLuint p, int three)
{
    static const float one[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
    float k = three ? .84f : 1.f;
    glUseProgram(p);
    glUniformMatrix3fv(glGetUniformLocation(p, "tilt"), 1, GL_FALSE, three ? tilt : one);
    glUniform4f(glGetUniformLocation(p, "fit"), 2 * S * k / SW, 2 * S * k / SH, 2 * (OX + 640 * S) / SW - 1, 1 - 2 * (OY + 360 * S) / SH);
    glUniform1f(glGetUniformLocation(p, "dist"), three ? 1.f / DIST : 0.f);
    glUniform3f(glGetUniformLocation(p, "at"), 0, 0, 0);
    glUniform1f(glGetUniformLocation(p, "r"), 1);
    glUniform1i(glGetUniformLocation(p, "s"), 0);
}

static void flush(void)
{
    if (nv) glDrawArrays(GL_TRIANGLES, 0, nv);
    nv = 0;
}

static void tex(GLuint t) { if (t != cur) { flush(); glBindTexture(GL_TEXTURE_2D, t); cur = t; } }

static void vert(float x, float y, float z, float u, float v, const float *n, const unsigned char *c)
{
    Vtx *q = &vb[nv++];
    q->x = x; q->y = y; q->z = z; q->u = u; q->v = v;
    q->nx = n[0]; q->ny = n[1]; q->nz = n[2];
    memcpy(q->c, c, 4);
}

static void room(int n) { if (nv + n > MAXV) flush(); }
static const float NZ[3] = { 0, 0, 1 };
static unsigned char COL[2][4] = { { 255, 255, 255, 255 }, { 255, 255, 255, 255 } };   /* top, bottom */

static void color2(unsigned top, unsigned bottom)       /* 0xAARRGGBB, not premultiplied */
{
    unsigned v[2];
    int i;
    v[0] = top; v[1] = bottom;
    for (i = 0; i < 2; i++) {
        unsigned a = v[i] >> 24;
        COL[i][0] = (unsigned char)((v[i] >> 16 & 255) * a / 255); COL[i][1] = (unsigned char)((v[i] >> 8 & 255) * a / 255);
        COL[i][2] = (unsigned char)((v[i] & 255) * a / 255); COL[i][3] = (unsigned char)a;
    }
}
static void color(unsigned c) { color2(c, c); }

/* a rectangle in board pixels (y down, 0,0 = the board's top left corner), turned by deg about its middle */
static void quad(float x, float y, float w, float h, float u0, float v0, float u1, float v1, float z, float deg)
{
    static const int o[6] = { 0, 1, 2, 2, 1, 3 };
    float mx = x + w / 2 - 640, my = 360 - y - h / 2, c = 1, s = 0;
    int i;
    if (deg != 0) { c = cosf(deg * .01745329f); s = sinf(deg * .01745329f); }
    room(6);
    for (i = 0; i < 6; i++) {
        int k = o[i], r = k & 1, d = k >> 1;
        float px = r ? w / 2 : -w / 2, py = d ? h / 2 : -h / 2;                     /* y down here */
        vert(mx + px * c - py * s, my - (px * s + py * c), z, r ? u1 : u0, d ? v1 : v0, NZ, COL[d]);
    }
}

static void pic(const Tex *t, float x, float y, float w, float h) { tex(t->id); quad(x, y, w, h, 0, 0, 1, 1, 0, 0); }
static void box(float x, float y, float w, float h) { tex(white); quad(x, y, w, h, 0, 0, 1, 1, 0, 0); }

/* ---- words ---- */
static const Tex *words(const char *s, float size, int bold, float max)
{
    int px = (int)(size * S + .5f), mx = max > 0 ? (int)(max * S) : 0, i, old = 0;
    unsigned char *a;
    if (px < 6) px = 6;
    for (i = 0; i < TEXTS; i++) {
        if (tc[i].t.id && tc[i].px == px && tc[i].bold == bold && tc[i].max == mx && !strcmp(tc[i].s, s)) { tc[i].used = tick; return &tc[i].t; }
        if (tc[i].used < tc[old].used) old = i;
    }
    flush();
    drop(&tc[old].t);
    snprintf(tc[old].s, sizeof tc[old].s, "%s", s);
    tc[old].px = px; tc[old].bold = bold; tc[old].max = mx; tc[old].used = tick;
    {
        int w = 0, h = 0;
        a = plat_text(s, px, bold, mx, &w, &h);
        if (a && w > 0 && h > 0) {
            unsigned char *p = (unsigned char *)malloc((size_t)w * h * 4);
            if (p) { for (i = 0; i < w * h; i++) memset(p + i * 4, a[i], 4); tc[old].t = upload(w, h, 4, p, 0); free(p); }
        }
        free(a);
    }
    return &tc[old].t;
}

/* align: 0 left, 1 middle, 2 right of x; y = top of the line box, or its middle with vmid */
static float say(const char *s, float size, int bold, float max, float x, float y, int align, int vmid)
{
    const Tex *t = words(s, size, bold, max);
    float w = t->w / S, h = t->h / S;
    x -= align * w / 2;
    if (vmid) y -= h / 2;
    x = floorf(x * S + OX + .5f) - OX; y = floorf(y * S + OY + .5f) - OY;            /* whole screen pixels: sharp */
    if (t->id) pic(t, x / S, y / S, w, h);
    return h;
}

/* ---- the board, original look ---- */
static void nine(const TtRect *w)
{   /* the bar's shadow: 24 x 24, column and row 11 stretch */
    float x[4], y[4], u[4] = { 0, 11 / 24.f, 12 / 24.f, 1 };
    float X = w->l - 7.f, Y = w->t - 8.f, W = w->r - w->l + 14.f, H = w->b - w->t + 15.f, k;
    int i, j;
    k = W < 23 ? W / 23 : 1; x[0] = X; x[1] = X + 11 * k; x[2] = X + W - 12 * k; x[3] = X + W;
    k = H < 23 ? H / 23 : 1; y[0] = Y; y[1] = Y + 11 * k; y[2] = Y + H - 12 * k; y[3] = Y + H;
    for (j = 0; j < 3; j++) for (i = 0; i < 3; i++) if (x[i + 1] > x[i] && y[j + 1] > y[j])
        quad(x[i], y[j], x[i + 1] - x[i], y[j + 1] - y[j], u[i], u[j], u[i + 1], u[j + 1], 0, 0);
}

static const Tex *ground(const TtLevel *L)
{
    return L->facet ? want(&facet, "facet") : want(&maze, "maze");
}

static void round_pic(const Tex *t, TtPoint p, float d) { pic(t, p.x - d / 2, p.y - d / 2, d, d); }

static void board2d(const TtGame *g)
{
    const TtBoard *b = g->board;
    const TtLevel *L = &b->levels[g->level - 1];
    const TtRect *w = b->walls + L->wall0;
    const Tex *bg = ground(L);
    int i;
    pic(bg, 0, 0, 1280, 720);
    round_pic(want(&goal, "end"), L->end, b->end_ratio * b->end_r * 2);
    want(&hole, "hole");
    for (i = 0; i < L->holes; i++) round_pic(&hole, b->holes[L->hole0 + i], b->hole_ratio * b->hole_r * 2);
    tex(want(&shadow, "shadow")->id);
    for (i = 0; i < L->walls * 2; i++) nine(w + i / 2);      /* the original lays each shadow twice */
    tex(bg->id);
    for (i = 0; i < L->walls; i++) {
        const TtRect *r = w + i;
        quad(r->l, r->t, r->r - r->l, r->b - r->t, r->l / 1280.f, r->t / 720.f, r->r / 1280.f, r->b / 720.f, 0, 0);
    }
}

static void ball_at(const TtGame *g, float *x, float *y)
{
    float a = g->wait_ms > 0 || g->dialog ? 1.f : (float)(g->acc_ms / TT_STEP_MS);
    if (a > 1) a = 1;
    *x = (g->px + (g->x - g->px) * a) / 1024.f;
    *y = (g->py + (g->y - g->py) * a) / 1024.f;
}

static void end_picture(const TtGame *g, float z)
{
    const TtPoint *p = &g->board->levels[g->level - 1].end;
    int n = (int)(g->t / 50), r = (int)(g->board->end_anim_ratio * g->board->ball_r);
    if (n > 31) return;
    tex(want(&endanim, "endanim")->id);
    quad((float)(p->x - r), (float)(p->y - r), r * 2.f, r * 2.f, (n % 8 + .005f) / 8, (n / 8 + .005f) / 4, (n % 8 + .995f) / 8, (n / 8 + .995f) / 4, z, 0);
}

static void actors2d(const TtGame *g)
{
    const TtBoard *b = g->board;
    if (g->screen == TT_PLAY) {
        float x, y, h = (float)(int)(b->ball_ratio * b->ball_r);
        ball_at(g, &x, &y);
        color((unsigned)(g->fade_ms < 500 ? g->fade_ms / 2 : 255) << 24 | 0xffffff);
        pic(want(&ball, "ball"), x - h, y - h, h * 2, h * 2);
        color(0xffffffff);
    } else if (g->screen == TT_HOLE) {
        const TtPoint *p = &b->holes[b->levels[g->level - 1].hole0 + g->hole_index];
        float r = (float)(int)(b->hole_anim_ratio * b->ball_r);
        int n = 0, t = (int)g->t;
        while (n < 20 && t >= 45 - n * 2) { t -= 45 - n * 2; n++; }
        if (n > 19) return;
        tex(want(&holeanim, "holeanim")->id);
        quad(p->x - r, p->y - r, r * 2, r * 2, (n % 5 + .005f) / 5, (n / 5 + .005f) / 4, (n % 5 + .995f) / 5, (n / 5 + .995f) / 4, 0, (float)g->hole_degree);
    } else if (g->screen == TT_END) end_picture(g, 0);
}

/* ---- the board, 3D ---- */
static void block(const Tex *t, float l, float tp, float r, float b, float z0, float z1)
{
    static const float n[4][3] = { { 0, 1, 0 }, { 1, 0, 0 }, { 0, -1, 0 }, { -1, 0, 0 } };
    float x0 = l - 640, x1 = r - 640, y0 = 360 - tp, y1 = 360 - b, u0 = l / 1280, u1 = r / 1280, v0 = tp / 720, v1 = b / 720;
    float c[5][4];
    int i, k;
    c[0][0] = x0; c[0][1] = y0; c[0][2] = u0; c[0][3] = v0;
    c[1][0] = x1; c[1][1] = y0; c[1][2] = u1; c[1][3] = v0;
    c[2][0] = x1; c[2][1] = y1; c[2][2] = u1; c[2][3] = v1;
    c[3][0] = x0; c[3][1] = y1; c[3][2] = u0; c[3][3] = v1;
    memcpy(c[4], c[0], sizeof c[0]);
    tex(t->id);
    room(30);
    for (i = 0; i < 4; i++) {
        const float *a = c[i], *d = c[i + 1];
        vert(a[0], a[1], z1, a[2], a[3], n[i], COL[1]); vert(a[0], a[1], z0, a[2], a[3], n[i], COL[1]); vert(d[0], d[1], z0, d[2], d[3], n[i], COL[1]);
        vert(a[0], a[1], z1, a[2], a[3], n[i], COL[1]); vert(d[0], d[1], z0, d[2], d[3], n[i], COL[1]); vert(d[0], d[1], z1, d[2], d[3], n[i], COL[1]);
    }
    for (k = 0; k < 6; k++) { static const int o[6] = { 0, 1, 2, 0, 2, 3 }; const float *a = c[o[k]]; vert(a[0], a[1], z1, a[2], a[3], NZ, COL[0]); }
}

static const float HIGH = 34;

static void wall_shadow(const TtRect *w)
{   /* outline of the bar and of the same bar moved away from the light */
    float dx = HIGH * .5f, dy = HIGH * .75f, l = (float)w->l, t = (float)w->t, r = (float)w->r, b = (float)w->b;
    float p[6][2];
    int i;
    p[0][0] = l; p[0][1] = t; p[1][0] = r; p[1][1] = t; p[2][0] = r + dx; p[2][1] = t + dy; p[3][0] = r + dx; p[3][1] = b + dy; p[4][0] = l + dx; p[4][1] = b + dy; p[5][0] = l; p[5][1] = b;
    room(12);
    for (i = 1; i < 5; i++) {
        const float *q[3];
        int k;
        q[0] = p[0]; q[1] = p[i]; q[2] = p[i + 1];
        for (k = 0; k < 3; k++) vert(q[k][0] - 640, 360 - q[k][1], .5f, .5f, .5f, NZ, COL[0]);
    }
}

static void hole3d(TtPoint p, float r, float deep, float glow)
{
    float ex = (cam[0] - (p.x - 640)) / r, ey = (cam[1] - (360 - p.y)) / r, ez = cam[2] / r;
    glUniform3f(glGetUniformLocation(hole_p, "eye"), ex, ey, ez);
    glUniform1f(glGetUniformLocation(hole_p, "deep"), deep);
    glUniform1f(glGetUniformLocation(hole_p, "glow"), glow);
    quad(p.x - r, p.y - r, r * 2, r * 2, -1, 1, 1, -1, 0, 0);
    flush();
}

static void sphere(const TtGame *g, float x, float y, float z, float alpha, const float *pit)
{
    enum { A = 28, B = 16 };
    float R = (float)g->board->ball_r, m[9];
    int i, j, k;
    glUseProgram(ball_p); use(ball_p, 1);
    /* roll is kept for y down; the picture has y up; columns of the matrix = rows here, which also turns it back into the ball's own axes */
    for (i = 0; i < 3; i++) for (j = 0; j < 3; j++) m[j * 3 + i] = g->roll[j * 3 + i] * ((i == 1) != (j == 1) ? -1.f : 1.f);
    glUniformMatrix3fv(glGetUniformLocation(ball_p, "roll"), 1, GL_FALSE, m);
    glUniform3f(glGetUniformLocation(ball_p, "at"), x - 640, 360 - y, z);
    glUniform1f(glGetUniformLocation(ball_p, "r"), R);
    if (pit) glUniform4f(glGetUniformLocation(ball_p, "pit"), x - pit[0], pit[1] - y, z, pit[2]);
    else glUniform4f(glGetUniformLocation(ball_p, "pit"), 0, 0, 0, 0);
    color((unsigned)(alpha * 255) << 24 | 0xffffff);
    glEnable(GL_CULL_FACE);
    for (j = 0; j < B; j++) for (i = 0; i < A; i++) {
        static const int o[6][2] = { { 0, 0 }, { 0, 1 }, { 1, 1 }, { 0, 0 }, { 1, 1 }, { 1, 0 } };
        room(6);
        for (k = 0; k < 6; k++) {
            float a = (i + o[k][0]) * 6.2831853f / A, b = (j + o[k][1]) * 3.1415927f / B, n[3];
            n[0] = sinf(b) * cosf(a); n[1] = sinf(b) * sinf(a); n[2] = cosf(b);
            vert(n[0], n[1], n[2], 0, 0, n, COL[0]);
        }
    }
    flush();
    glDisable(GL_CULL_FACE);
    color(0xffffffff);
}

static void blob(float x, float y, float r, float alpha)
{   /* soft round shadow: a fan, dark in the middle */
    int i;
    float cx = x - 640, cy = 360 - y;
    unsigned char in[4], out[4] = { 0, 0, 0, 0 }, mid[4] = { 0, 0, 0, 0 };
    in[0] = in[1] = in[2] = 0; in[3] = (unsigned char)(alpha * 255); mid[3] = (unsigned char)(alpha * 170);
    tex(white);
    for (i = 0; i < 24; i++) {
        float a = i * .2617994f, b = a + .2617994f, ax = cosf(a), ay = sinf(a), bx = cosf(b), by = sinf(b), k = .7f * r;
        room(9);
        vert(cx, cy, 0, 0, 0, NZ, in); vert(cx + ax * k, cy + ay * k, 0, 0, 0, NZ, mid); vert(cx + bx * k, cy + by * k, 0, 0, 0, NZ, mid);
        vert(cx + ax * k, cy + ay * k, 0, 0, 0, NZ, mid); vert(cx + ax * r, cy + ay * r, 0, 0, 0, NZ, out); vert(cx + bx * r, cy + by * r, 0, 0, 0, NZ, out);
        vert(cx + ax * k, cy + ay * k, 0, 0, 0, NZ, mid); vert(cx + bx * r, cy + by * r, 0, 0, 0, NZ, out); vert(cx + bx * k, cy + by * k, 0, 0, 0, NZ, mid);
    }
    flush();
}

static void lean(const TtGame *g)
{   /* the board leans as the phone does, half as far, at most 13 degrees */
    float a = atan2f(g->g[0], fabsf(g->g[2]) + 4.f) * .6f, b = atan2f(g->g[1], fabsf(g->g[2]) + 4.f) * .6f, ca, sa, cb, sb;
    static float fa, fb;
    if (a > .23f) a = .23f;
    if (a < -.23f) a = -.23f;
    if (b > .23f) b = .23f;
    if (b < -.23f) b = -.23f;
    fa += (a - fa) * .25f; fb += (b - fb) * .25f;
    ca = cosf(fa); sa = sinf(fa); cb = cosf(fb); sb = sinf(fb);
    /* columns: where the board's x, y, z axes go. right side down for a > 0, near side down for b > 0 */
    tilt[0] = ca; tilt[1] = sa * sb;  tilt[2] = -sa * cb;
    tilt[3] = 0;  tilt[4] = cb;       tilt[5] = sb;
    tilt[6] = sa; tilt[7] = -ca * sb; tilt[8] = ca * cb;
    /* the eye is at (0, 0, DIST) in the world: turn it back into the board */
    cam[0] = tilt[2] * DIST; cam[1] = tilt[5] * DIST; cam[2] = tilt[8] * DIST;
}

static void board3d(const TtGame *g)
{
    const TtBoard *b = g->board;
    const TtLevel *L = &b->levels[g->level - 1];
    const TtRect *w = b->walls + L->wall0;
    const Tex *bg = ground(L);
    float x = 0, y = 0, z = (float)b->ball_r, pit[3], R = (float)b->ball_r;
    int i, balls = g->screen == TT_PLAY || g->screen == TT_HOLE;
    lean(g);
    if (balls) ball_at(g, &x, &y);
    use(solid, 1);
    color(0xffc8c8c8);
    pic(bg, 0, 0, 1280, 720);
    flush();
    use(hole_p, 1);
    hole3d(L->end, b->end_r * .96f, .55f, 1);
    for (i = 0; i < L->holes; i++) hole3d(b->holes[L->hole0 + i], (float)b->hole_r * .96f, 1.7f, 0);
    use(flat, 1);
    tex(white);
    glEnable(GL_DEPTH_TEST);                       /* every spot of the ground is darkened once only */
    glDepthFunc(GL_LESS);
    color(0x80000000);
    for (i = 0; i < L->walls; i++) wall_shadow(w + i);
    { TtRect r[2] = { { -30, -30, 1310, 0 }, { -30, -30, 0, 750 } }; wall_shadow(&r[0]); wall_shadow(&r[1]); }
    flush();
    glDisable(GL_DEPTH_TEST);
    color(0xffffffff);
    if (g->screen == TT_PLAY) blob(x + R * .45f, y + R * .68f, R * 1.25f, g->fade_ms < 500 ? g->fade_ms / 850.f : .59f);
    if (g->screen == TT_HOLE) {                    /* down it goes, seen only inside the hole */
        const TtPoint *p = &b->holes[L->hole0 + g->hole_index];
        float k = (float)(g->t / 420), e;
        if (k > 1) k = 1;
        e = 1 - (1 - k) * (1 - k);
        x += (p->x - x) * e; y += (p->y - y) * e;
        z = R - 170 * k * k;
        pit[0] = (float)p->x; pit[1] = (float)p->y; pit[2] = b->hole_r * .96f;
        sphere(g, x, y, z, 1 - .75f * k * k, pit);
    }
    use(solid, 1);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    color2(0xffffffff, 0xffb0b0b0);
    for (i = 0; i < L->walls; i++) block(bg, (float)w[i].l, (float)w[i].t, (float)w[i].r, (float)w[i].b, 0, HIGH);
    color2(0xffc0c0c0, 0xff909090);                /* frame round the board */
    block(want(&maze, "maze"), -28, -28, 1308, 0, -40, HIGH); block(&maze, -28, 720, 1308, 748, -40, HIGH);
    block(&maze, -28, 0, 0, 720, -40, HIGH); block(&maze, 1280, 0, 1308, 720, -40, HIGH);
    flush();
    color(0xffffffff);
    if (g->screen == TT_PLAY) sphere(g, x, y, z, g->fade_ms < 500 ? g->fade_ms / 500.f : 1, NULL);
    glDisable(GL_DEPTH_TEST);
    if (g->screen == TT_END) { use(flat, 1); end_picture(g, R); flush(); }
}

/* ---- pages and dialogs ---- */
static void clock_text(char *s, size_t n, double ms)
{
    long long t = (long long)(ms / 1000);
    snprintf(s, n, "%02d:%02d:%02d", (int)(t / 3600), (int)(t / 60 % 60), (int)(t % 60));
}

static void line(int id, const char *v, float y, int bottom)
{
    const Tex *t = words(tt_text(id), 40, 1, 0);
    if (bottom) y -= t->h / S;
    say(tt_text(id), 40, 1, 0, 160, y, 0, 0);
    say(v, 40, 1, 0, 1120, y, 2, 0);
}

static void score_page(const TtGame *g)
{
    char s[128];
    snprintf(s, sizeof s, tt_text(TT_S_LEVEL), g->score_level);
    say(s, 68, 1, 0, 640, 60, 1, 0);
    clock_text(s, sizeof s, g->level_ms); line(TT_S_LTIME, s, 352, 1);
    snprintf(s, sizeof s, "%d", g->level_tries); line(TT_S_LTRIES, s, 352, 0);
    clock_text(s, sizeof s, g->total_ms); line(TT_S_TTIME, s, 571, 1);
    snprintf(s, sizeof s, "%d", g->total_tries); line(TT_S_TTRIES, s, 571, 0);
}

static void button(const TtGame *g, int id, const float *r)
{
    color2(0xffe8e8e8, 0xffa8a8a8);
    box(r[0], r[1], r[2], r[3]);
    color(0xff202020);
    say(tt_text(tt_button_text(g, id)), 36, 0, 0, r[0] + r[2] / 2, r[1] + r[3] / 2, 1, 1);
    color(0xffffffff);
}

static float dlg_top(const TtGame *g) { return g->dialog == TT_DLG_NOSENSOR ? 140.f : 195.f; }
static float dlg_high(const TtGame *g) { return g->dialog == TT_DLG_NOSENSOR ? 440.f : 330.f; }

static int places(const TtGame *g, int *id, float r[3][4])
{
    int n = tt_buttons(g, id), i;
    for (i = 0; i < n; i++) {
        float x = 200, w = 880, y = 584, h = 88;
        if (g->dialog) { x = 260; w = 760; y = dlg_top(g) + dlg_high(g) - 108; }
        r[i][2] = (w - 16 * (n - 1)) / n; r[i][3] = h;
        r[i][0] = x + i * (r[i][2] + 16); r[i][1] = y;
    }
    return n;
}

static void rank_page(const TtGame *g)
{
    char s[64];
    int i, id[3], n;
    float r[3][4];
    say(tt_text(TT_S_RANKS), 68, 1, 0, 640, 40, 1, 0);
    for (i = 0; i < g->nranks; i++) {
        float y = 150 + i * 83.f;
        clock_text(s, sizeof s, (double)g->ranks[i]);
        if (i == g->rank_mark) { box(200, y, 880, 83); color(0xff000000); }
        say(s, 48, 0, 0, 640, y + 41, 1, 1);
        color(0xffffffff);
    }
    if (!g->dialog) { n = places(g, id, r); for (i = 0; i < n; i++) button(g, id[i], r[i]); }
}

static void dialog(const TtGame *g)
{
    int id[3], n, i, m = g->dialog == TT_DLG_QUIT ? TT_S_QUIT_Q : g->dialog == TT_DLG_NOSENSOR ? TT_S_NOSENSOR : TT_S_CONTINUE;
    float r[3][4], y = dlg_top(g), h = dlg_high(g);
    color(0x90000000);
    box(-3000, -3000, 7280, 6720);
    color(0xff9a9a9a); box(237, y - 3, 806, h + 6);
    color2(0xff3c3c3c, 0xff141414); box(240, y, 800, h);
    color2(0xff585858, 0xff2c2c2c); box(240, y, 800, 78);
    color(0xff6fb000); box(240, y + 78, 800, 3);
    color(0xffffffff);
    say(g->dialog == TT_DLG_OPTIONS ? tt_text(TT_S_OPTIONS) : "Teeter", 42, 1, 0, 270, y + 39, 0, 1);
    if (g->dialog == TT_DLG_OPTIONS) {              /* the sensor, live */
        char s[200];
        snprintf(s, sizeof s, "%s   X %+.1f   Y %+.1f   Z %+.1f", tt_text(TT_S_SENSOR), g->g[0], g->g[1], g->g[2]);
        say(s, 34, 0, 0, 270, y + 122, 0, 1);
        color(0xffb0b0b0);
        say(tt_text(g->gyro_used ? TT_S_GYRO : TT_S_NOGYRO), 30, 0, 0, 270, y + 176, 0, 1);
        color(0xffffffff);
    } else say(tt_text(m), 38, 0, 740, 270, y + 78 + (h - 78 - 108) / 2, 0, 1);
    n = places(g, id, r);
    for (i = 0; i < n; i++) button(g, id[i], r[i]);
}

int view_hit(const TtGame *g, float x, float y)
{
    int id[3], i, n;
    float r[3][4];
    n = places(g, id, r);
    x = (x - OX) / S; y = (y - OY) / S;
    for (i = 0; i < n; i++) if (x >= r[i][0] - 8 && y >= r[i][1] - 14 && x < r[i][0] + r[i][2] + 8 && y < r[i][1] + r[i][3] + 14) return id[i];
    return TT_BTN_NONE;
}

/* ---- */
void view_gl_start(const void *data, size_t size)
{
    static const unsigned char w[16] = { 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255 };
    pak = (const unsigned char *)data; pak_size = size;
    memset(&maze, 0, sizeof maze); facet = cover = ball = goal = hole = shadow = endanim = holeanim = splash = maze;
    memset(tc, 0, sizeof tc);
    splash_n = 0;
    flat = program(FS_FLAT); solid = program(FS_SOLID); hole_p = program(FS_HOLE); ball_p = program(FS_BALL);
    white = upload(2, 2, 4, w, 0).id;
}

void view_resize(int w, int h, int l, int t, int r, int b)
{
    int i;
    float aw = (float)(w - l - r), ah = (float)(h - t - b);
    SW = w > 0 ? w : 1; SH = h > 0 ? h : 1;
    if (aw < 100 || ah < 60) { aw = (float)SW; ah = (float)SH; l = t = 0; }
    S = aw / 1280 < ah / 720 ? aw / 1280 : ah / 720;
    OX = l + (aw - 1280 * S) / 2; OY = t + (ah - 720 * S) / 2;
    for (i = 0; i < TEXTS; i++) drop(&tc[i].t);
}

static void cover_page(const TtGame *g)
{
    double t = g->t - 500;
    int n = t < 0 ? 0 : t < 750 ? 1 + (int)(t / 25) : 31 + (int)((t - 750) / 50);
    float a = g->t > 3250 ? 1 - (float)(g->t - 3250) / 1000 : 1;
    char s[8];
    if (a < 0) a = 0;
    color((unsigned)(a * 255) << 24 | 0xffffff);
    pic(want(&cover, "cover"), 0, 0, 1280, 720);
    if (n > 0 && n <= 60) {
        if (n != splash_n) { flush(); snprintf(s, sizeof s, "s%02d", n); splash = picture(s, splash.id); splash_n = n; }
        pic(&splash, 820, 110, 183, 293);
    }
    color(0xffffffff);
}

void view_draw(const TtGame *g)
{
    int page = g->screen == TT_SCORE || g->screen == TT_RANK;
    tick++;
    glViewport(0, 0, SW, SH);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glActiveTexture(GL_TEXTURE0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vtx), &vb[0].x);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(Vtx), &vb[0].u);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(Vtx), &vb[0].nx);
    glVertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vtx), vb[0].c);
    { int i; for (i = 0; i < 4; i++) glEnableVertexAttribArray((GLuint)i); }
    cur = 0; nv = 0;
    use(flat, 0);
    color(0xffffffff);
    if (g->screen != TT_COVER) { drop(&cover); drop(&splash); splash_n = 0; }
    if (g->screen == TT_COVER) cover_page(g);
    else if (page) { if (g->screen == TT_SCORE) score_page(g); else rank_page(g); }
    else {
        /* beside the board (screens that are not 16:9): the same metal, darker */
        float w = SW / S, h = SH / S, k = w / 1280 > h / 720 ? w / 1280 : h / 720;
        if (g->view3d || w > 1282 || h > 722) {
            color(0xff4c4c4c);
            pic(want(&maze, "maze"), SW / S / 2 - OX / S - 640 * k, SH / S / 2 - OY / S - 360 * k, 1280 * k, 720 * k);
            color(0xffffffff);
        }
        if (g->view3d) { flush(); board3d(g); use(flat, 0); }
        else { board2d(g); actors2d(g); }
    }
    if (g->dialog) dialog(g);
    flush();
}
