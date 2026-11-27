// client_rl/android_jni.hpp — #30/#26: tiny JNI bridge for Android-only
// platform features. raylib's android_main() thread is not attached to the
// JVM, so every call attaches and detaches around the JNI work.
#pragma once

#ifdef PLATFORM_ANDROID

#include <android/log.h>
#include <android/window.h>
#include <android_native_app_glue.h>

// Exported by raylib's Android platform (rcore_android.c).
extern "C" struct android_app* GetAndroidApp(void);

namespace nepali {
namespace rl {
namespace android {

template <typename Fn>
bool withJni(Fn fn) {
    struct android_app* app = GetAndroidApp();
    if (!app || !app->activity || !app->activity->vm || !app->activity->clazz)
        return false;
    JavaVM* vm = app->activity->vm;
    JNIEnv* env = nullptr;
    bool attached = false;
    if (vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) != JNI_OK) {
        if (vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return false;
        attached = true;
    }
    const bool ok = fn(env, app->activity->clazz);
    if (attached) vm->DetachCurrentThread();
    return ok;
}

// Real display size in pixels, needed before InitWindow fixes the screen
// aspect (#22). Display.getWidth()/getHeight() are deprecated but work on all
// supported API levels (24+).
inline bool displaySize(int& width, int& height) {
    return withJni([&](JNIEnv* env, jobject activity) {
        jclass cls = env->GetObjectClass(activity);
        jmethodID getWm = env->GetMethodID(cls, "getWindowManager",
                                           "()Landroid/view/WindowManager;");
        if (!getWm) { env->DeleteLocalRef(cls); return false; }
        jobject wm = env->CallObjectMethod(activity, getWm);
        env->DeleteLocalRef(cls);
        if (!wm) return false;
        jclass wmClass = env->FindClass("android/view/WindowManager");
        jmethodID getDisplay = env->GetMethodID(wmClass, "getDefaultDisplay",
                                                "()Landroid/view/Display;");
        jobject display = env->CallObjectMethod(wm, getDisplay);
        env->DeleteLocalRef(wm);
        env->DeleteLocalRef(wmClass);
        if (!display) return false;
        jclass displayClass = env->FindClass("android/view/Display");
        jmethodID getWidth = env->GetMethodID(displayClass, "getWidth", "()I");
        jmethodID getHeight = env->GetMethodID(displayClass, "getHeight", "()I");
        const int w = env->CallIntMethod(display, getWidth);
        const int h = env->CallIntMethod(display, getHeight);
        env->DeleteLocalRef(display);
        env->DeleteLocalRef(displayClass);
        if (w <= 0 || h <= 0) return false;
        width = w;
        height = h;
        return true;
    });
}

// #26: keep the screen awake while a round is in progress.
// ANativeActivity_setWindowFlags posts to the UI thread for us; calling
// Window.addFlags() directly off the main thread throws
// CalledFromWrongThreadException.
inline void keepScreenOn(bool on) {
    struct android_app* app = GetAndroidApp();
    if (!app || !app->activity) return;
    ANativeActivity_setWindowFlags(app->activity,
                                   on ? AWINDOW_FLAG_KEEP_SCREEN_ON : 0,
                                   on ? 0 : AWINDOW_FLAG_KEEP_SCREEN_ON);
}

// What the app wants (true only during gameplay). The lifecycle hook re-applies
// it on resume; the render loop only touches it when the scene changes.
inline bool& desiredWake() {
    static bool value = false;
    return value;
}

inline void setKeepScreenOn(bool on) {
    desiredWake() = on;
    keepScreenOn(on);
}

// #26: raylib stops polling (and therefore stops our update loop) while the
// Activity is paused, so the wake flag must be cleared from the native app
// callback. Chain it with raylib's handler instead of replacing it.
inline void installLifecycleHooks() {
    struct android_app* app = GetAndroidApp();
    if (!app || !app->onAppCmd) return;
    static void (*previous)(struct android_app*, int32_t) = nullptr;
    if (previous) return;  // already chained
    previous = app->onAppCmd;
    app->onAppCmd = [](struct android_app* a, int32_t cmd) {
        if (previous) previous(a, cmd);
        // While paused raylib blocks the render loop, so the wake flag must be
        // cleared from here; on resume restore the state the app last wanted.
        if (cmd == APP_CMD_PAUSE || cmd == APP_CMD_LOST_FOCUS ||
            cmd == APP_CMD_TERM_WINDOW) keepScreenOn(false);
        else if (cmd == APP_CMD_GAINED_FOCUS || cmd == APP_CMD_RESUME)
            keepScreenOn(desiredWake());
    };
}

}  // namespace android
}  // namespace rl
}  // namespace nepali

#endif  // PLATFORM_ANDROID
