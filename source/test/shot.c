/* Pictures of the real renderer without a window on the screen: shot <pak> <out folder> <scene> <w> <h> [l t r b] [language]
   scene: cover:<ms> | <2|3><p|h|e|s|r|q|c|o|n>:<level>:<ms>  (play hole end score ranks quit continue options nosensor) */
#include "gl_pc.h"
#include "../engine/teeter.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#undef glCreateShader
#undef glShaderSource
#undef glUseProgram
#define DEF(t, n) t p_##n;
GLFUNCS(DEF)
void plat_sound(int i) { (void)i; }
void plat_vibrate(const int *p, int n) { (void)p; (void)n; }
void plat_quit(void) {}

unsigned char *plat_text(const char *s, int px, int bold, int max, int *w, int *h)
{
    WCHAR u[512];
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, u, 512) - 1, i;
    HDC dc = CreateCompatibleDC(NULL);
    HFONT f = CreateFontW(-px, 0, 0, 0, bold ? 700 : 400, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Microsoft YaHei");
    RECT r = { 0, 0, max > 0 ? max : 8000, 4000 };
    BITMAPINFO bi;
    unsigned char *bits, *out;
    HBITMAP bm;
    SelectObject(dc, f);
    DrawTextW(dc, u, n, &r, DT_CALCRECT | DT_NOPREFIX | (max > 0 ? DT_WORDBREAK : DT_SINGLELINE));
    *w = r.right + 2; *h = r.bottom;
    memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = *w; bi.bmiHeader.biHeight = -*h; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    bm = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void **)&bits, NULL, 0);
    SelectObject(dc, bm);
    SetTextColor(dc, 0xffffff); SetBkColor(dc, 0);
    DrawTextW(dc, u, n, &r, DT_NOPREFIX | (max > 0 ? DT_WORDBREAK : DT_SINGLELINE));
    GdiFlush();
    out = malloc((size_t)*w * *h);
    for (i = 0; i < *w * *h; i++) out[i] = bits[i * 4 + 1];
    DeleteDC(dc); DeleteObject(bm); DeleteObject(f);
    return out;
}

int main(int c, char **v)
{
    static TtGame g;
    PIXELFORMATDESCRIPTOR pf = { sizeof pf, 1, PFD_SUPPORT_OPENGL | PFD_DRAW_TO_WINDOW, PFD_TYPE_RGBA, 32 };
    HWND win;
    HDC dc;
    FILE *f;
    long n;
    void *pak;
    int W = atoi(v[4]), H = atoi(v[5]), a[4] = { 0, 0, 0, 0 }, i, lev = 1, ms = 0;
    GLuint fb, rb, t;
    unsigned char *px;
    char out[600], *p;
    for (i = 0; i < 4 && 6 + i < c; i++) a[i] = atoi(v[6 + i]);
    tt_language(c > 10 ? v[10] : "en");
    win = CreateWindowA("STATIC", "", WS_POPUP, 0, 0, 16, 16, NULL, NULL, NULL, NULL);      /* never shown */
    dc = GetDC(win);
    SetPixelFormat(dc, ChoosePixelFormat(dc, &pf), &pf);
    wglMakeCurrent(dc, wglCreateContext(dc));
#define GET(t, n) p_##n = (t)(void *)wglGetProcAddress(#n); if (!p_##n) { puts("no " #n); return 1; }
    GLFUNCS(GET)
    glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    p_glGenFramebuffers(1, &fb); p_glBindFramebuffer(GL_FRAMEBUFFER, fb);
    p_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0);
    p_glGenRenderbuffers(1, &rb); p_glBindRenderbuffer(GL_RENDERBUFFER, rb);
    p_glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, W, H);
    p_glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, rb);
    f = fopen(v[1], "rb"); fseek(f, 0, SEEK_END); n = ftell(f); rewind(f); pak = malloc(n); if (fread(pak, 1, n, f) != (size_t)n) return 1; fclose(f);
    view_gl_start(pak, n);
    view_resize(W, H, a[0], a[1], a[2], a[3]);
    tt_init(&g, &tt_board_hd, NULL);
    g.have_sensor = 1; g.g[0] = .6f; g.g[1] = 1.2f; g.g[2] = 9.6f;
    if (!strncmp(v[3], "cover", 5)) { g.t = atoi(v[3] + 6); view_draw(&g); }
    else {
        sscanf(v[3] + 3, "%d:%d", &lev, &ms);
        tt_begin_level(&g, lev);
        g.view3d = v[3][0] == '3';
        if (g.view3d) { g.g[0] = 2.5f; g.g[1] = 4.5f; }
        g.fade_ms = 1000; g.wait_ms = 0; g.screen = TT_PLAY;
        if (v[3][1] == 'p') { for (i = 0; i < ms / 20 && g.screen == TT_PLAY; i++) tt_step(&g); g.px = g.x; g.py = g.y; }
        g.level_ms = 83456; g.level_tries = 4; g.total_ms = 1234567; g.total_tries = 17; g.score_level = lev;
        switch (v[3][1]) {
        case 'h': g.screen = TT_HOLE; g.t = ms; g.hole_index = 0; { TtPoint q = g.board->holes[g.board->levels[lev - 1].hole0]; g.x = g.px = (q.x + 24) * 1024; g.y = g.py = (q.y + 16) * 1024; } g.hole_degree = 60; break;
        case 'e': g.screen = TT_END; g.t = ms; break;
        case 's': g.screen = TT_SCORE; break;
        case 'r': g.screen = TT_RANK; g.nranks = 5; for (i = 0; i < 5; i++) g.ranks[i] = 800000 + i * 216000; g.rank_mark = 1; break;
        case 'q': g.dialog = TT_DLG_QUIT; break;
        case 'c': g.dialog = TT_DLG_CONTINUE; break;
        case 'o': g.dialog = TT_DLG_OPTIONS; g.gyro_used = 1; break;
        case 'n': g.dialog = TT_DLG_NOSENSOR; break;
        }
        for (i = 0; i < 24; i++) view_draw(&g);
    }
    printf("%s gl error %x\n", v[3], glGetError());
    px = malloc((size_t)W * H * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, W, H, GL_RGB, GL_UNSIGNED_BYTE, px);
    snprintf(out, sizeof out, "%s/%s-%dx%d%s.ppm", v[2], v[3], W, H, c > 10 ? v[10] : "");
    for (p = out + strlen(v[2]); *p; p++) if (*p == ':') *p = '_';
    f = fopen(out, "wb"); fprintf(f, "P6 %d %d 255\n", W, H);
    for (i = H - 1; i >= 0; i--) fwrite(px + (size_t)i * W * 3, 3, W, f);
    fclose(f);
    return 0;
}
