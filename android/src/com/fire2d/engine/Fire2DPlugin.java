package com.fire2d.engine;

public interface Fire2DPlugin {
    String getId();

    default void onCreate(Fire2DActivity activity) {}
    default void onStart(Fire2DActivity activity) {}
    default void onResume(Fire2DActivity activity) {}
    default void onPause(Fire2DActivity activity) {}
    default void onStop(Fire2DActivity activity) {}
    default void onDestroy(Fire2DActivity activity) {}
    default void onMessage(String message) {}
    default void onActivityResult(Fire2DActivity activity, int requestCode,
                                  int resultCode, android.content.Intent data) {}
    default void onRequestPermissionsResult(Fire2DActivity activity, int requestCode,
                                            String[] permissions, int[] grantResults) {}
}
