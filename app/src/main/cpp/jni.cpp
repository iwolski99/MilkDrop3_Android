// jni.cpp - Kotlin <-> engine
#include "engine.h"
#include <jni.h>
#include <vector>

#define F(ret, name) extern "C" JNIEXPORT ret JNICALL Java_com_milkdrop3_player_Native_##name
static std::string Str(JNIEnv* e, jstring s) { const char* c = e->GetStringUTFChars(s, nullptr); std::string r = c ? c : ""; if (c) e->ReleaseStringUTFChars(s, c); return r; }

F(jboolean, loadPack)(JNIEnv* e, jobject, jbyteArray a) { jsize n = e->GetArrayLength(a); std::vector<unsigned char> b(n); e->GetByteArrayRegion(a, 0, n, (jbyte*)b.data()); return Engine::LoadPresetPack(b.data(), b.size()); }
F(jint, presetCount)(JNIEnv*, jobject) { return Engine::PresetCount(); }
// names can hold characters that are not valid "modified UTF-8", so hand over raw bytes
F(jbyteArray, presetName)(JNIEnv* e, jobject, jint i) { std::string s = Engine::PresetName(i); jbyteArray r = e->NewByteArray((jsize)s.size()); e->SetByteArrayRegion(r, 0, (jsize)s.size(), (const jbyte*)s.data()); return r; }
F(void, setMask)(JNIEnv* e, jobject, jbyteArray a) { jsize n = e->GetArrayLength(a); std::vector<unsigned char> b(n); e->GetByteArrayRegion(a, 0, n, (jbyte*)b.data()); Engine::SetMask(b); }
F(void, contextCreated)(JNIEnv*, jobject) { Engine::ContextCreated(); }
F(void, resize)(JNIEnv*, jobject, jint w, jint h) { Engine::Resize(w, h); }
F(void, frame)(JNIEnv*, jobject, jdouble now, jlong played) { Engine::Frame(now, played, 0); }
F(void, audioStart)(JNIEnv*, jobject, jint rate) { Engine::AudioStart(rate); }
F(void, audioActive)(JNIEnv*, jobject, jboolean on) { Engine::AudioActive(on); }
F(void, audioPush)(JNIEnv* e, jobject, jfloatArray a, jint frames)
{
    if (frames <= 0 || e->GetArrayLength(a) < frames * 2) return;
    static thread_local std::vector<float> b; b.resize(frames * 2); e->GetFloatArrayRegion(a, 0, frames * 2, b.data()); Engine::AudioPush(b.data(), frames);
}
F(void, setParam)(JNIEnv* e, jobject, jstring k, jfloat v) { Engine::SetParam(Str(e, k), v); }
F(void, next)(JNIEnv*, jobject) { Engine::Next(); }
F(void, prev)(JNIEnv*, jobject) { Engine::Prev(); }
F(void, show)(JNIEnv*, jobject, jint i) { Engine::Show(i); }
F(void, status)(JNIEnv* e, jobject, jfloatArray out) { auto s = Engine::GetStatus(); float v[18] = { (float)s.preset, s.bpm, s.fps, (float)s.w, (float)s.h, (float)s.mirror, (float)s.look, (float)s.drops,
      (float)s.scene, (float)s.mode3d, (float)s.section, (float)s.level, (float)s.pending, (float)s.votes, (float)s.likes, (float)s.nh, s.bred ? 1.f : 0.f, s.liked ? 1.f : 0.f }; e->SetFloatArrayRegion(out, 0, 18, v); }
F(void, setDataDir)(JNIEnv* e, jobject, jstring d) { Engine::SetDataDir(Str(e, d)); }
F(void, breed)(JNIEnv*, jobject, jint a) { Engine::BreedAction(a); }
F(void, resetSpeed)(JNIEnv*, jobject) { Engine::ResetSpeed(); }
F(jint, sceneLevel)(JNIEnv*, jobject, jint i) { return Engine::SceneLevel(i); }
F(jbyteArray, error)(JNIEnv* e, jobject) { auto s = Engine::GetStatus().error; jbyteArray r = e->NewByteArray((jsize)s.size()); e->SetByteArrayRegion(r, 0, (jsize)s.size(), (const jbyte*)s.data()); return r; }
