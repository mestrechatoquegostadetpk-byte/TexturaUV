// Ponte JNI entre Kotlin (com.texturauv.app.NativeBridge) e o motor C++.
//
// Regra de threads: tudo que toca em GL ou no estado do motor roda na thread GL
// (o Kotlin usa GLSurfaceView.queueEvent). A exceção é nativeLoadObj, que é pesado (parser,
// BVH, mapa de sangramento) e roda numa thread de fundo; ele só entrega o resultado ao motor
// por setPendingAsset(), que é protegido por mutex.
#include <jni.h>

#include <memory>
#include <string>
#include <vector>

#include "core/log.h"
#include "core/mesh_asset.h"
#include "render/paint_engine.h"

using namespace tuv;

namespace {

PaintEngine* g_engine = nullptr;

// Estatísticas do último modelo carregado: [triângulos, vértices, textura, temUV(0/1), uvGerada(0/1)].
std::vector<jint> g_lastInfo(5, 0);

std::string toStdString(JNIEnv* env, jstring s) {
  if (!s) return std::string();
  const char* c = env->GetStringUTFChars(s, nullptr);
  std::string out(c ? c : "");
  if (c) env->ReleaseStringUTFChars(s, c);
  return out;
}

}  // namespace

#define JNI_FN(ret, name) extern "C" JNIEXPORT ret JNICALL Java_com_texturauv_app_NativeBridge_##name

JNI_FN(void, nativeCreate)(JNIEnv* env, jobject, jstring autosavePath) {
  if (!g_engine) g_engine = new PaintEngine();
  g_engine->setAutosavePath(toStdString(env, autosavePath));
}

// Retorna ObjError (0 = ok). Thread de fundo.
JNI_FN(jint, nativeLoadObj)(JNIEnv* env, jobject, jbyteArray data, jint texSize) {
  if (!g_engine || !data) return 1;
  const jsize len = env->GetArrayLength(data);
  std::vector<uint8_t> bytes(static_cast<size_t>(len));
  env->GetByteArrayRegion(data, 0, len, reinterpret_cast<jbyte*>(bytes.data()));
  std::shared_ptr<MeshAsset> asset;
  const ObjError err = buildAssetFromObj(bytes.data(), bytes.size(), texSize, asset);
  if (err != ObjError::Ok) return static_cast<jint>(err);
  g_lastInfo[0] = static_cast<jint>(asset->mesh.triCount());
  g_lastInfo[1] = static_cast<jint>(asset->mesh.positions.size());
  g_lastInfo[2] = asset->texSize;
  g_lastInfo[3] = asset->mesh.hasOriginalUV ? 1 : 0;
  g_lastInfo[4] = asset->mesh.uvGenerated ? 1 : 0;
  g_engine->setPendingAsset(std::move(asset));
  return 0;
}

JNI_FN(jintArray, nativeLastInfo)(JNIEnv* env, jobject) {
  jintArray arr = env->NewIntArray(static_cast<jsize>(g_lastInfo.size()));
  env->SetIntArrayRegion(arr, 0, static_cast<jsize>(g_lastInfo.size()), g_lastInfo.data());
  return arr;
}

JNI_FN(void, nativeSurfaceCreated)(JNIEnv*, jobject) {
  if (g_engine) g_engine->onSurfaceCreated();
}
JNI_FN(void, nativeSurfaceChanged)(JNIEnv*, jobject, jint w, jint h) {
  if (g_engine) g_engine->onSurfaceChanged(w, h);
}
JNI_FN(void, nativeDrawFrame)(JNIEnv*, jobject) {
  if (g_engine) g_engine->onDrawFrame();
}

JNI_FN(void, nativeOrbit)(JNIEnv*, jobject, jfloat dx, jfloat dy) {
  if (g_engine) g_engine->orbit(dx, dy);
}
JNI_FN(void, nativePan)(JNIEnv*, jobject, jfloat dx, jfloat dy) {
  if (g_engine) g_engine->pan(dx, dy);
}
JNI_FN(void, nativeZoom)(JNIEnv*, jobject, jfloat factor) {
  if (g_engine) g_engine->zoom(factor);
}
JNI_FN(void, nativeSetView)(JNIEnv*, jobject, jint preset) {
  if (g_engine) g_engine->setView(preset);
}
JNI_FN(void, nativeFrame)(JNIEnv*, jobject) {
  if (g_engine) g_engine->frameObject();
}

JNI_FN(void, nativeSetBrush)
(JNIEnv*, jobject, jfloat r, jfloat g, jfloat b, jfloat sizePx, jfloat opacity, jfloat hardness, jboolean erase) {
  if (!g_engine) return;
  BrushSettings s;
  s.r = r;
  s.g = g;
  s.b = b;
  s.sizePx = sizePx;
  s.opacity = opacity;
  s.hardness = hardness;
  s.erase = erase == JNI_TRUE;
  g_engine->setBrush(s);
}

JNI_FN(void, nativeSetSymmetry)(JNIEnv*, jobject, jboolean x, jboolean y, jboolean z, jboolean showPlane, jfloat ox, jfloat oy, jfloat oz) {
  if (!g_engine) return;
  SymmetrySettings s;
  s.x = x == JNI_TRUE;
  s.y = y == JNI_TRUE;
  s.z = z == JNI_TRUE;
  s.showPlane = showPlane == JNI_TRUE;
  s.origin = Vec3{ox, oy, oz};
  g_engine->setSymmetry(s);
}

JNI_FN(void, nativeSetShading)(JNIEnv*, jobject, jboolean lit, jboolean pixelPerfect) {
  if (!g_engine) return;
  g_engine->setShading(lit == JNI_TRUE);
  g_engine->setPixelPerfect(pixelPerfect == JNI_TRUE);
}

// phase: 0 = início, 1 = movimento, 2 = fim. `pts` = pares (x,y) em pixels (pode ser vazio).
JNI_FN(void, nativeStroke)(JNIEnv* env, jobject, jint phase, jfloatArray pts) {
  if (!g_engine) return;
  if (phase == 0) g_engine->strokeBegin();
  if (pts) {
    const jsize n = env->GetArrayLength(pts);
    std::vector<float> p(static_cast<size_t>(n));
    env->GetFloatArrayRegion(pts, 0, n, p.data());
    for (jsize i = 0; i + 1 < n; i += 2) g_engine->strokeMove(p[i], p[i + 1]);
  }
  if (phase == 2) g_engine->strokeEnd();
}

JNI_FN(jint, nativeExportPng)(JNIEnv* env, jobject, jstring path) {
  return g_engine ? g_engine->exportPng(toStdString(env, path)) : 1;
}

JNI_FN(jboolean, nativeAutosave)(JNIEnv*, jobject) {
  return (g_engine && g_engine->autosave()) ? JNI_TRUE : JNI_FALSE;
}

JNI_FN(void, nativeClearTexture)(JNIEnv*, jobject) {
  if (g_engine) g_engine->clearTexture();
}
