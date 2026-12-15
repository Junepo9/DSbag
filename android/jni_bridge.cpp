// JNI bridge for DSbag Android frontend. Kept intentionally tiny:
// Java owns the SurfaceView/UI; this file owns one dsbag::System instance.
#include "../core/dsbag.h"
#include <jni.h>
#include <cstring>
#include <mutex>
static dsbag::System* g_sys = nullptr;
static std::mutex g_mu;
extern "C" {
JNIEXPORT jboolean JNICALL Java_com_dsbag_app_MainActivity_nativeInit(JNIEnv* env, jobject thiz, jbyteArray romBytes) {
    (void)thiz; std::lock_guard<std::mutex> lk(g_mu);
    delete g_sys; g_sys = new dsbag::System();
    if(!romBytes) return JNI_FALSE;
    jsize n = env->GetArrayLength(romBytes);
    if(n<=0) return JNI_FALSE;
    std::unique_ptr<uint8_t[]> buf(new uint8_t[(size_t)n]);
    env->GetByteArrayRegion(romBytes, 0, n, reinterpret_cast<jbyte*>(buf.get()));
    return g_sys->loadRomMemory(buf.get(), (size_t)n) ? JNI_TRUE : JNI_FALSE;
}
JNIEXPORT void JNICALL Java_com_dsbag_app_MainActivity_nativeStepFrame(JNIEnv* env, jobject thiz) {
    (void)env; (void)thiz; std::lock_guard<std::mutex> lk(g_mu); if(g_sys) g_sys->runFrame();
}
JNIEXPORT void JNICALL Java_com_dsbag_app_MainActivity_nativeGetFrame(JNIEnv* env, jobject thiz, jshortArray outTop) {
    (void)thiz; std::lock_guard<std::mutex> lk(g_mu); if(!g_sys||!outTop) return;
    jsize cap = env->GetArrayLength(outTop); size_t need = 256*192;
    if((size_t)cap < need) return;
    env->SetShortArrayRegion(outTop, 0, (jsize)need, reinterpret_cast<const jshort*>(g_sys->framebuffer()));
}
JNIEXPORT void JNICALL Java_com_dsbag_app_MainActivity_nativeSetKeys(JNIEnv* env, jobject thiz, jint held) {
    (void)env; (void)thiz; std::lock_guard<std::mutex> lk(g_mu); if(g_sys) g_sys->setKeys((uint16_t)held);
}
}
