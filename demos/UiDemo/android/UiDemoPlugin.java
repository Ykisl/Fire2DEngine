package com.fire2d.uidemo;

import android.util.Log;
import com.fire2d.engine.Fire2DPlugin;
import com.fire2d.engine.Fire2DPluginManager;

public final class UiDemoPlugin implements Fire2DPlugin {
    @Override public String getId() { return "ui-demo-test"; }

    @Override public void onCreate(com.fire2d.engine.Fire2DActivity activity) {
        Log.i("Fire2D", "UiDemoPlugin: Java plugin created");
        Fire2DPluginManager.sendToGame(getId(), "java-ready");
    }

    @Override public void onMessage(String message) {
        Log.i("Fire2D", "UiDemoPlugin: C++ message: " + message);
        Fire2DPluginManager.sendToGame(getId(), "echo:" + message);
    }
}
