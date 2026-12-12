package com.fire2d.engine;

import android.app.NativeActivity;
import android.content.pm.ActivityInfo;
import android.content.pm.PackageManager;
import android.os.Bundle;

public class Fire2DActivity extends NativeActivity {
    @Override
    protected void onCreate(Bundle savedInstanceState) {
        try {
            ActivityInfo info = getPackageManager().getActivityInfo(
                getComponentName(), PackageManager.GET_META_DATA);
            String library = info.metaData != null
                ? info.metaData.getString("android.app.lib_name") : null;
            if (library != null) System.loadLibrary(library);
        } catch (PackageManager.NameNotFoundException error) {
            throw new RuntimeException("Cannot resolve Fire2D native library", error);
        }
        Fire2DPluginManager.initialize(this);
        Fire2DPluginManager.loadServices();
        registerPlugins();
        super.onCreate(savedInstanceState);
    }

    // Игра может зарегистрировать свои классы напрямую; AAR plugins также могут
    // использовать ServiceLoader через META-INF/services.
    protected void registerPlugins() {}

    @Override protected void onStart() {
        super.onStart();
        Fire2DPluginManager.onStart();
    }
    @Override protected void onResume() {
        super.onResume();
        Fire2DPluginManager.onResume();
    }
    @Override protected void onPause() {
        super.onPause();
        Fire2DPluginManager.onPause();
    }
    @Override protected void onStop() {
        super.onStop();
        Fire2DPluginManager.onStop();
    }
    @Override public void onTrimMemory(int level) {
        super.onTrimMemory(level);
        // NativeActivity.onLowMemory routes through native_app_glue to the
        // game thread, including while paused. UI_HIDDEN alone is not pressure.
        if ((level >= TRIM_MEMORY_RUNNING_LOW && level < TRIM_MEMORY_UI_HIDDEN)
                || level >= TRIM_MEMORY_BACKGROUND) {
            super.onLowMemory();
        }
    }
    @Override protected void onDestroy() {
        super.onDestroy();
        Fire2DPluginManager.onDestroy();
    }
    @Override protected void onActivityResult(int requestCode, int resultCode,
                                               android.content.Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        Fire2DPluginManager.onActivityResult(requestCode, resultCode, data);
    }
    @Override public void onRequestPermissionsResult(int requestCode, String[] permissions,
                                                      int[] grantResults) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults);
        Fire2DPluginManager.onRequestPermissionsResult(requestCode, permissions, grantResults);
    }
}
