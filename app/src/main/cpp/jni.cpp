#include <jni.h>
#include <string>
#include "audio.h"
#include "params.h"
#include "drums/drum_params.h"
#include "drums/drum_machine.h"

static Audio g_audio;
using volt::Event;

#define JNI(ret, name) extern "C" JNIEXPORT ret JNICALL Java_com_criapix_volt_Native_##name

JNI(jstring, paramTable)(JNIEnv* env, jobject) {
  std::string s;
  for (int i = 0; i < volt::kNumParams; ++i) {
    const auto& p = volt::kParams[i];
    const char* curve = p.curve == volt::Curve::Exp ? "exp" : p.curve == volt::Curve::Step ? "step" : "lin";
    s += p.name; s += '|';
    s += std::to_string(p.min); s += '|';
    s += std::to_string(p.max); s += '|';
    s += std::to_string(p.def); s += '|';
    s += curve; s += '\n';
  }
  return env->NewStringUTF(s.c_str());
}

JNI(jboolean, start)(JNIEnv*, jobject) { return g_audio.start() ? JNI_TRUE : JNI_FALSE; }
JNI(void, stop)(JNIEnv*, jobject) { g_audio.stop(); }
JNI(jstring, audioInfo)(JNIEnv* env, jobject) { return env->NewStringUTF(g_audio.info().c_str()); }
JNI(jfloat, peak)(JNIEnv*, jobject) { return g_audio.engine().peak(); }

// Same line format as paramTable, for the drum machine's own table (drums/drum_params.h).
JNI(jstring, drumParamTable)(JNIEnv* env, jobject) {
  std::string s;
  const volt::ParamInfo* t = volt::drums::drumParams();
  for (int i = 0; i < volt::drums::kNumDrumParams; ++i) {
    const auto& p = t[i];
    const char* curve = p.curve == volt::Curve::Exp ? "exp" : p.curve == volt::Curve::Step ? "step" : "lin";
    s += p.name; s += '|';
    s += std::to_string(p.min); s += '|';
    s += std::to_string(p.max); s += '|';
    s += std::to_string(p.def); s += '|';
    s += curve; s += '\n';
  }
  return env->NewStringUTF(s.c_str());
}

JNI(void, noteOn)(JNIEnv*, jobject, jint note, jfloat velocity) { g_audio.engine().post({Event::NoteOn, note, velocity}); }
JNI(void, noteOff)(JNIEnv*, jobject, jint note) { g_audio.engine().post({Event::NoteOff, note, 0.0f}); }
JNI(void, setParam)(JNIEnv*, jobject, jint id, jfloat normalized) { g_audio.engine().post({Event::SetParam, id, normalized}); }
JNI(void, aftertouch)(JNIEnv*, jobject, jfloat v) { g_audio.engine().post({Event::Aftertouch, 0, v}); }
JNI(void, breath)(JNIEnv*, jobject, jfloat v) { g_audio.engine().post({Event::Breath, 0, v}); }
JNI(void, pitchBend)(JNIEnv*, jobject, jfloat v) { g_audio.engine().post({Event::PitchBend, 0, v}); }
JNI(void, modWheel)(JNIEnv*, jobject, jfloat v) { g_audio.engine().post({Event::ModWheel, 0, v}); }
JNI(void, sustain)(JNIEnv*, jobject, jboolean on) { g_audio.engine().post({Event::Sustain, 0, on ? 1.0f : 0.0f}); }
JNI(void, allNotesOff)(JNIEnv*, jobject) { g_audio.engine().post({Event::AllNotesOff, 0, 0.0f}); }

JNI(jboolean, loadPatch)(JNIEnv* env, jobject, jfloatArray values) {
  const jsize n = env->GetArrayLength(values);
  float buf[volt::kNumParams];
  const jsize count = n < volt::kNumParams ? n : volt::kNumParams;
  env->GetFloatArrayRegion(values, 0, count, buf);
  return g_audio.engine().postPatch(buf, count) ? JNI_TRUE : JNI_FALSE;
}
JNI(jint, activeVoices)(JNIEnv*, jobject) { return g_audio.engine().activeVoices(); }
JNI(jint, voiceLimit)(JNIEnv*, jobject) { return g_audio.engine().voiceLimit(); }
JNI(void, setMaxVoices)(JNIEnv*, jobject, jint n) { g_audio.setMaxVoices(n); }

// msfa's algorithm table is a protected static member of FmCore; a trivial subclass reads it once for the UI.
#include "fm_core.h"
struct AlgoPeek : FmCore {
  void render(int32_t*, FmOpParams*, int32_t, int32_t*, int32_t) override {}
  static int32_t flags(int alg, int op) { return algorithms[alg].ops[op]; }
};
JNI(jintArray, fmAlgorithms)(JNIEnv* env, jobject) {
  jint buf[32 * 6];
  for (int a = 0; a < 32; ++a) for (int o = 0; o < 6; ++o) buf[a * 6 + o] = AlgoPeek::flags(a, o);
  jintArray out = env->NewIntArray(32 * 6);
  env->SetIntArrayRegion(out, 0, 32 * 6, buf);
  return out;
}

// ---- Drum machine ----
JNI(void, drumSetParam)(JNIEnv*, jobject, jint id, jfloat normalized) { g_audio.engine().post({Event::DrumParam, id, normalized}); }
JNI(jboolean, drumLoadKit)(JNIEnv* env, jobject, jfloatArray values) {
  const jsize n = env->GetArrayLength(values);
  float buf[volt::drums::kNumDrumParams];
  const jsize count = n < volt::drums::kNumDrumParams ? n : volt::drums::kNumDrumParams;
  env->GetFloatArrayRegion(values, 0, count, buf);
  return g_audio.engine().postKit(buf, count) ? JNI_TRUE : JNI_FALSE;
}
JNI(void, drumTrigger)(JNIEnv*, jobject, jint track, jfloat velocity, jint artic) {
  g_audio.engine().post({Event::DrumTrigger, (track & 0xff) | ((artic & 3) << 8), velocity});
}
JNI(void, drumArranger)(JNIEnv*, jobject, jint command) { g_audio.engine().post({Event::DrumArr, command, 0.0f}); }
JNI(jboolean, drumStyle)(JNIEnv* env, jobject, jintArray data, jboolean atBarEnd) {
  const jsize n = env->GetArrayLength(data);
  jint* p = env->GetIntArrayElements(data, nullptr);  // a whole rhythm is up to about 66k ints: not a stack copy
  if (!p) return JNI_FALSE;
  const bool ok = g_audio.engine().postStyle(reinterpret_cast<const int32_t*>(p), n, atBarEnd == JNI_TRUE);
  env->ReleaseIntArrayElements(data, p, JNI_ABORT);
  return ok ? JNI_TRUE : JNI_FALSE;
}
JNI(void, drumPlay)(JNIEnv*, jobject, jboolean on) { g_audio.engine().post({Event::DrumPlay, on ? 1 : 0, 0.0f}); }
JNI(void, drumBpm)(JNIEnv*, jobject, jfloat bpm) { g_audio.engine().post({Event::DrumBpm, 0, bpm}); }
JNI(void, drumScopeTrack)(JNIEnv*, jobject, jint track) { g_audio.engine().post({Event::DrumScope, track, 0.0f}); }
JNI(jboolean, drumPattern)(JNIEnv* env, jobject, jintArray data, jboolean atBarEnd) {
  static_assert(sizeof(jint) == sizeof(int32_t), "jint is 32-bit");
  const jsize n = env->GetArrayLength(data);
  jint* p = env->GetIntArrayElements(data, nullptr);
  if (!p) return JNI_FALSE;
  const bool ok = g_audio.engine().postPattern(reinterpret_cast<const int32_t*>(p), n, atBarEnd == JNI_TRUE);
  env->ReleaseIntArrayElements(data, p, JNI_ABORT);
  return ok ? JNI_TRUE : JNI_FALSE;
}
JNI(void, drumState)(JNIEnv* env, jobject, jintArray out) {
  int32_t buf[volt::drums::kStateInts];
  g_audio.engine().drumState(buf);
  const jsize n = env->GetArrayLength(out);
  env->SetIntArrayRegion(out, 0, n < volt::drums::kStateInts ? n : volt::drums::kStateInts, reinterpret_cast<const jint*>(buf));
}
JNI(jint, drumScope)(JNIEnv* env, jobject, jfloatArray out) {
  float buf[volt::drums::kScopeSamples];
  const int got = g_audio.engine().drumScope(buf, volt::drums::kScopeSamples);
  const jsize n = env->GetArrayLength(out);
  const int k = got < n ? got : n;
  env->SetFloatArrayRegion(out, 0, k, buf);
  return k;
}
JNI(jfloat, drumPeak)(JNIEnv*, jobject) { return g_audio.engine().drumPeak(); }

// ---- Accompaniment (acomp design 7; Kotlin accomp/AccompOut) ----
JNI(void, accompCmd)(JNIEnv*, jobject, jint cmd, jint layer, jfloat value) {
  g_audio.engine().post({Event::AccompCmd, (cmd & 0xff) | ((layer & 0xff) << 8), value});
}
JNI(jboolean, layerPatch)(JNIEnv* env, jobject, jint layer, jfloatArray values) {
  const jsize n = env->GetArrayLength(values);
  float buf[volt::kNumParams];
  const jsize count = n < volt::kNumParams ? n : volt::kNumParams;
  env->GetFloatArrayRegion(values, 0, count, buf);
  return g_audio.engine().postLayerPatch(layer, buf, count) ? JNI_TRUE : JNI_FALSE;
}
JNI(jboolean, mixLevel)(JNIEnv*, jobject, jint bus, jfloat gain) {
  return g_audio.engine().postMix(bus, gain) ? JNI_TRUE : JNI_FALSE;
}
JNI(void, mixState)(JNIEnv* env, jobject, jintArray out) {
  int32_t buf[volt::kMixStateInts];
  g_audio.engine().mixState(buf);
  const jsize n = env->GetArrayLength(out);
  env->SetIntArrayRegion(out, 0, n < volt::kMixStateInts ? n : volt::kMixStateInts, reinterpret_cast<const jint*>(buf));
}
JNI(void, accompState)(JNIEnv* env, jobject, jintArray out) {
  int32_t buf[volt::accomp::kAccStateInts];
  g_audio.engine().accompState(buf);
  const jsize n = env->GetArrayLength(out);
  env->SetIntArrayRegion(out, 0, n < volt::accomp::kAccStateInts ? n : volt::accomp::kAccStateInts, reinterpret_cast<const jint*>(buf));
}
