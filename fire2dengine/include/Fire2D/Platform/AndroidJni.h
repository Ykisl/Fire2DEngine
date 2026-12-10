#pragma once

#include "Fire2D/Fire2DExport.h"

#ifdef __ANDROID__
#include <jni.h>

namespace Fire2D::Platform {

class FIRE2D_EXPORT ScopedJniEnv {
public:
    ScopedJniEnv();
    ~ScopedJniEnv();

    ScopedJniEnv(const ScopedJniEnv&) = delete;
    ScopedJniEnv& operator=(const ScopedJniEnv&) = delete;

    bool IsValid() const { return m_Env != nullptr; }
    JNIEnv* Get() const { return m_Env; }
    JNIEnv* operator->() const { return m_Env; }

private:
    JavaVM* m_Vm = nullptr;
    JNIEnv* m_Env = nullptr;
    bool    m_Attached = false;
};

class FIRE2D_EXPORT JniGlobalRef {
public:
    JniGlobalRef() = default;
    explicit JniGlobalRef(jobject local);
    ~JniGlobalRef();

    JniGlobalRef(const JniGlobalRef&) = delete;
    JniGlobalRef& operator=(const JniGlobalRef&) = delete;
    JniGlobalRef(JniGlobalRef&& other) noexcept;
    JniGlobalRef& operator=(JniGlobalRef&& other) noexcept;

    jobject Get() const { return m_Handle; }

private:
    jobject m_Handle = nullptr;
};

// Global Activity reference, действительна до уничтожения процесса приложения.
FIRE2D_EXPORT jobject GetAndroidActivity();
// true если JNI exception был описан в logcat и очищен.
FIRE2D_EXPORT bool CheckJniException(JNIEnv* env);

} // namespace Fire2D::Platform
#endif
