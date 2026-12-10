#include "Fire2D/Platform/AndroidJni.h"

#include "Fire2D/Core/Log.h"
#include "Fire2D/Platform/Android.h"

#include <android_native_app_glue.h>

#include <mutex>

namespace Fire2D::Platform {

ScopedJniEnv::ScopedJniEnv() {
    android_app* app = GetAndroidApp();
    if (!app || !app->activity) return;
    m_Vm = app->activity->vm;
    if (!m_Vm) return;

    const jint status = m_Vm->GetEnv(reinterpret_cast<void**>(&m_Env), JNI_VERSION_1_6);
    if (status == JNI_EDETACHED) {
        if (m_Vm->AttachCurrentThread(&m_Env, nullptr) == JNI_OK)
            m_Attached = true;
        else
            m_Env = nullptr;
    } else if (status != JNI_OK) {
        m_Env = nullptr;
    }
}

ScopedJniEnv::~ScopedJniEnv() {
    if (m_Attached && m_Vm) m_Vm->DetachCurrentThread();
}

JniGlobalRef::JniGlobalRef(jobject local) {
    if (!local) return;
    ScopedJniEnv env;
    if (env.IsValid()) m_Handle = env->NewGlobalRef(local);
}

JniGlobalRef::~JniGlobalRef() {
    if (!m_Handle) return;
    ScopedJniEnv env;
    if (env.IsValid()) env->DeleteGlobalRef(m_Handle);
}

JniGlobalRef::JniGlobalRef(JniGlobalRef&& other) noexcept
    : m_Handle(other.m_Handle) {
    other.m_Handle = nullptr;
}

JniGlobalRef& JniGlobalRef::operator=(JniGlobalRef&& other) noexcept {
    if (this == &other) return *this;
    if (m_Handle) {
        ScopedJniEnv env;
        if (env.IsValid()) env->DeleteGlobalRef(m_Handle);
    }
    m_Handle = other.m_Handle;
    other.m_Handle = nullptr;
    return *this;
}

jobject GetAndroidActivity() {
    static std::mutex mutex;
    static JniGlobalRef activity;
    std::lock_guard lock(mutex);
    if (activity.Get()) return activity.Get();
    android_app* app = GetAndroidApp();
    if (app && app->activity) activity = JniGlobalRef(app->activity->clazz);
    return activity.Get();
}

bool CheckJniException(JNIEnv* env) {
    if (!env || !env->ExceptionCheck()) return false;
    env->ExceptionDescribe();
    env->ExceptionClear();
    FIRE2D_ERROR("Android JNI: Java exception");
    return true;
}

} // namespace Fire2D::Platform
