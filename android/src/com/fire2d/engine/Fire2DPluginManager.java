package com.fire2d.engine;

import android.content.pm.PackageManager;
import android.os.Bundle;
import android.util.Log;
import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.ServiceLoader;

public final class Fire2DPluginManager {
    private static final String TAG = "Fire2D";
    private static final Map<String, Fire2DPlugin> plugins = new LinkedHashMap<>();
    private static final List<String[]> pendingToGame = new ArrayList<>();
    private static Fire2DActivity activity;

    private Fire2DPluginManager() {}

    static synchronized void initialize(Fire2DActivity owner) {
        activity = owner;
        plugins.clear();
        pendingToGame.clear();
    }

    public static void register(Fire2DPlugin plugin) {
        if (plugin == null || plugin.getId() == null || plugin.getId().isEmpty()) {
            Log.w(TAG, "Ignoring plugin without an id");
            return;
        }
        synchronized (Fire2DPluginManager.class) {
            if (plugins.put(plugin.getId(), plugin) != null) {
                Log.w(TAG, "Duplicate Android plugin id: " + plugin.getId());
            }
        }
        if (activity != null) plugin.onCreate(activity);
    }

    private static void loadConfiguredPlugins() {
        try {
            Bundle metadata = activity.getPackageManager().getApplicationInfo(
                activity.getPackageName(), PackageManager.GET_META_DATA).metaData;
            if (metadata == null) return;
            String classes = metadata.getString("com.fire2d.engine.plugins", "");
            for (String name : classes.split(";")) {
                if (name.trim().isEmpty()) continue;
                register((Fire2DPlugin) Class.forName(name.trim())
                    .getDeclaredConstructor().newInstance());
            }
        } catch (Throwable error) {
            Log.e(TAG, "Android plugin manifest registration failed", error);
        }
    }

    public static void loadServices() {
        loadConfiguredPlugins();
        try {
            for (Fire2DPlugin plugin : ServiceLoader.load(Fire2DPlugin.class)) register(plugin);
        } catch (Throwable error) {
            Log.e(TAG, "Android plugin ServiceLoader failed", error);
        }
    }

    public static void sendToPlugin(String id, String message) {
        final Fire2DActivity owner;
        synchronized (Fire2DPluginManager.class) { owner = activity; }
        if (owner == null) {
            Log.w(TAG, "Android plugin message before Activity creation: " + id);
            return;
        }
        owner.runOnUiThread(new Runnable() {
            @Override public void run() {
                final Fire2DPlugin plugin;
                synchronized (Fire2DPluginManager.class) { plugin = plugins.get(id); }
                if (plugin != null) plugin.onMessage(message);
                else Log.w(TAG, "Unknown Android plugin: " + id);
            }
        });
    }

    public static void sendToGame(String id, String message) {
        try {
            nativeOnPluginMessage(id, message);
        } catch (UnsatisfiedLinkError error) {
            Log.w(TAG, "Native plugin call failed; queue message: " + id, error);
            synchronized (Fire2DPluginManager.class) {
                pendingToGame.add(new String[] { id, message });
            }
        }
    }

    private static List<Fire2DPlugin> snapshot() {
        synchronized (Fire2DPluginManager.class) {
            return new ArrayList<>(plugins.values());
        }
    }

    static void onStart() {
        for (Fire2DPlugin plugin : snapshot()) plugin.onStart(activity);
        flushPendingToGame();
    }
    static void onResume() {
        for (Fire2DPlugin plugin : snapshot()) plugin.onResume(activity);
        flushPendingToGame();
    }
    static void onPause() { for (Fire2DPlugin plugin : snapshot()) plugin.onPause(activity); }
    static void onStop() { for (Fire2DPlugin plugin : snapshot()) plugin.onStop(activity); }
    static void onDestroy() {
        for (Fire2DPlugin plugin : snapshot()) plugin.onDestroy(activity);
        synchronized (Fire2DPluginManager.class) {
            plugins.clear();
            pendingToGame.clear();
            activity = null;
        }
    }

    static void onActivityResult(int requestCode, int resultCode, android.content.Intent data) {
        for (Fire2DPlugin plugin : snapshot())
            plugin.onActivityResult(activity, requestCode, resultCode, data);
    }

    static void onRequestPermissionsResult(int requestCode, String[] permissions, int[] results) {
        for (Fire2DPlugin plugin : snapshot())
            plugin.onRequestPermissionsResult(activity, requestCode, permissions, results);
    }

    private static void flushPendingToGame() {
        final List<String[]> pending;
        synchronized (Fire2DPluginManager.class) {
            if (pendingToGame.isEmpty()) return;
            pending = new ArrayList<>(pendingToGame);
            pendingToGame.clear();
        }
        for (String[] message : pending) sendToGame(message[0], message[1]);
    }

    private static native void nativeOnPluginMessage(String id, String message);
}
