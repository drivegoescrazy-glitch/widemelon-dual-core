// JNI bridge between the Kotlin shell and the native platform layer.
#include <android/log.h>
#include <android/native_window.h>
#include <android/native_window_jni.h>
#include <jni.h>

#include <cmath>
#include <cstdio>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "hgport/game_core.h"
#include "hgport/hash.h"
#include "hgport/input.h"
#include "hgport/layout.h"
#include "hgport/renderer.h"
#include "hgport/rom.h"
#include "hgport/timing.h"
#include "hgport/widescreen.h"

#ifdef HGPORT_WITH_ENGINE
#include "hgport/port_engine.h"
#endif

#define LOG_TAG "hgport"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGW(...) __android_log_print(ANDROID_LOG_WARN, LOG_TAG, __VA_ARGS__)

using namespace hgport;

namespace {

std::string ToStd(JNIEnv *env, jstring s) {
    if (s == nullptr) return std::string();
    const char *chars = env->GetStringUTFChars(s, nullptr);
    std::string out = chars ? chars : "";
    if (chars) env->ReleaseStringUTFChars(s, chars);
    return out;
}

jstring ToJava(JNIEnv *env, const std::string &s) {
    return env->NewStringUTF(s.c_str());
}

std::string EscapeLine(std::string s) {
    for (char &c : s) {
        if (c == '\n' || c == '\r' || c == ';') c = ' ';
    }
    return s;
}

constexpr const char *kDefaultFovyIndexNote = "fovy 45deg (FX 0x2000), matches Camera_InitInternal";

// ---- Session -------------------------------------------------------------
class Session {
public:
    Session() {
        lens.fovy_rad = FxAngleToRadians(0x2000);  // 45 degrees vertical
        lens.aspect = ClassicAspect();
        lens.z_near = 150.0;
        lens.z_far = 900.0;
        layout_engine.Parse(LayoutEngine::DefaultExpandedLayout(), &layout_error);
        renderer.reset(Renderer::Create(&renderer_error));
        pacer.Reset(NowNanoseconds());
    }

    ~Session() {
        if (renderer) renderer->DetachPanel(true);
        if (renderer) renderer->DetachPanel(false);
        renderer.reset();
    }

    Renderer *rendererOrNull() { return renderer ? renderer.get() : nullptr; }

    void RecomputeLayout(float uiScale) {
        if (!renderer) return;
        const RectF primary{0.0f, 0.0f, static_cast<float>(panel_pw), static_cast<float>(panel_ph)};
        const RectF secondary{0.0f, 0.0f, static_cast<float>(panel_sw),
                              static_cast<float>(panel_sh)};
        if (!has_secondary) {
            dual = ComputeDualLayout(ScreenMode::ClassicDs, primary, RectF{}, 0.0f, integer_scale,
                                     gap_is_hole, uiScale, false);
        } else {
            dual = ComputeDualLayout(mode, primary, secondary, gap_px, integer_scale, gap_is_hole,
                                     uiScale, bottom_fullscreen);
        }
        renderer->SetPresentation(dual, mode);
        ui_scale = uiScale;
    }

    std::unique_ptr<Renderer> renderer;
    std::string renderer_error;
    FramePacer pacer;
    DsInputState input;
    CameraLens lens;
    DualLayout dual;
    LayoutEngine layout_engine;
    std::string layout_error;
    ScreenMode mode = ScreenMode::Expanded;
    bool has_secondary = false;
    int panel_pw = 1920, panel_ph = 1080;
    int panel_sw = 1240, panel_sh = 1080;
    float gap_px = 0.0f;
    bool integer_scale = true;
    bool gap_is_hole = false;
    bool bottom_fullscreen = false;
    float ui_scale = 1.0f;
    double elapsed_seconds = 0.0;
    int last_visible = 0;
    int last_total = 0;
    double last_fps = 0.0;
    uint64_t last_frame_ns = 0;
    int64_t frames = 0;
};

std::string ReleaseInfoJson(const RomInspection &info) {
    std::ostringstream o;
    o << "supported=" << (info.supported ? 1 : 0) << ";";
    o << "title=" << EscapeLine(info.header.title) << ";";
    o << "game_code=" << EscapeLine(info.header.game_code) << ";";
    o << "size=" << info.size << ";";
    o << "sha1=" << info.sha1 << ";";
    o << "sha256=" << info.sha256 << ";";
    o << "release=" << (info.release ? info.release->id : "") << ";";
    o << "release_title=" << (info.release ? info.release->title : "") << ";";
    o << "error=" << EscapeLine(info.error) << ";";
    return o.str();
}

}  // namespace

extern "C" {

JNIEXPORT jlong JNICALL
Java_com_pokeheartgold_thor_NativePort_nativeCreate(JNIEnv *, jobject) {
    return reinterpret_cast<jlong>(new Session());
}

JNIEXPORT void JNICALL
Java_com_pokeheartgold_thor_NativePort_nativeDestroy(JNIEnv *, jobject, jlong handle) {
    delete reinterpret_cast<Session *>(handle);
}

JNIEXPORT jstring JNICALL
Java_com_pokeheartgold_thor_NativePort_nativeRendererError(JNIEnv *env, jobject, jlong handle) {
    Session *s = reinterpret_cast<Session *>(handle);
    if (!s) return ToJava(env, "no session");
    if (!s->renderer) return ToJava(env, s->renderer_error);
    return ToJava(env, s->renderer->LastError());
}

JNIEXPORT jboolean JNICALL
Java_com_pokeheartgold_thor_NativePort_nativeAttachSurface(JNIEnv *env, jobject, jlong handle,
                                                           jboolean primary, jobject surface,
                                                           jint width, jint height) {
    Session *s = reinterpret_cast<Session *>(handle);
    if (!s || !s->renderer || surface == nullptr) return JNI_FALSE;
    ANativeWindow *window = ANativeWindow_fromSurface(env, surface);
    if (window == nullptr) return JNI_FALSE;
    std::string err;
    const bool ok = s->renderer->AttachPanel(primary != 0u, window, width, height, &err);
    ANativeWindow_release(window);
    if (!ok) {
        LOGW("attach panel failed: %s", err.c_str());
        return JNI_FALSE;
    }
    if (primary) {
        s->panel_pw = width;
        s->panel_ph = height;
    } else {
        s->panel_sw = width;
        s->panel_sh = height;
        s->has_secondary = true;
    }
    s->RecomputeLayout(s->ui_scale);
    LOGI("panel %s attached: %dx%d", primary ? "primary" : "secondary", width, height);
    return JNI_TRUE;
}

JNIEXPORT void JNICALL
Java_com_pokeheartgold_thor_NativePort_nativeDetachSurface(JNIEnv *, jobject, jlong handle,
                                                           jboolean primary) {
    Session *s = reinterpret_cast<Session *>(handle);
    if (!s || !s->renderer) return;
    s->renderer->DetachPanel(primary != 0u);
    if (!primary) s->has_secondary = false;
    s->RecomputeLayout(s->ui_scale);
}

JNIEXPORT void JNICALL
Java_com_pokeheartgold_thor_NativePort_nativeSetPresentation(
    JNIEnv *, jobject, jlong handle, jint mode, jint pw, jint ph, jint sw, jint sh, jfloat gap,
    jboolean integer_scale, jboolean gap_is_hole, jfloat ui_scale,
    jboolean bottom_fullscreen) {
    Session *s = reinterpret_cast<Session *>(handle);
    if (!s) return;
    s->mode = mode == 0 ? ScreenMode::Expanded : ScreenMode::ClassicDs;
    s->panel_pw = pw;
    s->panel_ph = ph;
    s->has_secondary = sw > 0 && sh > 0;
    s->panel_sw = sw;
    s->panel_sh = sh;
    s->gap_px = gap;
    s->integer_scale = integer_scale != 0u;
    s->gap_is_hole = gap_is_hole != 0u;
    s->bottom_fullscreen = bottom_fullscreen != 0u;
    s->RecomputeLayout(ui_scale);
}

JNIEXPORT void JNICALL
Java_com_pokeheartgold_thor_NativePort_nativeRenderFrame(JNIEnv *, jobject, jlong handle,
                                                        jlong time_ns) {
    Session *s = reinterpret_cast<Session *>(handle);
    if (!s || !s->renderer) return;
    const uint64_t now = static_cast<uint64_t>(time_ns);
    const FramePacer::Step step = s->pacer.Advance(now);
    s->elapsed_seconds += step.logic_steps * step.frame_seconds;
    // Logic is advanced at the original 59.8261 Hz, never faster, even when
    // the panel refreshes at 120 Hz.
    for (int i = 0; i < step.logic_steps; ++i) {
        // GameCore::AdvanceFrame(input) is called here once the engine is linked.
    }
    LayoutInput li;
    li.primary = RectF{0.0f, 0.0f, static_cast<float>(s->panel_pw),
                       static_cast<float>(s->panel_ph)};
    li.secondary = s->has_secondary
                       ? RectF{0.0f, 0.0f, static_cast<float>(s->panel_sw),
                               static_cast<float>(s->panel_sh)}
                       : RectF{};
    li.combined = s->dual.canvas;
    li.ui_scale = s->ui_scale;
    const SceneStats stats = s->renderer->RenderBringUpScene(
        s->elapsed_seconds, li, s->mode, s->lens, s->integer_scale);
    s->last_visible = stats.visible_objects;
    s->last_total = stats.total_objects;
    ++s->frames;
    if (s->last_frame_ns != 0 && now > s->last_frame_ns) {
        const double dt = (now - s->last_frame_ns) / 1e9;
        if (dt > 0.0) s->last_fps = s->last_fps * 0.9 + (1.0 / dt) * 0.1;
    }
    s->last_frame_ns = now;
}

JNIEXPORT jboolean JNICALL
Java_com_pokeheartgold_thor_NativePort_nativeKey(JNIEnv *, jobject, jlong handle, jint keycode,
                                                 jboolean down) {
    Session *s = reinterpret_cast<Session *>(handle);
    if (!s) return JNI_FALSE;
    DsButton button;
    if (!MapAndroidKeycode(keycode, &button)) return JNI_FALSE;
    if (down != 0u) {
        s->input.held |= button;
    } else {
        s->input.held &= ~static_cast<unsigned>(button);
    }
    return JNI_TRUE;
}

JNIEXPORT jboolean JNICALL
Java_com_pokeheartgold_thor_NativePort_nativeTouch(JNIEnv *, jobject, jlong handle,
                                                    jboolean secondary, jint action, jfloat x,
                                                    jfloat y) {
    Session *s = reinterpret_cast<Session *>(handle);
    if (!s) return JNI_FALSE;
    if (action == 1) {  // ACTION_UP
        s->input.touch_down = false;
        return JNI_TRUE;
    }
    return UpdateTouch(&s->input, s->dual, s->mode, secondary != 0u, x, y) ? JNI_TRUE
                                                                         : JNI_FALSE;
}

JNIEXPORT jstring JNICALL
Java_com_pokeheartgold_thor_NativePort_nativeInspectRom(JNIEnv *env, jobject, jlong,
                                                        jstring path) {
    const RomInspection info = InspectRom(ToStd(env, path));
    return ToJava(env, ReleaseInfoJson(info));
}

JNIEXPORT jstring JNICALL
Java_com_pokeheartgold_thor_NativePort_nativeInstallRom(JNIEnv *env, jobject, jlong,
                                                        jstring rom_path, jstring install_root,
                                                        jobject callback) {
    InstallProgress progress;
    jobject cb = callback;
    JavaVM *vm = nullptr;
    env->GetJavaVM(&vm);
    if (cb != nullptr) {
        progress.report = [vm, cb](int percent, const std::string &phase) {
            JNIEnv *e = nullptr;
            bool attached = false;
            if (vm->GetEnv(reinterpret_cast<void **>(&e), JNI_VERSION_1_6) != JNI_OK) {
                if (vm->AttachCurrentThread(&e, nullptr) != JNI_OK) return;
                attached = true;
            }
            jclass cls = e->GetObjectClass(cb);
            jmethodID mid = e->GetMethodID(cls, "onProgress", "(ILjava/lang/String;)V");
            if (mid != nullptr) {
                jstring msg = e->NewStringUTF(phase.c_str());
                e->CallVoidMethod(cb, mid, percent, msg);
                e->DeleteLocalRef(msg);
            }
            e->DeleteLocalRef(cls);
            if (attached) vm->DetachCurrentThread();
        };
    }
    const InstallResult r = RomBootstrap::Install(ToStd(env, rom_path), ToStd(env, install_root),
                                                  progress);
    std::ostringstream o;
    o << "ok=" << (r.ok ? 1 : 0) << ";";
    o << "already=" << (r.already_installed ? 1 : 0) << ";";
    o << "release=" << r.release_id << ";";
    o << "assets=" << r.assets << ";";
    o << "narcs=" << r.narcs << ";";
    o << "bytes=" << r.extracted_bytes << ";";
    o << "dir=" << EscapeLine(r.install_dir) << ";";
    o << "error=" << EscapeLine(r.error) << ";";
    return ToJava(env, o.str());
}

JNIEXPORT jstring JNICALL
Java_com_pokeheartgold_thor_NativePort_nativeValidateInstall(JNIEnv *env, jobject, jlong,
                                                             jstring root, jboolean deep) {
    const InstallStatus st = RomBootstrap::Validate(ToStd(env, root), deep != 0u);
    std::ostringstream o;
    o << "present=" << (st.present ? 1 : 0) << ";";
    o << "intact=" << (st.intact ? 1 : 0) << ";";
    o << "release=" << st.release_id << ";";
    o << "assets=" << st.assets << ";";
    o << "rom_sha256=" << st.rom_sha256 << ";";
    o << "error=" << EscapeLine(st.error) << ";";
    return ToJava(env, o.str());
}

JNIEXPORT jboolean JNICALL
Java_com_pokeheartgold_thor_NativePort_nativeResetInstall(JNIEnv *env, jobject, jlong,
                                                          jstring root) {
    std::string err;
    const bool ok = RomBootstrap::Reset(ToStd(env, root), &err);
    if (!ok) LOGW("reset failed: %s", err.c_str());
    return ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jstring JNICALL
Java_com_pokeheartgold_thor_NativePort_nativeDefaultLayout(JNIEnv *env, jobject, jlong, jint mode) {
    return ToJava(env, mode == 0 ? LayoutEngine::DefaultExpandedLayout()
                                 : LayoutEngine::DefaultClassicLayout());
}

JNIEXPORT jboolean JNICALL
Java_com_pokeheartgold_thor_NativePort_nativeSetLayoutOverride(JNIEnv *env, jobject, jlong handle,
                                                                jstring text) {
    Session *s = reinterpret_cast<Session *>(handle);
    if (!s) return JNI_FALSE;
    const std::string t = ToStd(env, text);
    LayoutEngine engine;
    std::string err;
    const char *base = s->mode == ScreenMode::Expanded ? LayoutEngine::DefaultExpandedLayout()
                                                      : LayoutEngine::DefaultClassicLayout();
    if (!engine.Parse(base, &err)) return JNI_FALSE;
    if (!t.empty() && !engine.Merge(t, true, &err)) {
        s->layout_error = err;
        return JNI_FALSE;
    }
    s->layout_engine = std::move(engine);
    s->layout_error.clear();
    if (s->renderer) s->renderer->SetLayoutText(t);
    return JNI_TRUE;
}

JNIEXPORT jstring JNICALL
Java_com_pokeheartgold_thor_NativePort_nativeStatus(JNIEnv *env, jobject, jlong handle,
                                                    jstring install_root) {
    Session *s = reinterpret_cast<Session *>(handle);
    std::ostringstream o;
    if (!s) return ToJava(env, "error=no session;");
    o << "mode=" << ScreenModeName(s->mode) << ";";
    o << "secondary=" << (s->has_secondary ? 1 : 0) << ";";
    o << "panel=" << s->panel_pw << "x" << s->panel_ph << ";";
    o << "panel2=" << s->panel_sw << "x" << s->panel_sh << ";";
    o << "gap=" << s->gap_px << ";";
    o << "bottom_fullscreen=" << (s->bottom_fullscreen ? 1 : 0) << ";";
    o << "canvas_aspect=" << ExpandedAspect(s->dual) << ";";
    o << "scale=" << s->dual.scale << ";";
    o << "objects_visible=" << s->last_visible << ";";
    o << "objects_total=" << s->last_total << ";";
    o << "fps=" << s->last_fps << ";";
    o << "frames=" << s->frames << ";";
    o << "presented=" << (s->renderer ? s->renderer->PresentedFrames() : 0) << ";";
    o << "egl=" << (s->renderer ? EscapeLine(s->renderer->ConfigSummary()) : "no renderer") << ";";
    o << "renderer_error="
      << EscapeLine(s->renderer ? s->renderer->LastError() : s->renderer_error) << ";";
    o << "game_core=" << (CreateGameCore() != nullptr ? 1 : 0) << ";";
#ifdef HGPORT_WITH_ENGINE
    {
        const engine::ModuleSelfTest t = engine::RunCameraModuleSelfTest();
        o << "engine_modules=" << engine::LinkedModuleNames() << ";";
        o << "engine_selftest=" << (t.ran ? 1 : 0) << ";";
        o << "engine_aspect_classic=" << t.classic_aspect << ";";
        o << "engine_aspect_expanded=" << t.expanded_aspect << ";";
        o << "engine_fovy_deg=" << (t.fov_y_radians * 180.0 / kPi) << ";";
        o << "engine_shim_calls=" << t.shim_calls << ";";
    }
#else
    o << "engine_modules=none;";
#endif
    o << "sha256_selfcheck=" << Sha256Hex("abc", 3) << ";";
    o << "sha256_expected=ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad;";
    o << "layout=" << (s->layout_error.empty() ? "ok" : EscapeLine(s->layout_error)) << ";";
    o << "note=" << kDefaultFovyIndexNote << ";";
    if (install_root != nullptr) {
        const InstallStatus st = RomBootstrap::Validate(ToStd(env, install_root), false);
        o << "install_present=" << (st.present ? 1 : 0) << ";";
        o << "install_intact=" << (st.intact ? 1 : 0) << ";";
        o << "install_release=" << st.release_id << ";";
        o << "install_assets=" << st.assets << ";";
        o << "install_error=" << EscapeLine(st.error) << ";";
    }
    return ToJava(env, o.str());
}

JNIEXPORT jstring JNICALL
Java_com_pokeheartgold_thor_NativePort_nativeRunDiagnostics(JNIEnv *env, jobject, jlong handle) {
    Session *s = reinterpret_cast<Session *>(handle);
    std::ostringstream o;
    o << "HG/SS platform diagnostics\n";
    o << "sha256(abc) = " << Sha256Hex("abc", 3) << "\n";
    o << "sha1(abc)   = " << Sha1Hex("abc", 3) << "\n";
    if (s) {
        o << "presentation = " << ScreenModeName(s->mode) << "\n";
        o << "expanded aspect = " << ExpandedAspect(s->dual) << "\n";
        o << "camera fovx = " << (s->lens.HorizontalFov() * 180.0 / kPi) << " deg\n";
        o << "panel scale = " << s->dual.scale << " px per DS pixel\n";
        o << "bottom screen = "
          << (s->bottom_fullscreen ? "full panel, own view at the panel aspect (no stretch)"
                                   : "native proportions")
          << "\n";
        if (s->bottom_fullscreen && !s->dual.secondary_view.empty()) {
            o << "bottom view = " << s->dual.secondary_view.w << "x"
              << s->dual.secondary_view.h << " DS units at "
              << (s->dual.secondary_view.w / s->dual.secondary_view.h)
              << ":1, panel = " << s->panel_sw << "x" << s->panel_sh << "\n";
        }
        o << "panels = " << s->panel_pw << "x" << s->panel_ph << ", " << s->panel_sw << "x"
          << s->panel_sh << (s->has_secondary ? " (both)" : " (single)") << "\n";
        o << "game engine bootable = " << (CreateGameCore() != nullptr ? "yes" : "no") << "\n";
#ifdef HGPORT_WITH_ENGINE
        {
            const engine::ModuleSelfTest t = engine::RunCameraModuleSelfTest();
            o << "ported game modules = " << engine::LinkedModuleNames() << "\n";
            o << "camera module self-test = " << (t.ran ? "ran" : "failed") << "\n";
            if (t.ran) {
                o << "  classic aspect  = " << t.classic_aspect << " (hardware 4:3)\n";
                o << "  expanded aspect = " << t.expanded_aspect << " (panel)\n";
                o << "  vertical fov    = " << (t.fov_y_radians * 180.0 / kPi) << " deg\n";
                o << "  shim calls      = " << t.shim_calls << "\n";
            }
        }
#endif
    }
    if (s && s->renderer) {
        o << "renderer = ready, " << s->renderer->PresentedFrames() << " frames presented\n";
        o << "egl = " << s->renderer->ConfigSummary() << "\n";
        if (!s->renderer->LastError().empty()) {
            o << "renderer error = " << s->renderer->LastError() << "\n";
        }
    } else {
        o << "renderer = unavailable " << (s ? s->renderer_error : std::string()) << "\n";
    }
    o << "tip: adb logcat -s hgport:V hgport/gl:V hgport/display:V\n";
    return ToJava(env, o.str());
}

}  // extern "C"
