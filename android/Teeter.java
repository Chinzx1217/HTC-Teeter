package org.chinzx.teeter;

import android.app.Activity;
import android.hardware.SensorListener;
import android.hardware.SensorManager;
import android.os.Bundle;
import android.os.SystemClock;
import android.webkit.WebView;

@SuppressWarnings("deprecation")
public final class Teeter extends Activity implements SensorListener {
    private SensorManager sensors;
    private WebView game;
    private long lastUpdate;

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        game = new WebView(this);
        game.getSettings().setJavaScriptEnabled(true);
        try {
            android.webkit.WebSettings.class.getMethod("setDomStorageEnabled", Boolean.TYPE)
                .invoke(game.getSettings(), Boolean.TRUE);
        } catch (Exception unavailableOnEarlyAndroid) { }
        sensors = (SensorManager)getSystemService(SENSOR_SERVICE);
        setContentView(game);
        game.loadUrl("file:///android_asset/game.html");
    }

    @Override protected void onResume() {
        super.onResume();
        if (sensors != null)
            sensors.registerListener(this, SensorManager.SENSOR_ACCELEROMETER, SensorManager.SENSOR_DELAY_GAME);
    }

    @Override protected void onPause() {
        if (sensors != null) sensors.unregisterListener(this);
        super.onPause();
    }

    public void onAccuracyChanged(int sensor, int accuracy) { }

    public void onSensorChanged(int sensor, float[] values) {
        long now = SystemClock.uptimeMillis();
        if (sensor != SensorManager.SENSOR_ACCELEROMETER || now - lastUpdate < 80) return;
        lastUpdate = now;
        // The legacy SensorListener reports +x to the right and +y upward.
        game.loadUrl("javascript:if(typeof drag!='undefined'&&!drag){ax=" +
            (values[0]*0.45f) + ";ay=" + (-values[1]*0.45f) + ";}void(0)");
    }
}
