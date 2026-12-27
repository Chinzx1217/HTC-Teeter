package org.tiltboard.teeter;

import android.annotation.TargetApi;
import android.media.AudioAttributes;
import android.media.SoundPool;
import android.os.VibrationEffect;
import android.os.Vibrator;
import android.view.DisplayCutout;
import android.view.RoundedCorner;
import android.view.View;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowManager;
import android.window.OnBackInvokedCallback;
import android.window.OnBackInvokedDispatcher;
import java.util.Locale;

/** Calls of newer Android versions; this class is only touched where they exist. */
@TargetApi(35)
@SuppressWarnings("deprecation")
final class New {
    static void hide(View v) {
        int f = 1;                                                  // Android 4.0: dim the bar
        if (android.os.Build.VERSION.SDK_INT >= 16) f = 0x100 | 0x200 | 0x400 | 2 | 4;
        if (android.os.Build.VERSION.SDK_INT >= 19) f |= 0x1000;    // stays hidden after a swipe
        v.setSystemUiVisibility(f);
    }

    static SoundPool pool() {
        return new SoundPool.Builder().setMaxStreams(3).setAudioAttributes(new AudioAttributes.Builder()
            .setUsage(AudioAttributes.USAGE_GAME).setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION).build()).build();
    }

    static String script(Locale l) { return l.getScript(); }

    static void vibrate(Vibrator v, long[] p) { VibrationEffect effect = p.length == 2 && p[0] == 0
            ? VibrationEffect.createOneShot(p[1], 220)
            : VibrationEffect.createWaveform(p, -1);
        if (android.os.Build.VERSION.SDK_INT >= 33) {
            v.vibrate(effect, android.os.VibrationAttributes.createForUsage(android.os.VibrationAttributes.USAGE_PHYSICAL_EMULATION));
        } else {
            v.vibrate(effect, new AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_GAME)
                .setContentType(AudioAttributes.CONTENT_TYPE_SONIFICATION).build());
        } }

    static void cutout(Window w) {
        WindowManager.LayoutParams a = w.getAttributes();
        a.layoutInDisplayCutoutMode = android.os.Build.VERSION.SDK_INT >= 30 ? 3 : 1;     // ALWAYS / SHORT_EDGES
        w.setAttributes(a);
    }

    static void insets(final Teeter t, View v) {
        v.setOnApplyWindowInsetsListener(new View.OnApplyWindowInsetsListener() {
            @Override public WindowInsets onApplyWindowInsets(View v, WindowInsets i) {
                int l = 0, tp = 0, r = 0, b = 0;
                if (android.os.Build.VERSION.SDK_INT >= 28) {
                    DisplayCutout c = i.getDisplayCutout();
                    if (c != null) { l = c.getSafeInsetLeft(); tp = c.getSafeInsetTop(); r = c.getSafeInsetRight(); b = c.getSafeInsetBottom(); }
                }
                if (android.os.Build.VERSION.SDK_INT >= 31) {
                    // a corner of radius R hides about 0.3 R of a square corner on each side; the sides have room to give
                    int m = 0;
                    for (int k = 0; k < 4; k++) { RoundedCorner q = i.getRoundedCorner(k); if (q != null) m = Math.max(m, q.getRadius()); }
                    m = m * 3 / 10;
                    l = Math.max(l, m); r = Math.max(r, m);
                }
                int s = Math.max(l, r);                             // keep the board in the middle
                t.safe(s, tp, s, b);
                return i;
            }
        });
    }

    static void back(final Teeter t) {
        t.getOnBackInvokedDispatcher().registerOnBackInvokedCallback(OnBackInvokedDispatcher.PRIORITY_DEFAULT,
            new OnBackInvokedCallback() { @Override public void onBackInvoked() { t.goBack(); } });
    }
}
