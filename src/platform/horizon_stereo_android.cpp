// Android backend of platform/horizon_stereo.hpp: org.opend2k.HorizonStereo (android/app/src/main/java) through JNI.
#include "platform/horizon_stereo.hpp"

#include <SDL3/SDL.h>
#include <jni.h>

#include <atomic>

namespace d2k::platform::horizon {

namespace {

JNIEnv* jni() { return static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv()); }

// A pending Java exception: logged (ExceptionDescribe, to logcat) and cleared.
bool clearException(JNIEnv* env) {
    if (!env->ExceptionCheck()) return false;
    env->ExceptionDescribe();
    env->ExceptionClear();
    return true;
}

// org.opend2k.HorizonStereo through the activity's class loader (as http_client_android.cpp); a global reference.
// Each step runs only if the previous one succeeded: no other JNI call is allowed while an exception is pending.
jclass bridge(JNIEnv* env) {
    static jclass cls = nullptr;
    static bool tried = false;
    if (cls || tried) return cls;
    tried = true;
    jobject activity = static_cast<jobject>(SDL_GetAndroidActivity());
    if (!activity) return nullptr;
    jclass actCls = env->GetObjectClass(activity);
    jmethodID getLoader = env->GetMethodID(actCls, "getClassLoader", "()Ljava/lang/ClassLoader;");
    jobject loader = getLoader ? env->CallObjectMethod(activity, getLoader) : nullptr;
    jclass loaderCls = loader && !env->ExceptionCheck() ? env->FindClass("java/lang/ClassLoader") : nullptr;
    jmethodID loadClass =
        loaderCls ? env->GetMethodID(loaderCls, "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;") : nullptr;
    jstring name = loadClass ? env->NewStringUTF("org.opend2k.HorizonStereo") : nullptr;
    jobject c = name ? env->CallObjectMethod(loader, loadClass, name) : nullptr;
    if (clearException(env)) c = nullptr;
    if (c) cls = static_cast<jclass>(env->NewGlobalRef(c));
    if (name) env->DeleteLocalRef(name);
    if (c) env->DeleteLocalRef(c);
    if (loaderCls) env->DeleteLocalRef(loaderCls);
    if (loader) env->DeleteLocalRef(loader);
    env->DeleteLocalRef(actCls);
    env->DeleteLocalRef(activity);
    if (!cls) SDL_Log("Horizon OS stereo composition: org.opend2k.HorizonStereo not loaded");
    return cls;
}

jmethodID requestMethod = nullptr;  // HorizonStereo.request(boolean), resolved by available()

// HorizonStereo.nativeState (UI thread, or SDL's inside request()), read by SDL's thread: the state and composedSbs
// in one value, so a reader never sees one without the other.
constexpr int kSbs = 4;  // the composition bit; the low bits hold the State
std::atomic<int> pushed{int(State::Mono)};

void JNICALL nativeState(JNIEnv*, jclass, jint s, jboolean sbs) {
    const State st = s == 0 ? State::Mono : s == 1 ? State::Pending : s == 2 ? State::Active : State::Failed;
    pushed.store(int(st) | (sbs == JNI_TRUE ? kSbs : 0));
}

// A request that did not reach the Java side: Failed, the composition unchanged.
void markFailed() {
    int v = pushed.load();
    while (!pushed.compare_exchange_weak(v, int(State::Failed) | (v & kSbs))) {}
}

// Registered before the Java side can push (it pushes only after available()).
bool registerNatives(JNIEnv* env, jclass cls) {
    static const JNINativeMethod methods[] = {
        {const_cast<char*>("nativeState"), const_cast<char*>("(IZ)V"), reinterpret_cast<void*>(nativeState)},
    };
    const bool ok = env->RegisterNatives(cls, methods, 1) == JNI_OK;
    return !clearException(env) && ok;
}

}  // namespace

bool available() {
    static int cached = -1;
    if (cached >= 0) return cached == 1;
    cached = 0;
    JNIEnv* env = jni();
    jclass cls = env ? bridge(env) : nullptr;
    jmethodID m = cls && registerNatives(env, cls) ? env->GetStaticMethodID(cls, "available", "()Z") : nullptr;
    requestMethod = m ? env->GetStaticMethodID(cls, "request", "(Z)V") : nullptr;
    const bool ok = requestMethod && env->CallStaticBooleanMethod(cls, m);
    if (env && !clearException(env) && ok) cached = 1;
    SDL_Log("Horizon OS stereo composition: %s", cached == 1 ? "available" : "not available");
    return cached == 1;
}

void request(bool on) {
    static int sent = -1;  // (SDL's thread) the last request made; -1 none yet. A failed one is not retried.
    if (!available() || int(on) == sent) return;
    sent = int(on);
    JNIEnv* env = jni();
    env->CallStaticVoidMethod(bridge(env), requestMethod, jboolean(on));
    if (!clearException(env)) return;
    SDL_Log("Horizon OS stereo composition: request(%s) failed", on ? "on" : "off");
    markFailed();
}

Status status() {
    if (!available()) return {};
    const int v = pushed.load();
    return {State(v & (kSbs - 1)), (v & kSbs) != 0};
}

}  // namespace d2k::platform::horizon
