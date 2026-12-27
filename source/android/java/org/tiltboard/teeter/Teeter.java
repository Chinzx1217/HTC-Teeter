package org.tiltboard.teeter;

import android.app.Activity;
import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Typeface;
import android.hardware.Sensor;
import android.hardware.SensorEvent;
import android.hardware.SensorEventListener;
import android.hardware.SensorManager;
import android.media.AudioManager;
import android.media.SoundPool;
import android.opengl.GLSurfaceView;
import android.os.Build;
import android.os.Bundle;
import android.os.Vibrator;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.Window;
import android.view.WindowManager;
import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.util.ArrayList;
import java.util.Locale;
import javax.microedition.khronos.egl.EGLConfig;
import javax.microedition.khronos.opengles.GL10;

/** The one screen of the game. Works from Android 2.3 on: newer calls are only made on versions that have them. */
public class Teeter extends Activity implements SensorEventListener, GLSurfaceView.Renderer {
    static final Object LOCK = new Object();
    static { System.loadLibrary("teeter"); }

    static native void init(byte[] pak, String save, String lang);
    static native void surface(int size);
    static native void resize(int w, int h, int l, int t, int r, int b);
    static native void frame(double ms);
    static native void touch(float x, float y);
    static native void back();
    static native void accel(float x, float y, float z, double t, int rotation);
    static native void gyro(float x, float y, float z, double t);
    static native void leave();
    static native void enter();

    private static Teeter me;
    private static boolean started;
    private static int pakSize;
    private GLSurfaceView view;
    private SensorManager sensors;
    private Vibrator vibrator;
    private long nextImpact;
    private SoundPool pool;
    private final int[] sounds = new int[3];
    private long last;
    private int width, height;
    private final int[] inset = new int[4];

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        me = this;
        requestWindowFeature(Window.FEATURE_NO_TITLE);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN | WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        if (Build.VERSION.SDK_INT >= 28) New.cutout(getWindow());
        setVolumeControlStream(AudioManager.STREAM_MUSIC);
        sensors = (SensorManager) getSystemService(Context.SENSOR_SERVICE);
        vibrator = (Vibrator) getSystemService(Context.VIBRATOR_SERVICE);
        pool = Build.VERSION.SDK_INT >= 21 ? New.pool() : oldPool();
        sounds[0] = pool.load(this, R.raw.hole, 1);
        sounds[1] = pool.load(this, R.raw.level_complete, 1);
        sounds[2] = pool.load(this, R.raw.game_complete, 1);
        synchronized (LOCK) {
            if (!started || b == null) {
                byte[] pak = read();
                pakSize = pak.length;
                init(pak, new File(getFilesDir(), "teeter.sav").getPath(), language());
                started = true;
            }
        }
        view = new GLSurfaceView(this);
        view.setEGLContextFactory(new GLSurfaceView.EGLContextFactory() {
            public javax.microedition.khronos.egl.EGLContext createContext(javax.microedition.khronos.egl.EGL10 egl,
                    javax.microedition.khronos.egl.EGLDisplay display, EGLConfig config) {
                int[] attributes = {0x3098, 2, 0x3038};
                return egl.eglCreateContext(display, config, javax.microedition.khronos.egl.EGL10.EGL_NO_CONTEXT, attributes);
            }
            public void destroyContext(javax.microedition.khronos.egl.EGL10 egl, javax.microedition.khronos.egl.EGLDisplay display,
                    javax.microedition.khronos.egl.EGLContext context) {
                egl.eglDestroyContext(display, context);
            }
        });
        view.setEGLConfigChooser(new Chooser());
        view.setRenderer(this);
        setContentView(view);
        if (Build.VERSION.SDK_INT >= 20) New.insets(this, view);
        if (Build.VERSION.SDK_INT >= 33) New.back(this);
    }

    @SuppressWarnings("deprecation")
    private static SoundPool oldPool() { return new SoundPool(3, AudioManager.STREAM_MUSIC, 0); }

    private byte[] read() {
        try {
            InputStream in = getResources().openRawResource(R.raw.teeter);
            ByteArrayOutputStream out = new ByteArrayOutputStream(2000000);
            byte[] b = new byte[65536];
            for (int n; (n = in.read(b)) > 0; ) out.write(b, 0, n);
            in.close();
            return out.toByteArray();
        } catch (IOException e) { throw new RuntimeException(e); }
    }

    private static String language() {
        Locale l = Locale.getDefault();
        String s = l.getLanguage() + "-" + l.getCountry();
        return Build.VERSION.SDK_INT >= 21 ? s + "-" + New.script(l) : s;
    }

    /** 24 bit colour with a depth buffer when there is one, otherwise whatever has depth (old phones: 565). */
    private static class Chooser implements GLSurfaceView.EGLConfigChooser {
        public EGLConfig chooseConfig(javax.microedition.khronos.egl.EGL10 egl, javax.microedition.khronos.egl.EGLDisplay d) {
            int[][] want = { { 8, 24 }, { 8, 16 }, { 5, 16 }, { 1, 1 }, { 0, 0 } };
            for (int[] w : want) {
                int[] n = new int[1];
                EGLConfig[] c = new EGLConfig[32];
                int[] a = { 0x3040, 4, 0x3024, w[0], 0x3023, w[0], 0x3022, w[0], 0x3025, w[1], 0x3038 };
                if (!egl.eglChooseConfig(d, a, c, 32, n) || n[0] < 1) continue;
                EGLConfig best = c[0];
                int[] v = new int[1];
                for (int i = 0; i < n[0] && i < 32; i++) {        // no alpha, no multisampling if possible
                    egl.eglGetConfigAttrib(d, c[i], 0x3021, v);
                    int alpha = v[0];
                    egl.eglGetConfigAttrib(d, c[i], 0x3024, v);
                    if (alpha == 0 && (w[0] != 8 || v[0] == 8)) { best = c[i]; break; }
                }
                return best;
            }
            throw new IllegalArgumentException("no OpenGL ES 2.0 screen format");
        }
    }

    @Override public void onSurfaceCreated(GL10 gl, EGLConfig c) { synchronized (LOCK) { surface(pakSize); last = 0; } }

    @Override public void onSurfaceChanged(GL10 gl, int w, int h) {
        synchronized (LOCK) { width = w; height = h; resize(w, h, inset[0], inset[1], inset[2], inset[3]); }
    }

    @Override public void onDrawFrame(GL10 gl) {
        long now = System.nanoTime();
        synchronized (LOCK) {
            frame(last == 0 ? 0 : (now - last) / 1e6);
            last = now;
        }
    }

    /** cutout and rounded corners, in pixels */
    void safe(final int l, final int t, final int r, final int b) {
        view.queueEvent(new Runnable() { public void run() {
            synchronized (LOCK) {
                inset[0] = l; inset[1] = t; inset[2] = r; inset[3] = b;
                if (width > 0) resize(width, height, l, t, r, b);
            }
        } });
    }

    @Override protected void onResume() {
        super.onResume();
        hideBars();
        synchronized (LOCK) { enter(); last = 0; }
        view.onResume();
        Sensor a = sensors.getDefaultSensor(Sensor.TYPE_ACCELEROMETER), g = sensors.getDefaultSensor(Sensor.TYPE_GYROSCOPE);
        if (a != null) sensors.registerListener(this, a, SensorManager.SENSOR_DELAY_GAME);
        if (g != null) sensors.registerListener(this, g, SensorManager.SENSOR_DELAY_GAME);
    }

    @Override protected void onPause() {
        sensors.unregisterListener(this);
        synchronized (LOCK) { leave(); }
        view.onPause();
        super.onPause();
    }

    @Override protected void onDestroy() {
        pool.release();
        if (me == this) me = null;
        super.onDestroy();
    }

    @Override public void onWindowFocusChanged(boolean f) { super.onWindowFocusChanged(f); if (f) hideBars(); }

    private void hideBars() { if (Build.VERSION.SDK_INT >= 14) New.hide(getWindow().getDecorView()); }

    @SuppressWarnings("deprecation")
    private int rotation() { return getWindowManager().getDefaultDisplay().getOrientation(); }

    @Override public void onSensorChanged(SensorEvent e) {
        double t = e.timestamp / 1e9;
        synchronized (LOCK) {
            if (e.sensor.getType() == Sensor.TYPE_ACCELEROMETER) accel(e.values[0], e.values[1], e.values[2], t, rotation());
            else gyro(e.values[0], e.values[1], e.values[2], t);
        }
    }

    @Override public void onAccuracyChanged(Sensor s, int a) { }

    @Override public boolean onTouchEvent(MotionEvent e) {
        if (e.getAction() != MotionEvent.ACTION_DOWN) return true;
        final int[] at = new int[2];
        view.getLocationInWindow(at);
        synchronized (LOCK) { touch(e.getX() - at[0], e.getY() - at[1]); }
        return true;
    }

    void goBack() { synchronized (LOCK) { back(); } }

    @Override public boolean onKeyDown(int k, KeyEvent e) {
        if (k == KeyEvent.KEYCODE_BACK && e.getRepeatCount() == 0) { goBack(); return true; }
        return super.onKeyDown(k, e);
    }

    // ---- called by the engine, on the picture's or the main thread ----
    static void sound(int id) { Teeter t = me; if (t != null) t.pool.play(t.sounds[id], 1, 1, 1, 0, 1); }

    @SuppressWarnings("deprecation")
    static void vibrate(int[] p) {
        Teeter t = me;
        if (t == null || t.vibrator == null) return;
        long now = android.os.SystemClock.uptimeMillis();
        if (p.length == 2 && now < t.nextImpact) return;
        long[] l = new long[p.length];
        for (int i = 0; i < p.length; i++) l[i] = p[i];
        try {
            if (Build.VERSION.SDK_INT >= 26) New.vibrate(t.vibrator, l);
            else if (l.length == 2 && l[0] == 0) t.vibrator.vibrate(l[1]);
            else t.vibrator.vibrate(l, -1);
            long duration = 0;
            for (long ms : l) duration += ms;
            t.nextImpact = now + duration + 25;
        } catch (RuntimeException e) { android.util.Log.w("Teeter", "Vibration request failed", e); }
    }

    static void quit() { final Teeter t = me; if (t != null) t.runOnUiThread(new Runnable() { public void run() { t.finish(); } }); }

    static byte[] text(byte[] utf8, int px, int bold, int max) {
        String s;
        try { s = new String(utf8, "UTF-8"); } catch (java.io.UnsupportedEncodingException e) { return null; }
        Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        p.setTextSize(px);
        p.setColor(0xffffffff);
        p.setTypeface(bold != 0 ? Typeface.DEFAULT_BOLD : Typeface.DEFAULT);
        ArrayList<String> lines = new ArrayList<String>();
        if (max <= 0) lines.add(s);
        else while (s.length() > 0) {
            int n = p.breakText(s, true, max, null);
            if (n <= 0) n = 1;
            if (n < s.length()) {                                  // keep Latin words whole
                int k = n;
                while (k > 0 && s.charAt(k) < 0x2e80 && s.charAt(k) != ' ' && s.charAt(k - 1) < 0x2e80 && s.charAt(k - 1) != ' ') k--;
                if (k > 0) n = k;
            }
            lines.add(s.substring(0, n).trim());
            s = s.substring(n).trim();
        }
        Paint.FontMetricsInt f = p.getFontMetricsInt();
        int lh = f.descent - f.ascent, w = 1, h = lh * lines.size();
        for (String l : lines) w = Math.max(w, (int) Math.ceil(p.measureText(l)) + 2);
        Bitmap b = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888);
        Canvas c = new Canvas(b);
        for (int i = 0; i < lines.size(); i++) c.drawText(lines.get(i), 1, lh * i - f.ascent, p);
        int[] a = new int[w * h];
        b.getPixels(a, 0, w, 0, 0, w, h);
        b.recycle();
        byte[] out = new byte[8 + w * h];
        for (int i = 0; i < 4; i++) { out[i] = (byte) (w >> 8 * i); out[4 + i] = (byte) (h >> 8 * i); }
        for (int i = 0; i < a.length; i++) out[8 + i] = (byte) (a[i] >>> 24);
        return out;
    }
}
