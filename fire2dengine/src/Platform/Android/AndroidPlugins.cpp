#include "Fire2D/Platform/AndroidPlugins.h"

#include "Fire2D/Core/Application.h"
#include "Fire2D/Core/Log.h"
#include "Fire2D/Platform/AndroidJni.h"

#include <mutex>
#include <unordered_map>
#include <utility>
#include <vector>

namespace Fire2D::Platform {

namespace {
std::mutex g_Mutex;
std::unordered_map<std::string, AndroidPluginMessageHandler> g_Handlers;
std::vector<std::pair<std::string, std::string>> g_Pending;
Application* g_Application = nullptr;

std::string ReadString(JNIEnv* env, jstring value) {
    if (!value) return {};
    const char* chars = env->GetStringUTFChars(value, nullptr);
    if (!chars) {
        CheckJniException(env);
        return {};
    }
    std::string result(chars);
    env->ReleaseStringUTFChars(value, chars);
    return result;
}

jclass FindPluginManagerClass(JNIEnv* env) {
    jobject activity = GetAndroidActivity();
    if (!activity) return nullptr;

    jclass activityClass = env->GetObjectClass(activity);
    jmethodID getClassLoader = env->GetMethodID(activityClass, "getClassLoader",
                                                 "()Ljava/lang/ClassLoader;");
    jobject loader = getClassLoader
        ? env->CallObjectMethod(activity, getClassLoader) : nullptr;
    if (CheckJniException(env) || !loader) return nullptr;

    jclass loaderClass = env->GetObjectClass(loader);
    jmethodID loadClass = env->GetMethodID(loaderClass, "loadClass",
                                            "(Ljava/lang/String;)Ljava/lang/Class;");
    jstring name = env->NewStringUTF("com.fire2d.engine.Fire2DPluginManager");
    jclass result = loadClass
        ? static_cast<jclass>(env->CallObjectMethod(loader, loadClass, name)) : nullptr;
    CheckJniException(env);

    env->DeleteLocalRef(name);
    env->DeleteLocalRef(loaderClass);
    env->DeleteLocalRef(loader);
    env->DeleteLocalRef(activityClass);
    return result;
}

void QueueMessage(std::string id, std::string message) {
    Application* application = nullptr;
    {
        std::lock_guard lock(g_Mutex);
        application = g_Application;
        if (!application) {
            g_Pending.emplace_back(std::move(id), std::move(message));
            return;
        }
    }
    application->PostToMainThread([id = std::move(id), message = std::move(message)] {
        AndroidPluginMessageHandler handler;
        {
            std::lock_guard lock(g_Mutex);
            const auto it = g_Handlers.find(id);
            if (it != g_Handlers.end()) handler = it->second;
        }
        if (handler) handler(message);
        else FIRE2D_WARN("Android plugin message has no C++ handler: " + id);
    });
}

} // namespace

void SetAndroidPluginMessageHandler(std::string id, AndroidPluginMessageHandler handler) {
    std::lock_guard lock(g_Mutex);
    if (handler) g_Handlers[std::move(id)] = std::move(handler);
    else g_Handlers.erase(id);
}

void ClearAndroidPluginMessageHandler(std::string_view id) {
    std::lock_guard lock(g_Mutex);
    g_Handlers.erase(std::string(id));
}

bool SendAndroidPluginMessage(std::string_view id, std::string_view message) {
    ScopedJniEnv env;
    if (!env.IsValid()) return false;

    jclass manager = FindPluginManagerClass(env.Get());
    if (!manager) return false;
    jmethodID send = env->GetStaticMethodID(manager, "sendToPlugin",
        "(Ljava/lang/String;Ljava/lang/String;)V");
    if (CheckJniException(env.Get()) || !send) {
        env->DeleteLocalRef(manager);
        return false;
    }

    const std::string idString(id);
    const std::string messageString(message);
    jstring javaId = env->NewStringUTF(idString.c_str());
    jstring javaMessage = env->NewStringUTF(messageString.c_str());
    env->CallStaticVoidMethod(manager, send, javaId, javaMessage);
    const bool failed = CheckJniException(env.Get());

    env->DeleteLocalRef(javaMessage);
    env->DeleteLocalRef(javaId);
    env->DeleteLocalRef(manager);
    return !failed;
}

namespace detail {

void SetAndroidApplication(Application* application) {
    std::vector<std::pair<std::string, std::string>> pending;
    {
        std::lock_guard lock(g_Mutex);
        g_Application = application;
        if (application) pending.swap(g_Pending);
    }
    for (auto& message : pending)
        QueueMessage(std::move(message.first), std::move(message.second));
}

} // namespace detail

} // namespace Fire2D::Platform

extern "C" JNIEXPORT void JNICALL
Java_com_fire2d_engine_Fire2DPluginManager_nativeOnPluginMessage(
    JNIEnv* env, jclass, jstring id, jstring message) {
    using namespace Fire2D::Platform;
    if (CheckJniException(env)) return;
    const std::string idString = ReadString(env, id);
    const std::string messageString = ReadString(env, message);
    QueueMessage(idString, messageString);
    CheckJniException(env);
}
