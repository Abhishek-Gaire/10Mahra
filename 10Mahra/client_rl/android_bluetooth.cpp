// client_rl/android_bluetooth.cpp — #35: JNI entry points called by BtHelper.
// The Java side owns RFCOMM sockets; these callbacks feed the same
// BluetoothRelayTransport (and therefore GameRoom) used by TCP and loopback.
// Android-only: keep the whole translation unit behind PLATFORM_ANDROID so
// desktop IDEs/clangd do not try to resolve JNI headers or symbols.
#ifdef PLATFORM_ANDROID

#include <jni.h>

#include <cstddef>
#include <string>

#include "android_jni.hpp"
#include "bluetooth_bridge.hpp"
#include "transport.hpp"  // PeerId

extern "C" {

JNIEXPORT void JNICALL
Java_com_nepalimahra_game_GameActivity_nativeTextChanged(JNIEnv* env, jclass,
                                                          jstring inserted,
                                                          jint deleted) {
    const char* chars = inserted ? env->GetStringUTFChars(inserted, nullptr) : nullptr;
    nepali::rl::android::enqueueTypedText(chars, static_cast<int>(deleted));
    if (chars) env->ReleaseStringUTFChars(inserted, chars);
}

JNIEXPORT void JNICALL
Java_com_nepalimahra_game_GameActivity_nativeTextSubmitted(JNIEnv*, jclass) {
    nepali::rl::android::enqueueTypedSubmit();
}

JNIEXPORT void JNICALL
Java_com_nepalimahra_game_BtHelper_onBtConnected(JNIEnv*, jclass, jint id) {
    if (nepali::rl::activeBluetoothRelay() == nullptr) return;
    const nepali::PeerId peer = nepali::rl::activeBluetoothRelay()->connect();
    nepali::rl::btJavaIds()[static_cast<int>(id)] = peer;
}

JNIEXPORT void JNICALL
Java_com_nepalimahra_game_BtHelper_onBtBytes(JNIEnv* env, jclass, jint id,
                                            jbyteArray data) {
    auto* relay = nepali::rl::activeBluetoothRelay();
    if (relay == nullptr || data == nullptr) return;
    const auto it = nepali::rl::btJavaIds().find(static_cast<int>(id));
    if (it == nepali::rl::btJavaIds().end()) return;

    const jsize n = env->GetArrayLength(data);
    std::string bytes(static_cast<std::size_t>(n), '\0');
    if (n > 0)
        env->GetByteArrayRegion(data, 0, n,
                                reinterpret_cast<jbyte*>(&bytes[0]));
    relay->receive(it->second, bytes);
}

JNIEXPORT void JNICALL
Java_com_nepalimahra_game_BtHelper_onBtDisconnected(JNIEnv*, jclass, jint id) {
    const auto it = nepali::rl::btJavaIds().find(static_cast<int>(id));
    if (it == nepali::rl::btJavaIds().end()) return;
    if (nepali::rl::activeBluetoothRelay() != nullptr)
        nepali::rl::activeBluetoothRelay()->close(it->second);
    nepali::rl::btJavaIds().erase(it);
}

}  // extern "C"

#endif  // PLATFORM_ANDROID
