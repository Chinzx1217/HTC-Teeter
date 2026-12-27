/* Android side of the engine. Every call comes in under one Java lock (Teeter.LOCK). */
#include <jni.h>
#include <stdlib.h>
#include <string.h>
#include "../engine/teeter.h"

static TtGame game;
static TtBoard android_board;
static JNIEnv *E;
static jclass K;
static jmethodID m_sound, m_vibrate, m_quit, m_text;
static void *pak;

void plat_sound(int id) { (*E)->CallStaticVoidMethod(E, K, m_sound, id); }
void plat_quit(void) { (*E)->CallStaticVoidMethod(E, K, m_quit); }

void plat_vibrate(const int *p, int n)
{
    jintArray a = (*E)->NewIntArray(E, n);
    if (!a) return;
    (*E)->SetIntArrayRegion(E, a, 0, n, p);
    (*E)->CallStaticVoidMethod(E, K, m_vibrate, a);
    (*E)->DeleteLocalRef(E, a);
}

unsigned char *plat_text(const char *s, int px, int bold, int max, int *w, int *h)
{   /* Java gives back: width, height (4 bytes each), then the cover bytes. The text travels as real UTF-8 bytes. */
    jsize n = (jsize)strlen(s), len;
    jbyteArray in = (*E)->NewByteArray(E, n), out;
    unsigned char *r = NULL, head[8];
    if (!in) return NULL;
    (*E)->SetByteArrayRegion(E, in, 0, n, (const jbyte *)s);
    out = (jbyteArray)(*E)->CallStaticObjectMethod(E, K, m_text, in, px, bold, max);
    if (out && (len = (*E)->GetArrayLength(E, out)) > 8) {
        (*E)->GetByteArrayRegion(E, out, 0, 8, (jbyte *)head);
        *w = head[0] | head[1] << 8 | head[2] << 16; *h = head[4] | head[5] << 8 | head[6] << 16;
        if (*w * *h == len - 8 && (r = (unsigned char *)malloc((size_t)len - 8))) (*E)->GetByteArrayRegion(E, out, 8, len - 8, (jbyte *)r);
    }
    if (out) (*E)->DeleteLocalRef(E, out);
    (*E)->DeleteLocalRef(E, in);
    return r;
}

#define F(ret, name) JNIEXPORT ret JNICALL Java_org_tiltboard_teeter_Teeter_##name

F(void, init)(JNIEnv *e, jclass k, jbyteArray p, jstring save, jstring lang)
{
    const char *s = (*e)->GetStringUTFChars(e, save, NULL), *l = (*e)->GetStringUTFChars(e, lang, NULL);
    E = e;
    tt_language(l);
    if (!pak) {
        jsize n = (*e)->GetArrayLength(e, p);
        K = (jclass)(*e)->NewGlobalRef(e, k);
        m_sound = (*e)->GetStaticMethodID(e, k, "sound", "(I)V");
        m_vibrate = (*e)->GetStaticMethodID(e, k, "vibrate", "([I)V");
        m_quit = (*e)->GetStaticMethodID(e, k, "quit", "()V");
        m_text = (*e)->GetStaticMethodID(e, k, "text", "([BIII)[B");
        pak = malloc((size_t)n);
        (*e)->GetByteArrayRegion(e, p, 0, n, (jbyte *)pak);
    }
    android_board = tt_board_hd;
    android_board.vib_speed = 2500;
    android_board.vib_hit = 45;
    tt_init(&game, &android_board, s);
    (*e)->ReleaseStringUTFChars(e, save, s);
    (*e)->ReleaseStringUTFChars(e, lang, l);
}
F(void, surface)(JNIEnv *e, jclass k, jint size) { (void)k; E = e; view_gl_start(pak, (size_t)size); }
F(void, resize)(JNIEnv *e, jclass k, jint w, jint h, jint l, jint t, jint r, jint b) { (void)k; E = e; view_resize(w, h, l, t, r, b); }
F(void, frame)(JNIEnv *e, jclass k, jdouble ms) { (void)k; E = e; tt_tick(&game, ms); view_draw(&game); }
F(void, touch)(JNIEnv *e, jclass k, jfloat x, jfloat y)
{
    int b;
    (void)k; E = e;
    b = view_hit(&game, x, y);
    if (b) tt_press(&game, b);
    else if (!game.dialog) tt_touch_board(&game);
}
F(void, back)(JNIEnv *e, jclass k)
{   /* Back: out of the options, out of a dialog = stay in the game, otherwise as a touch */
    (void)k; E = e;
    if (game.dialog == TT_DLG_OPTIONS) tt_press(&game, TT_BTN_BACK);
    else if (game.dialog || game.screen != TT_PLAY) { tt_save(&game); plat_quit(); }
    else tt_touch_board(&game);
}
F(void, accel)(JNIEnv *e, jclass k, jfloat x, jfloat y, jfloat z, jdouble t, jint rot) { (void)k; E = e; tt_accel(&game, x, y, z, t, rot); }
F(void, gyro)(JNIEnv *e, jclass k, jfloat x, jfloat y, jfloat z, jdouble t) { (void)k; E = e; tt_gyro(&game, x, y, z, t); }
F(void, leave)(JNIEnv *e, jclass k) { (void)k; E = e; tt_leave(&game); }
F(void, enter)(JNIEnv *e, jclass k) { (void)k; E = e; tt_enter(&game); }
