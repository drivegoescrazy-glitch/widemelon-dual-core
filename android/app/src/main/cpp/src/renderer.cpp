#include "hgport/renderer.h"

#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <android/log.h>
#include <android/native_window.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "hgport/timing.h"

#define HGLOG(...) __android_log_print(ANDROID_LOG_INFO, "hgport/gl", __VA_ARGS__)
#define HGWARN(...) __android_log_print(ANDROID_LOG_WARN, "hgport/gl", __VA_ARGS__)

namespace hgport {
namespace {

struct Vertex {
    float x, y, z;
    float r, g, b, a;
};

const char *kVertexShader = R"GLSL(#version 300 es
layout(location = 0) in vec3 a_pos;
layout(location = 1) in vec4 a_color;
uniform mat4 u_mvp;
out vec4 v_color;
void main() {
    v_color = a_color;
    gl_Position = u_mvp * vec4(a_pos, 1.0);
}
)GLSL";

const char *kFragmentShader = R"GLSL(#version 300 es
precision mediump float;
in vec4 v_color;
out vec4 o_color;
void main() {
    o_color = v_color;
}
)GLSL";

GLuint Compile(GLenum type, const char *src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512];
        glGetShaderInfoLog(s, sizeof(log), nullptr, log);
        std::fprintf(stderr, "hgport: shader compile failed: %s\n", log);
        glDeleteShader(s);
        return 0;
    }
    return s;
}

GLuint BuildProgram() {
    GLuint vs = Compile(GL_VERTEX_SHADER, kVertexShader);
    GLuint fs = Compile(GL_FRAGMENT_SHADER, kFragmentShader);
    if (!vs || !fs) {
        if (vs) glDeleteShader(vs);
        if (fs) glDeleteShader(fs);
        return 0;
    }
    GLuint p = glCreateProgram();
    glAttachShader(p, vs);
    glAttachShader(p, fs);
    glLinkProgram(p);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[512];
        glGetProgramInfoLog(p, sizeof(log), nullptr, log);
        std::fprintf(stderr, "hgport: program link failed: %s\n", log);
        glDeleteProgram(p);
        return 0;
    }
    return p;
}

void PushQuad(std::vector<Vertex> &v, float x0, float y0, float x1, float y1, float z,
              const float c[4]) {
    const Vertex a{x0, y0, z, c[0], c[1], c[2], c[3]};
    const Vertex b{x1, y0, z, c[0], c[1], c[2], c[3]};
    const Vertex d{x1, y1, z, c[0], c[1], c[2], c[3]};
    const Vertex e{x0, y1, z, c[0], c[1], c[2], c[3]};
    v.push_back(a);
    v.push_back(b);
    v.push_back(d);
    v.push_back(a);
    v.push_back(d);
    v.push_back(e);
}

void PushBox(std::vector<Vertex> &v, float cx, float cz, float size, float height,
             const float base[4]) {
    const float x0 = cx - size, x1 = cx + size;
    const float z0 = cz - size, z1 = cz + size;
    const float y0 = 0.0f, y1 = height;
    // Four sides + lid, emitted as vertical quads in world XZ.
    auto side = [&](float ax, float az, float bx, float bz) {
        const Vertex p0{ax, y0, az, base[0], base[1], base[2], base[3]};
        const Vertex p1{bx, y0, bz, base[0], base[1], base[2], base[3]};
        const Vertex p2{bx, y1, bz, base[0] * 1.2f, base[1] * 1.2f, base[2] * 1.2f, base[3]};
        const Vertex p3{ax, y1, az, base[0] * 1.2f, base[1] * 1.2f, base[2] * 1.2f, base[3]};
        v.push_back(p0);
        v.push_back(p1);
        v.push_back(p2);
        v.push_back(p0);
        v.push_back(p2);
        v.push_back(p3);
    };
    side(x0, z0, x1, z0);
    side(x1, z0, x1, z1);
    side(x1, z1, x0, z1);
    side(x0, z1, x0, z0);
    const Vertex t0{x0, y1, z0, base[0] * 1.4f, base[1] * 1.4f, base[2] * 1.4f, base[3]};
    const Vertex t1{x1, y1, z0, base[0] * 1.4f, base[1] * 1.4f, base[2] * 1.4f, base[3]};
    const Vertex t2{x1, y1, z1, base[0] * 1.4f, base[1] * 1.4f, base[2] * 1.4f, base[3]};
    const Vertex t3{x0, y1, z1, base[0] * 1.4f, base[1] * 1.4f, base[2] * 1.4f, base[3]};
    v.push_back(t0);
    v.push_back(t1);
    v.push_back(t2);
    v.push_back(t0);
    v.push_back(t2);
    v.push_back(t3);
}

// A flat 2D quad in canvas pixels (y down) used for UI chrome.
void PushCanvasQuad(std::vector<Vertex> &v, const RectF &r, float canvas_h, const float c[4]) {
    const float y0 = canvas_h - r.bottom();
    const float y1 = canvas_h - r.y;
    PushQuad(v, r.x, y0, r.right(), y1, 0.0f, c);
}

void ColorForId(const std::string &id, float out[4]) {
    uint32_t h = 2166136261u;
    for (char c : id) h = (h ^ static_cast<uint8_t>(c)) * 16777619u;
    out[0] = 0.25f + ((h >> 0) & 0xFF) / 512.0f;
    out[1] = 0.25f + ((h >> 8) & 0xFF) / 512.0f;
    out[2] = 0.25f + ((h >> 16) & 0xFF) / 512.0f;
    out[3] = 0.62f;
}

}  // namespace

class Renderer::Impl {
public:
    EGLDisplay display = EGL_NO_DISPLAY;
    EGLContext context = EGL_NO_CONTEXT;
    EGLConfig config = nullptr;
    EGLSurface primary_surface = EGL_NO_SURFACE;
    EGLSurface secondary_surface = EGL_NO_SURFACE;
    EGLSurface pbuffer = EGL_NO_SURFACE;
    int primary_w = 0, primary_h = 0;
    int secondary_w = 0, secondary_h = 0;

    GLuint program = 0;
    GLuint vao = 0, vbo = 0;
    GLuint scene_fbo = 0, scene_tex = 0, scene_depth = 0;
    int scene_w = 0, scene_h = 0;
    int presented = 0;
    std::string config_summary = "none";
    bool present_error_logged = false;

    DualLayout layout;
    ScreenMode mode = ScreenMode::Expanded;
    LayoutEngine layout_engine;
    std::string error;

    bool Init(std::string *err);
    bool MakeCurrent(EGLSurface surface, int w, int h);
    void DestroySurface(EGLSurface *s);
    bool EnsureSceneTarget(int w, int h);
    void DrawGeometry(const std::vector<Vertex> &verts, const Mat4 &mvp);
    bool PresentFromFbo(int fbo, int fbo_w, int fbo_h);
    void RenderUiOverlay(const LayoutInput &input, ScreenMode mode, float ui_scale,
                         std::vector<Vertex> *verts);
    void Shutdown();
};

bool Renderer::Impl::Init(std::string *err) {
    display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (display == EGL_NO_DISPLAY || !eglInitialize(display, nullptr, nullptr)) {
        *err = "EGL is not available on this device";
        return false;
    }
    EGLint egl_major = 0, egl_minor = 0;
    eglInitialize(display, &egl_major, &egl_minor);
    if (!eglBindAPI(EGL_OPENGL_ES_API)) {
        *err = "cannot bind the OpenGL ES API";
        return false;
    }

    // Alpha-less configurations are tried first: a SurfaceView is opaque by
    // default and an RGBA8888 config on an opaque window is a classic cause of
    // a black panel on some drivers.
    struct Candidate {
        EGLint alpha;
        EGLint depth;
        const char *name;
    };
    const Candidate candidates[] = {
        {0, 16, "RGB888 + D16"},
        {8, 16, "RGBA8888 + D16"},
        {0, 0, "RGB888 no depth"},
        {8, 0, "RGBA8888 no depth"},
    };
    EGLint num = 0;
    bool have_config = false;
    for (const Candidate &c : candidates) {
        const EGLint attribs[] = {EGL_SURFACE_TYPE,
                                  EGL_WINDOW_BIT | EGL_PBUFFER_BIT,
                                  EGL_RENDERABLE_TYPE,
                                  EGL_OPENGL_ES3_BIT,
                                  EGL_RED_SIZE,
                                  8,
                                  EGL_GREEN_SIZE,
                                  8,
                                  EGL_BLUE_SIZE,
                                  8,
                                  EGL_ALPHA_SIZE,
                                  c.alpha,
                                  EGL_DEPTH_SIZE,
                                  c.depth,
                                  EGL_NONE};
        EGLConfig picked = nullptr;
        num = 0;
        if (eglChooseConfig(display, attribs, &picked, 1, &num) && num > 0) {
            config = picked;
            config_summary = c.name;
            have_config = true;
            break;
        }
    }
    if (!have_config) {
        *err = "no EGL config supports OpenGL ES 3 (eglGetError 0x" +
               std::to_string(static_cast<unsigned>(eglGetError())) + ")";
        return false;
    }
    HGLOG("EGL %d.%d, config %s", static_cast<int>(egl_major), static_cast<int>(egl_minor),
          config_summary.c_str());
    const EGLint ctx_attribs[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    context = eglCreateContext(display, config, EGL_NO_CONTEXT, ctx_attribs);
    if (context == EGL_NO_CONTEXT) {
        *err = "cannot create an OpenGL ES 3 context (0x" +
               std::to_string(static_cast<unsigned>(eglGetError())) + ")";
        return false;
    }
    const EGLint pb_attribs[] = {EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE};
    pbuffer = eglCreatePbufferSurface(display, config, pb_attribs);
    if (pbuffer == EGL_NO_SURFACE || !eglMakeCurrent(display, pbuffer, pbuffer, context)) {
        *err = "cannot make the GL context current (0x" +
               std::to_string(static_cast<unsigned>(eglGetError())) + ")";
        return false;
    }
    program = BuildProgram();
    if (program == 0) {
        *err = "cannot build the GL program";
        return false;
    }
    HGLOG("GL renderer: %s", reinterpret_cast<const char *>(glGetString(GL_RENDERER)));
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glGenFramebuffers(1, &scene_fbo);
    glGenTextures(1, &scene_tex);
    glGenRenderbuffers(1, &scene_depth);
    return true;
}

bool Renderer::Impl::MakeCurrent(EGLSurface surface, int w, int h) {
    if (surface == EGL_NO_SURFACE) return false;
    if (!eglMakeCurrent(display, surface, surface, context)) return false;
    glViewport(0, 0, w, h);
    return true;
}

void Renderer::Impl::DestroySurface(EGLSurface *s) {
    if (*s != EGL_NO_SURFACE) {
        if (display != EGL_NO_DISPLAY) {
            eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
            eglDestroySurface(display, *s);
        }
        *s = EGL_NO_SURFACE;
    }
}

bool Renderer::Impl::EnsureSceneTarget(int w, int h) {
    if (w <= 0 || h <= 0) return false;
    if (w == scene_w && h == scene_h && scene_fbo != 0) return true;
    glBindTexture(GL_TEXTURE_2D, scene_tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glBindRenderbuffer(GL_RENDERBUFFER, scene_depth);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, w, h);

    glBindFramebuffer(GL_FRAMEBUFFER, scene_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, scene_tex, 0);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, scene_depth);
    const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (status != GL_FRAMEBUFFER_COMPLETE) {
        std::fprintf(stderr, "hgport: scene framebuffer incomplete (0x%x)\n", status);
        scene_w = scene_h = 0;
        return false;
    }
    scene_w = w;
    scene_h = h;
    return true;
}

void Renderer::Impl::DrawGeometry(const std::vector<Vertex> &verts, const Mat4 &mvp) {
    if (verts.empty()) return;
    glUseProgram(program);
    glUniformMatrix4fv(glGetUniformLocation(program, "u_mvp"), 1, GL_FALSE, mvp.m);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(verts.size() * sizeof(Vertex)),
                 verts.data(), GL_STREAM_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                          reinterpret_cast<void *>(sizeof(float) * 3));
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(verts.size()));
}

void Renderer::Impl::RenderUiOverlay(const LayoutInput &input, ScreenMode mode, float ui_scale,
                                     std::vector<Vertex> *verts) {
    if (layout_engine.size() == 0) {
        const char *text = mode == ScreenMode::Expanded ? LayoutEngine::DefaultExpandedLayout()
                                                        : LayoutEngine::DefaultClassicLayout();
        std::string err;
        layout_engine.Parse(text, &err);
    }
    // Presentation proof: colour bars and a border. Seeing these means the
    // EGL panels and the compositor are alive even before any engine exists.
    const float bar_h = 10.0f;
    for (int i = 0; i < 8; ++i) {
        const float c[4] = {(i & 1) ? 0.95f : 0.12f, (i & 2) ? 0.90f : 0.16f,
                            (i & 4) ? 0.95f : 0.22f, 1.0f};
        PushCanvasQuad(*verts,
                       RectF{input.combined.w * i / 8.0f, 0.0f, input.combined.w / 8.0f, bar_h},
                       input.combined.h, c);
    }
    const float edge[4] = {0.95f, 0.85f, 0.35f, 1.0f};
    const float border = 2.0f;
    PushCanvasQuad(*verts, RectF{0.0f, 0.0f, input.combined.w, border}, input.combined.h, edge);
    PushCanvasQuad(*verts,
                   RectF{0.0f, input.combined.h - border, input.combined.w, border},
                   input.combined.h, edge);
    PushCanvasQuad(*verts, RectF{0.0f, 0.0f, border, input.combined.h}, input.combined.h, edge);
    PushCanvasQuad(*verts,
                   RectF{input.combined.w - border, 0.0f, border, input.combined.h},
                   input.combined.h, edge);

    const std::vector<SolvedNode> solved = layout_engine.Solve(input);
    for (const SolvedNode &s : solved) {
        float color[4];
        ColorForId(s.node->id, color);
        PushCanvasQuad(*verts, s.rect, input.combined.h, color);
    }
}

bool Renderer::Impl::PresentFromFbo(int fbo, int fbo_w, int fbo_h) {
    if (fbo_w <= 0 || fbo_h <= 0) return false;
    glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
    bool any = false;
    auto blit = [&](EGLSurface surface, int w, int h, const RectF &slice, const RectF &dst) {
        if (surface == EGL_NO_SURFACE || w <= 0 || h <= 0 || dst.empty()) return;
        if (!MakeCurrent(surface, w, h)) {
            if (!present_error_logged) {
                HGWARN("eglMakeCurrent failed (0x%x)", static_cast<unsigned>(eglGetError()));
                present_error_logged = true;
            }
            return;
        }
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
        glClearColor(0.04f, 0.04f, 0.06f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        const int sx0 = static_cast<int>(slice.x * fbo_w);
        const int sy0 = static_cast<int>(slice.y * fbo_h);
        const int sx1 = static_cast<int>((slice.x + slice.w) * fbo_w);
        const int sy1 = static_cast<int>((slice.y + slice.h) * fbo_h);
        // Destination is specified in top-left panel coordinates; GL uses
        // bottom-left, and SurfaceView panels are presented unrotated.
        const int dx0 = static_cast<int>(dst.x);
        const int dx1 = static_cast<int>(dst.right());
        const int dy0 = h - static_cast<int>(dst.bottom());
        const int dy1 = h - static_cast<int>(dst.y);
        glBlitFramebuffer(sx0, sy0, sx1, sy1, dx0, dy0, dx1, dy1, GL_COLOR_BUFFER_BIT,
                          GL_NEAREST);
        const GLenum gl_err = glGetError();
        if (gl_err != GL_NO_ERROR && !present_error_logged) {
            HGWARN("glBlitFramebuffer failed (0x%x)", gl_err);
            present_error_logged = true;
        }
        if (eglSwapBuffers(display, surface)) {
            any = true;
        } else if (!present_error_logged) {
            HGWARN("eglSwapBuffers failed (0x%x)", static_cast<unsigned>(eglGetError()));
            present_error_logged = true;
        }
    };

    if (mode == ScreenMode::ClassicDs || layout.classic) {
        // Top screen is the upper half of the 256x384 canvas.
        blit(primary_surface, primary_w, primary_h,
             RectF{0.0f, 0.5f, 1.0f, 0.5f}, layout.primary_dst);
        blit(secondary_surface, secondary_w, secondary_h,
             RectF{0.0f, 0.0f, 1.0f, 0.5f}, layout.secondary_dst);
    } else {
        blit(primary_surface, primary_w, primary_h, layout.primary_slice, layout.primary_dst);
        blit(secondary_surface, secondary_w, secondary_h, layout.secondary_slice,
             layout.secondary_dst);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (any) ++presented;
    return any;
}

void Renderer::Impl::Shutdown() {
    if (display != EGL_NO_DISPLAY) {
        eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        DestroySurface(&primary_surface);
        DestroySurface(&secondary_surface);
        DestroySurface(&pbuffer);
        if (program) glDeleteProgram(program);
        if (vbo) glDeleteBuffers(1, &vbo);
        if (vao) glDeleteVertexArrays(1, &vao);
        if (scene_fbo) glDeleteFramebuffers(1, &scene_fbo);
        if (scene_tex) glDeleteTextures(1, &scene_tex);
        if (scene_depth) glDeleteRenderbuffers(1, &scene_depth);
        program = vbo = vao = scene_fbo = scene_tex = scene_depth = 0;
        eglDestroyContext(display, context);
        eglTerminate(display);
        display = EGL_NO_DISPLAY;
        context = EGL_NO_CONTEXT;
    }
}

Renderer::Renderer() : impl_(new Impl()) {}

Renderer::~Renderer() {
    if (impl_) impl_->Shutdown();
}

Renderer *Renderer::Create(std::string *error) {
    Renderer *r = new Renderer();
    if (!r->impl_->Init(&r->error_)) {
        if (error) *error = r->error_;
        delete r;
        return nullptr;
    }
    return r;
}

bool Renderer::AttachPanel(bool primary, ANativeWindow *window, int width, int height,
                           std::string *error) {
    if (window == nullptr) {
        if (error) *error = "no native window";
        return false;
    }
    Impl &d = *impl_;
    d.DestroySurface(primary ? &d.primary_surface : &d.secondary_surface);
    if (width <= 0 || height <= 0) {
        width = ANativeWindow_getWidth(window);
        height = ANativeWindow_getHeight(window);
    }
    if (width <= 0 || height <= 0) {
        if (error) *error = "panel has no size";
        return false;
    }
    const EGLSurface surface = eglCreateWindowSurface(d.display, d.config, window, nullptr);
    if (surface == EGL_NO_SURFACE) {
        d.error = "cannot create an EGL window surface";
        if (error) *error = d.error;
        return false;
    }
    if (primary) {
        d.primary_surface = surface;
        d.primary_w = width;
        d.primary_h = height;
    } else {
        d.secondary_surface = surface;
        d.secondary_w = width;
        d.secondary_h = height;
    }
    // The window owns its buffers; never keep a reference past surfaceDestroyed.
    return true;
}

void Renderer::DetachPanel(bool primary) {
    Impl &d = *impl_;
    d.DestroySurface(primary ? &d.primary_surface : &d.secondary_surface);
    if (primary) {
        d.primary_w = d.primary_h = 0;
    } else {
        d.secondary_w = d.secondary_h = 0;
    }
}

bool Renderer::HasPanel(bool primary) const {
    return primary ? impl_->primary_surface != EGL_NO_SURFACE
                   : impl_->secondary_surface != EGL_NO_SURFACE;
}

void Renderer::GetPanelSize(bool primary, int *width, int *height) const {
    if (width) *width = primary ? impl_->primary_w : impl_->secondary_w;
    if (height) *height = primary ? impl_->primary_h : impl_->secondary_h;
}

void Renderer::SetPresentation(const DualLayout &layout, ScreenMode mode) {
    impl_->layout = layout;
    impl_->mode = mode;
}

void Renderer::SetLayoutText(const std::string &override_text) {
    LayoutEngine engine;
    std::string err;
    const char *base = impl_->mode == ScreenMode::Expanded ? LayoutEngine::DefaultExpandedLayout()
                                                          : LayoutEngine::DefaultClassicLayout();
    if (!engine.Parse(base, &err)) {
        impl_->error = err;
        return;
    }
    if (!override_text.empty()) engine.Merge(override_text, true, &err);
    impl_->layout_engine = std::move(engine);
}

SceneStats Renderer::RenderBringUpScene(double time_seconds, const LayoutInput &layout_input,
                                        ScreenMode mode, const CameraLens &lens,
                                        bool integer_scale) {
    SceneStats stats;
    Impl &d = *impl_;
    if (mode != d.mode) {
        d.mode = mode;
        SetLayoutText("");
    }
    // Scene target: 4x the logical canvas height so text-free chrome and edges
    // stay crisp; the compositor uses GL_NEAREST for the final blit.
    const double aspect = ExpandedAspect(d.layout);
    const bool classic = mode == ScreenMode::ClassicDs || d.layout.classic;
    int fbo_w = 0;
    int fbo_h = 0;
    if (classic) {
        // Two stacked 256x192 screens: 2:3, i.e. 768x1152 at 3x.
        fbo_w = kDsScreenWidth * 3;
        fbo_h = kDsCanvasHeight * 3;
    } else {
        fbo_h = 768;
        fbo_w = static_cast<int>(std::lround(aspect * fbo_h));
    }
    fbo_w = std::max(256, std::min(fbo_w, 4096));
    if (!d.EnsureSceneTarget(fbo_w, fbo_h)) {
        d.error = "cannot allocate the scene target";
        // Still prove that the panels accept frames: a solid colour on both
        // surfaces is better than a black screen with no diagnosis.
        PresentSolidColour(0xFF00FFFFu);
        return stats;
    }

    // ---- 3D scenery -------------------------------------------------------
    std::vector<Vertex> scene;
    const int grid = 24;
    const float cell = 80.0f;
    const double yaw = 0.35 + time_seconds * 0.06;
    const float eye[3] = {static_cast<float>(std::sin(yaw) * 520.0), 170.0f,
                          static_cast<float>(std::cos(yaw) * 520.0)};
    const float target[3] = {0.0f, 20.0f, 0.0f};
    const float up[3] = {0.0f, 1.0f, 0.0f};
    const Mat4 view = LookAtMatrix(eye, target, up);
    CameraLens effective = lens;
    effective.aspect = mode == ScreenMode::ClassicDs ? ClassicAspect() : aspect;
    const Mat4 proj = PerspectiveMatrix(effective);
    const Mat4 vp = Multiply(proj, view);
    Frustum frustum;
    frustum.FromViewProjection(vp);

    for (int gz = -grid; gz <= grid; ++gz) {
        for (int gx = -grid; gx <= grid; ++gx) {
            const float x = gx * cell;
            const float z = gz * cell;
            const uint32_t hsh = (static_cast<uint32_t>(gx + 128) * 73856093u) ^
                                 (static_cast<uint32_t>(gz + 128) * 19349663u);
            const float height = 20.0f + static_cast<float>(hsh % 130u);
            const float size = 16.0f;
            const float mn[3] = {x - size, 0.0f, z - size};
            const float mx[3] = {x + size, height, z + size};
            ++stats.total_objects;
            if (!frustum.TestAabb(mn, mx)) continue;
            ++stats.visible_objects;
            const float color[4] = {0.18f + (hsh % 37) / 120.0f, 0.35f + (hsh % 53) / 160.0f,
                                    0.22f + (hsh % 29) / 110.0f, 1.0f};
            PushBox(scene, x, z, size, height, color);
        }
    }
    // Ground plane (XZ, y = 0).
    {
        const float ground[4] = {0.09f, 0.10f, 0.12f, 1.0f};
        const float extent = grid * cell;
        const Vertex a{-extent, 0.0f, -extent, ground[0], ground[1], ground[2], ground[3]};
        const Vertex b{extent, 0.0f, -extent, ground[0], ground[1], ground[2], ground[3]};
        const Vertex c{extent, 0.0f, extent, ground[0], ground[1], ground[2], ground[3]};
        const Vertex e{-extent, 0.0f, extent, ground[0], ground[1], ground[2], ground[3]};
        scene.push_back(a);
        scene.push_back(b);
        scene.push_back(c);
        scene.push_back(a);
        scene.push_back(c);
        scene.push_back(e);
    }

    glBindFramebuffer(GL_FRAMEBUFFER, d.scene_fbo);
    glViewport(0, 0, fbo_w, fbo_h);
    // Bright enough to be unmistakable on an OLED panel: a black screen must
    // mean "nothing presented", never "the bring-up scene is too dark".
    glClearColor(0.12f, 0.20f, 0.34f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    if (classic) {
        // The original top screen only; the lower panel is UI in this mode.
        glViewport(0, fbo_h / 2, fbo_w, fbo_h / 2);
    }
    d.DrawGeometry(scene, vp);

    // ---- 2D UI overlay in DS canvas units --------------------------------
    // The scene quad geometry is in world space, so the overlay needs its own
    // ortho projection in canvas pixels (origin bottom-left after flip).
    const float canvas_h = classic ? kDsCanvasHeight : 192.0f;
    const float canvas_w = classic ? 256.0f : static_cast<float>(d.layout.canvas.w);
    LayoutInput ui_input = layout_input;
    if (classic) {
        ui_input.primary = RectF{0.0f, 0.0f, 256.0f, 192.0f};
        ui_input.secondary = RectF{0.0f, 192.0f, 256.0f, 192.0f};
        ui_input.combined = RectF{0.0f, 0.0f, 256.0f, 384.0f};
    } else {
        const float primary_w = d.layout.primary_slice.w * d.layout.canvas.w;
        ui_input.primary = RectF{0.0f, 0.0f, primary_w, 192.0f};
        ui_input.secondary = RectF{d.layout.secondary_slice.x * d.layout.canvas.w, 0.0f,
                                   d.layout.secondary_slice.w * d.layout.canvas.w, 192.0f};
        ui_input.combined = d.layout.canvas;
    }
    std::vector<Vertex> overlay;
    d.RenderUiOverlay(ui_input, mode, layout_input.ui_scale, &overlay);
    const Mat4 ortho = OrthoMatrix(canvas_h, 0.0, 0.0, canvas_w, -1.0, 1.0);
    glViewport(0, 0, fbo_w, fbo_h);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    d.DrawGeometry(overlay, ortho);
    glDisable(GL_BLEND);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    stats.aspect = effective.aspect;
    stats.fovy_deg = effective.fovy_rad * 180.0 / kPi;
    stats.fovx_deg = effective.HorizontalFov() * 180.0 / kPi;
    (void)integer_scale;

    if (!d.PresentFromFbo(d.scene_fbo, fbo_w, fbo_h)) {
        PresentSolidColour(0xFFFF00FFu);
    }
    return stats;
}

void Renderer::PresentSolidColour(unsigned int rgba) {
    Impl &d = *impl_;
    if (d.display == EGL_NO_DISPLAY) return;
    const float r = ((rgba >> 24) & 0xFF) / 255.0f;
    const float g = ((rgba >> 16) & 0xFF) / 255.0f;
    const float b = ((rgba >> 8) & 0xFF) / 255.0f;
    auto paint = [&](EGLSurface surface, int w, int h) {
        if (surface == EGL_NO_SURFACE || w <= 0 || h <= 0) return;
        if (!d.MakeCurrent(surface, w, h)) {
            HGWARN("present-solid: eglMakeCurrent failed (0x%x)",
                   static_cast<unsigned>(eglGetError()));
            return;
        }
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glClearColor(r, g, b, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        eglSwapBuffers(d.display, surface);
    };
    paint(d.primary_surface, d.primary_w, d.primary_h);
    paint(d.secondary_surface, d.secondary_w, d.secondary_h);
}

int Renderer::PresentedFrames() const { return impl_->presented; }

std::string Renderer::LastError() const {
    if (impl_ && !impl_->error.empty()) return impl_->error;
    return error_;
}

std::string Renderer::ConfigSummary() const {
    return impl_->config_summary + (impl_->error.empty() ? "" : (" / " + impl_->error));
}

void Renderer::PresentTexture(unsigned int texture, int canvas_width, int canvas_height,
                              ScreenMode mode) {
    Impl &d = *impl_;
    (void)mode;
    if (texture == 0 || canvas_width <= 0 || canvas_height <= 0) return;
    // Present an engine-owned colour texture through a dedicated read target so
    // the diagnostic scene target is never disturbed.
    GLuint fbo = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (status == GL_FRAMEBUFFER_COMPLETE) {
        d.PresentFromFbo(static_cast<int>(fbo), canvas_width, canvas_height);
    }
    glDeleteFramebuffers(1, &fbo);
}

}  // namespace hgport
