// client_rl/android_jni.hpp — #30/#26: tiny JNI bridge for Android-only
// platform features. raylib's android_main() thread is not attached to the
// JVM, so every call attaches and detaches around the JNI work.
#pragma once

#ifdef PLATFORM_ANDROID

#include <android/log.h>
#include <android/window.h>
#include <android_native_app_glue.h>

#include <cstdint>
#include <cstdio>
#include <string>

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

// NativeActivity is a Context. Callers own the returned local ref and must
// delete it; pending exceptions are cleared here so they cannot leak into the
// next JNI call on an attached thread.
inline jobject systemService(JNIEnv* env, jobject activity, const char* name) {
    jclass cls = env->GetObjectClass(activity);
    jmethodID get = env->GetMethodID(cls, "getSystemService",
                                     "(Ljava/lang/String;)Ljava/lang/Object;");
    env->DeleteLocalRef(cls);
    if (!get) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        return nullptr;
    }
    jstring jname = env->NewStringUTF(name);
    jobject service = env->CallObjectMethod(activity, get, jname);
    env->DeleteLocalRef(jname);
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        if (service) env->DeleteLocalRef(service);
        return nullptr;
    }
    return service;
}

// #32: getifaddrs() can list a cellular or virtual interface first on Android.
// WifiManager reports the actual Wi-Fi/hotspot address friends can reach, so
// prefer it for the Home QR when it is a private LAN address.
inline bool wifiAddress(std::string& ip) {
    return withJni([&](JNIEnv* env, jobject activity) {
        jobject wm = systemService(env, activity, "wifi");
        if (!wm) return false;
        jclass wmCls = env->GetObjectClass(wm);
        jmethodID getInfo = env->GetMethodID(wmCls, "getConnectionInfo",
                                             "()Landroid/net/wifi/WifiInfo;");
        jobject info = getInfo ? env->CallObjectMethod(wm, getInfo) : nullptr;
        env->DeleteLocalRef(wmCls);
        env->DeleteLocalRef(wm);
        if (!info) {
            if (env->ExceptionCheck()) env->ExceptionClear();
            return false;
        }
        jclass infoCls = env->GetObjectClass(info);
        jmethodID getIp = env->GetMethodID(infoCls, "getIpAddress", "()I");
        const jint raw = getIp ? env->CallIntMethod(info, getIp) : 0;
        env->DeleteLocalRef(infoCls);
        env->DeleteLocalRef(info);
        if (env->ExceptionCheck()) { env->ExceptionClear(); return false; }

        // WifiInfo encodes IPv4 in host order (low byte first). Never advertise
        // 0.0.0.0, loopback or a cellular IP — friends reach us over Wi-Fi only.
        const uint32_t v = static_cast<uint32_t>(raw);
        const unsigned a = v & 0xff, b = (v >> 8) & 0xff;
        if (!(a == 10 || (a == 172 && b >= 16 && b <= 31) ||
              (a == 192 && b == 168))) return false;
        char buf[16];
        std::snprintf(buf, sizeof buf, "%u.%u.%u.%u", a, b,
                      (v >> 16) & 0xff, (v >> 24) & 0xff);
        ip = buf;
        return true;
    });
}

// #32: Android filters multicast datagrams unless a MulticastLock is held.
// The lock must be a global ref: withJni() detaches the thread after each call,
// which invalidates local refs.
inline jobject& multicastLock() {
    static jobject lock = nullptr;
    return lock;
}

inline bool setMulticastLock(bool on) {
    if (on == (multicastLock() != nullptr)) return true;
    return withJni([on](JNIEnv* env, jobject activity) {
        if (!on) {
            if (multicastLock()) {
                jclass cls = env->GetObjectClass(multicastLock());
                jmethodID release = env->GetMethodID(cls, "release", "()V");
                if (release) env->CallVoidMethod(multicastLock(), release);
                env->DeleteLocalRef(cls);
                env->DeleteGlobalRef(multicastLock());
                multicastLock() = nullptr;
                if (env->ExceptionCheck()) env->ExceptionClear();
            }
            return true;
        }
        jobject wm = systemService(env, activity, "wifi");
        if (!wm) return false;
        jclass wmCls = env->FindClass("android/net/wifi/WifiManager");
        jmethodID create = wmCls ? env->GetMethodID(
            wmCls, "createMulticastLock",
            "(Ljava/lang/String;)Landroid/net/wifi/WifiManager$MulticastLock;") : nullptr;
        jstring tag = create ? env->NewStringUTF("10Mahra") : nullptr;
        jobject local = create ? env->CallObjectMethod(wm, create, tag) : nullptr;
        if (tag) env->DeleteLocalRef(tag);
        if (wmCls) env->DeleteLocalRef(wmCls);
        env->DeleteLocalRef(wm);
        if (!local) {
            if (env->ExceptionCheck()) env->ExceptionClear();
            return false;
        }
        jobject global = env->NewGlobalRef(local);
        env->DeleteLocalRef(local);
        jclass lockCls = env->FindClass("android/net/wifi/WifiManager$MulticastLock");
        jmethodID acquire = lockCls ? env->GetMethodID(lockCls, "acquire", "()V") : nullptr;
        if (acquire) env->CallVoidMethod(global, acquire);
        if (lockCls) env->DeleteLocalRef(lockCls);
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            env->DeleteGlobalRef(global);
            return false;
        }
        multicastLock() = global;
        return true;
    });
}

// #11: short vibration on your turn / a captured ten. getSystemService()
// returns the deprecated-but-supported Vibrator on every supported API level,
// so no Java helper class (and no classloader dance) is needed here.
inline void vibrate(jlong ms) {
    withJni([ms](JNIEnv* env, jobject activity) {
        jobject vib = systemService(env, activity, "vibrator");
        if (!vib) return true;
        jclass cls = env->GetObjectClass(vib);
        jmethodID buzz = env->GetMethodID(cls, "vibrate", "(J)V");
        if (buzz) env->CallVoidMethod(vib, buzz, ms);
        env->DeleteLocalRef(cls);
        env->DeleteLocalRef(vib);
        if (env->ExceptionCheck()) env->ExceptionClear();
        return true;
    });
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
