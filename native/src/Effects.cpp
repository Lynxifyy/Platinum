#include "Effects.hpp"

#include "PlatinumCore.hpp"

#include <android/log.h>
#include <dlfcn.h>

#include <atomic>
#include <cmath>
#include <cstring>

#define ELOG(...) __android_log_print(ANDROID_LOG_INFO, "Platinum", __VA_ARGS__)

namespace platinum::effects {
namespace {

using GlEnum = unsigned int;
using GlInt = int;
using GlUint = unsigned int;
using GlSizei = int;
using GlBoolean = unsigned char;
using GlFloat = float;

constexpr GlEnum kTexture2D = 0x0DE1;
constexpr GlEnum kTexture0 = 0x84C0;
constexpr GlEnum kRgba = 0x1908;
constexpr GlEnum kUnsignedByte = 0x1401;
constexpr GlInt kRgba8 = 0x8058;
constexpr GlEnum kTexMinFilter = 0x2801;
constexpr GlEnum kTexMagFilter = 0x2800;
constexpr GlEnum kTexWrapS = 0x2802;
constexpr GlEnum kTexWrapT = 0x2803;
constexpr GlEnum kLinear = 0x2601;
constexpr GlEnum kClampToEdge = 0x812F;
constexpr GlEnum kFramebuffer = 0x8D40;
constexpr GlEnum kReadFramebuffer = 0x8CA8;
constexpr GlEnum kDrawFramebuffer = 0x8CA9;
constexpr GlEnum kColorAttachment0 = 0x8CE0;
constexpr GlEnum kColorBufferBit = 0x4000;
constexpr GlEnum kBlend = 0x0BE2;
constexpr GlEnum kDepthTest = 0x0B71;
constexpr GlEnum kScissorTest = 0x0C11;
constexpr GlEnum kCullFace = 0x0B44;
constexpr GlEnum kCurrentProgram = 0x8B8D;
constexpr GlEnum kVertexArrayBinding = 0x85B5;
constexpr GlEnum kActiveTexture = 0x84E0;
constexpr GlEnum kTextureBinding2D = 0x8069;
constexpr GlEnum kViewport = 0x0BA2;
constexpr GlEnum kDepthWriteMask = 0x0B72;
constexpr GlEnum kColorWriteMask = 0x0C23;
constexpr GlEnum kReadFramebufferBinding = 0x8CAA;
constexpr GlEnum kDrawFramebufferBinding = 0x8CA6;
constexpr GlEnum kTriangles = 0x0004;
constexpr GlEnum kFragmentShader = 0x8B30;
constexpr GlEnum kVertexShader = 0x8B31;
constexpr GlEnum kCompileStatus = 0x8B81;
constexpr GlEnum kLinkStatus = 0x8B82;

struct Gl {
  void (*GetIntegerv)(GlEnum, GlInt*) = nullptr;
  void (*GetBooleanv)(GlEnum, GlBoolean*) = nullptr;
  GlBoolean (*IsEnabled)(GlEnum) = nullptr;
  void (*Enable)(GlEnum) = nullptr;
  void (*Disable)(GlEnum) = nullptr;
  void (*Viewport)(GlInt, GlInt, GlSizei, GlSizei) = nullptr;
  void (*BlendFunc)(GlEnum, GlEnum) = nullptr;
  void (*DepthMask)(GlBoolean) = nullptr;
  void (*ColorMask)(GlBoolean, GlBoolean, GlBoolean, GlBoolean) = nullptr;
  GlUint (*CreateShader)(GlEnum) = nullptr;
  void (*ShaderSource)(GlUint, GlSizei, const char* const*, const GlInt*) = nullptr;
  void (*CompileShader)(GlUint) = nullptr;
  void (*GetShaderiv)(GlUint, GlEnum, GlInt*) = nullptr;
  void (*GetShaderInfoLog)(GlUint, GlSizei, GlSizei*, char*) = nullptr;
  GlUint (*CreateProgram)() = nullptr;
  void (*AttachShader)(GlUint, GlUint) = nullptr;
  void (*LinkProgram)(GlUint) = nullptr;
  void (*GetProgramiv)(GlUint, GlEnum, GlInt*) = nullptr;
  void (*GetProgramInfoLog)(GlUint, GlSizei, GlSizei*, char*) = nullptr;
  void (*UseProgram)(GlUint) = nullptr;
  void (*DeleteShader)(GlUint) = nullptr;
  GlInt (*GetUniformLocation)(GlUint, const char*) = nullptr;
  void (*BindVertexArray)(GlUint) = nullptr;
  void (*Uniform1f)(GlInt, GlFloat) = nullptr;
  void (*Uniform1i)(GlInt, GlInt) = nullptr;
  void (*Uniform2f)(GlInt, GlFloat, GlFloat) = nullptr;
  void (*Uniform3f)(GlInt, GlFloat, GlFloat, GlFloat) = nullptr;
  void (*GenTextures)(GlSizei, GlUint*) = nullptr;
  void (*DeleteTextures)(GlSizei, const GlUint*) = nullptr;
  void (*BindTexture)(GlEnum, GlUint) = nullptr;
  void (*TexParameteri)(GlEnum, GlEnum, GlInt) = nullptr;
  void (*ActiveTexture)(GlEnum) = nullptr;
  void (*GenFramebuffers)(GlSizei, GlUint*) = nullptr;
  void (*DeleteFramebuffers)(GlSizei, const GlUint*) = nullptr;
  void (*BindFramebuffer)(GlEnum, GlUint) = nullptr;
  void (*FramebufferTexture2D)(GlEnum, GlEnum, GlEnum, GlUint, GlInt) = nullptr;
  void (*TexImage2D)(GlEnum, GlInt, GlInt, GlSizei, GlSizei, GlInt, GlEnum, GlEnum, const void*) = nullptr;
  void (*BlitFramebuffer)(GlInt, GlInt, GlInt, GlInt, GlInt, GlInt, GlInt, GlInt, GlEnum, GlEnum) = nullptr;
  void (*DrawArrays)(GlEnum, GlInt, GlSizei) = nullptr;
  bool ready = false;
};

Gl g_gl;
std::atomic<int> g_state{0};  // 0 unresolved, 1 ready, 2 failed
GlUint g_program = 0;
GlUint g_texture = 0;
GlUint g_fbo = 0;
int g_tex_w = 0;
int g_tex_h = 0;

struct Uniforms {
  GlInt tex = -1;
  GlInt texel = -1;
  GlInt saturation = -1;
  GlInt contrast = -1;
  GlInt brightness = -1;
  GlInt gamma = -1;
  GlInt sharpen = -1;
  GlInt vignette = -1;
  GlInt grain = -1;
  GlInt scanlines = -1;
  GlInt chroma = -1;
  GlInt grayscale = -1;
  GlInt night = -1;
  GlInt invert = -1;
  GlInt sepia = -1;
  GlInt hue = -1;
  GlInt posterize = -1;
  GlInt colorblind = -1;
  GlInt letterbox = -1;
  GlInt time = -1;
};
Uniforms g_u;

const char* kVertex = R"(#version 300 es
out vec2 vUv;
void main() {
  vec2 p = vec2(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0);
  vUv = (p + 1.0) * 0.5;
  gl_Position = vec4(p, 0.0, 1.0);
}
)";

const char* kFragment = R"(#version 300 es
precision highp float;
uniform sampler2D uTex;
uniform vec2 uTexel;
uniform float uSaturation;
uniform float uContrast;
uniform float uBrightness;
uniform float uGamma;
uniform float uSharpen;
uniform float uVignette;
uniform float uGrain;
uniform float uScanlines;
uniform float uChroma;
uniform float uGrayscale;
uniform float uNight;
uniform float uInvert;
uniform float uSepia;
uniform float uHue;
uniform float uPosterize;
uniform vec3 uColorblind;
uniform float uLetterbox;
uniform float uTime;
in vec2 vUv;
out vec4 fragColor;

vec3 hueRotate(vec3 c, float a) {
  const vec3 k = vec3(0.57735);
  float ca = cos(a);
  return c * ca + cross(k, c) * sin(a) + k * dot(k, c) * (1.0 - ca);
}

void main() {
  vec2 uv = vUv;
  vec3 c;
  if (uChroma > 0.0001) {
    float d = uChroma * 0.003 * (0.35 + length(uv - 0.5));
    c.r = texture(uTex, uv + vec2(d, 0.0)).r;
    c.g = texture(uTex, uv).g;
    c.b = texture(uTex, uv - vec2(d, 0.0)).b;
  } else {
    c = texture(uTex, uv).rgb;
  }
  if (uSharpen > 0.0001) {
    vec3 n = texture(uTex, uv + vec2(uTexel.x, 0.0)).rgb +
             texture(uTex, uv - vec2(uTexel.x, 0.0)).rgb +
             texture(uTex, uv + vec2(0.0, uTexel.y)).rgb +
             texture(uTex, uv - vec2(0.0, uTexel.y)).rgb;
    c += uSharpen * (c - n * 0.25);
  }
  c *= uBrightness;
  c = (c - 0.5) * uContrast + 0.5;
  float luma = dot(c, vec3(0.299, 0.587, 0.114));
  c = mix(vec3(luma), c, uSaturation);
  if (uColorblind.x > 0.0001) {
    mat3 m = mat3(0.567, 0.433, 0.0, 0.558, 0.442, 0.0, 0.0, 0.242, 0.758);
    c = mix(c, m * c, uColorblind.x);
  }
  if (uColorblind.y > 0.0001) {
    mat3 m = mat3(0.625, 0.375, 0.0, 0.7, 0.3, 0.0, 0.0, 0.3, 0.7);
    c = mix(c, m * c, uColorblind.y);
  }
  if (uColorblind.z > 0.0001) {
    mat3 m = mat3(0.95, 0.05, 0.0, 0.0, 0.433, 0.567, 0.0, 0.475, 0.525);
    c = mix(c, m * c, uColorblind.z);
  }
  c = mix(c, vec3(luma), uGrayscale);
  if (uNight > 0.0001) {
    c = mix(c, vec3(luma * 0.45, luma * 1.15, luma * 0.55), uNight);
    c *= 1.0 + uNight * 0.5;
  }
  if (uSepia > 0.0001) {
    vec3 s = vec3(dot(c, vec3(0.393, 0.769, 0.189)),
                  dot(c, vec3(0.349, 0.686, 0.168)),
                  dot(c, vec3(0.272, 0.534, 0.131)));
    c = mix(c, s, uSepia);
  }
  if (uInvert > 0.5) c = 1.0 - c;
  if (abs(uHue) > 0.5) c = hueRotate(c, radians(uHue));
  if (uPosterize > 1.5) c = floor(c * uPosterize + 0.5) / uPosterize;
  c = pow(max(c, 0.0), vec3(uGamma));
  if (uVignette > 0.0001) {
    float v = smoothstep(0.95, 0.25, length(uv - 0.5));
    c *= mix(1.0, v, uVignette);
  }
  if (uGrain > 0.0001) {
    float n = fract(sin(dot(uv * vec2(1234.5, 6789.1) + uTime, vec2(12.9898, 78.233))) * 43758.5453);
    c += (n - 0.5) * uGrain;
  }
  if (uScanlines > 0.0001) {
    float s = 0.5 + 0.5 * sin(uv.y / max(uTexel.y, 0.0001) * 3.14159);
    c *= mix(1.0, s, uScanlines);
  }
  if (uLetterbox > 0.0001) {
    if (uv.y < uLetterbox || uv.y > 1.0 - uLetterbox) c = vec3(0.0);
  }
  fragColor = vec4(clamp(c, 0.0, 1.0), 1.0);
}
)";

template <typename T>
bool bind(void* handle, const char* name, T& target) {
  target = reinterpret_cast<T>(dlsym(handle, name));
  return target != nullptr;
}

bool resolve_gl() {
  int expected = 0;
  if (!g_state.compare_exchange_strong(expected, -1)) return g_state.load() == 1;
  void* handle = dlopen("libGLESv2.so", RTLD_NOW | RTLD_NOLOAD);
  if (handle == nullptr) handle = dlopen("libGLESv2.so", RTLD_NOW);
  if (handle == nullptr) {
    ELOG("effects: libGLESv2.so not available");
    g_state.store(2);
    return false;
  }
  bool ok = true;
  ok &= bind(handle, "glGetIntegerv", g_gl.GetIntegerv);
  ok &= bind(handle, "glGetBooleanv", g_gl.GetBooleanv);
  ok &= bind(handle, "glIsEnabled", g_gl.IsEnabled);
  ok &= bind(handle, "glEnable", g_gl.Enable);
  ok &= bind(handle, "glDisable", g_gl.Disable);
  ok &= bind(handle, "glViewport", g_gl.Viewport);
  ok &= bind(handle, "glBlendFunc", g_gl.BlendFunc);
  ok &= bind(handle, "glDepthMask", g_gl.DepthMask);
  ok &= bind(handle, "glColorMask", g_gl.ColorMask);
  ok &= bind(handle, "glCreateShader", g_gl.CreateShader);
  ok &= bind(handle, "glShaderSource", g_gl.ShaderSource);
  ok &= bind(handle, "glCompileShader", g_gl.CompileShader);
  ok &= bind(handle, "glGetShaderiv", g_gl.GetShaderiv);
  ok &= bind(handle, "glGetShaderInfoLog", g_gl.GetShaderInfoLog);
  ok &= bind(handle, "glCreateProgram", g_gl.CreateProgram);
  ok &= bind(handle, "glAttachShader", g_gl.AttachShader);
  ok &= bind(handle, "glLinkProgram", g_gl.LinkProgram);
  ok &= bind(handle, "glGetProgramiv", g_gl.GetProgramiv);
  ok &= bind(handle, "glGetProgramInfoLog", g_gl.GetProgramInfoLog);
  ok &= bind(handle, "glUseProgram", g_gl.UseProgram);
  ok &= bind(handle, "glDeleteShader", g_gl.DeleteShader);
  ok &= bind(handle, "glGetUniformLocation", g_gl.GetUniformLocation);
  ok &= bind(handle, "glBindVertexArray", g_gl.BindVertexArray);
  ok &= bind(handle, "glUniform1f", g_gl.Uniform1f);
  ok &= bind(handle, "glUniform1i", g_gl.Uniform1i);
  ok &= bind(handle, "glUniform2f", g_gl.Uniform2f);
  ok &= bind(handle, "glUniform3f", g_gl.Uniform3f);
  ok &= bind(handle, "glGenTextures", g_gl.GenTextures);
  ok &= bind(handle, "glDeleteTextures", g_gl.DeleteTextures);
  ok &= bind(handle, "glBindTexture", g_gl.BindTexture);
  ok &= bind(handle, "glTexParameteri", g_gl.TexParameteri);
  ok &= bind(handle, "glActiveTexture", g_gl.ActiveTexture);
  ok &= bind(handle, "glGenFramebuffers", g_gl.GenFramebuffers);
  ok &= bind(handle, "glDeleteFramebuffers", g_gl.DeleteFramebuffers);
  ok &= bind(handle, "glBindFramebuffer", g_gl.BindFramebuffer);
  ok &= bind(handle, "glFramebufferTexture2D", g_gl.FramebufferTexture2D);
  ok &= bind(handle, "glTexImage2D", g_gl.TexImage2D);
  ok &= bind(handle, "glBlitFramebuffer", g_gl.BlitFramebuffer);
  ok &= bind(handle, "glDrawArrays", g_gl.DrawArrays);
  if (!ok) {
    ELOG("effects: a required GL entry point is missing");
    g_state.store(2);
    return false;
  }
  g_gl.ready = true;
  g_state.store(1);
  return true;
}

GlUint compile(GlEnum type, const char* source) {
  const GlUint shader = g_gl.CreateShader(type);
  g_gl.ShaderSource(shader, 1, &source, nullptr);
  g_gl.CompileShader(shader);
  GlInt status = 0;
  g_gl.GetShaderiv(shader, kCompileStatus, &status);
  if (status == 0) {
    char log[512] = {};
    g_gl.GetShaderInfoLog(shader, sizeof(log), nullptr, log);
    ELOG("effects: shader compile failed: %s", log);
    g_gl.DeleteShader(shader);
    return 0;
  }
  return shader;
}

bool build_program() {
  if (g_program != 0) return true;
  const GlUint vs = compile(kVertexShader, kVertex);
  if (vs == 0) return false;
  const GlUint fs = compile(kFragmentShader, kFragment);
  if (fs == 0) {
    g_gl.DeleteShader(vs);
    return false;
  }
  const GlUint program = g_gl.CreateProgram();
  g_gl.AttachShader(program, vs);
  g_gl.AttachShader(program, fs);
  g_gl.LinkProgram(program);
  g_gl.DeleteShader(vs);
  g_gl.DeleteShader(fs);
  GlInt status = 0;
  g_gl.GetProgramiv(program, kLinkStatus, &status);
  if (status == 0) {
    char log[512] = {};
    g_gl.GetProgramInfoLog(program, sizeof(log), nullptr, log);
    ELOG("effects: program link failed: %s", log);
    return false;
  }
  g_program = program;
  g_u.tex = g_gl.GetUniformLocation(program, "uTex");
  g_u.texel = g_gl.GetUniformLocation(program, "uTexel");
  g_u.saturation = g_gl.GetUniformLocation(program, "uSaturation");
  g_u.contrast = g_gl.GetUniformLocation(program, "uContrast");
  g_u.brightness = g_gl.GetUniformLocation(program, "uBrightness");
  g_u.gamma = g_gl.GetUniformLocation(program, "uGamma");
  g_u.sharpen = g_gl.GetUniformLocation(program, "uSharpen");
  g_u.vignette = g_gl.GetUniformLocation(program, "uVignette");
  g_u.grain = g_gl.GetUniformLocation(program, "uGrain");
  g_u.scanlines = g_gl.GetUniformLocation(program, "uScanlines");
  g_u.chroma = g_gl.GetUniformLocation(program, "uChroma");
  g_u.grayscale = g_gl.GetUniformLocation(program, "uGrayscale");
  g_u.night = g_gl.GetUniformLocation(program, "uNight");
  g_u.invert = g_gl.GetUniformLocation(program, "uInvert");
  g_u.sepia = g_gl.GetUniformLocation(program, "uSepia");
  g_u.hue = g_gl.GetUniformLocation(program, "uHue");
  g_u.posterize = g_gl.GetUniformLocation(program, "uPosterize");
  g_u.colorblind = g_gl.GetUniformLocation(program, "uColorblind");
  g_u.letterbox = g_gl.GetUniformLocation(program, "uLetterbox");
  g_u.time = g_gl.GetUniformLocation(program, "uTime");
  return true;
}

bool ensure_target(int width, int height) {
  if (g_texture != 0 && g_tex_w == width && g_tex_h == height) return true;
  if (g_texture != 0) {
    g_gl.DeleteTextures(1, &g_texture);
    g_texture = 0;
  }
  if (g_fbo != 0) {
    g_gl.DeleteFramebuffers(1, &g_fbo);
    g_fbo = 0;
  }
  g_gl.GenTextures(1, &g_texture);
  g_gl.BindTexture(kTexture2D, g_texture);
  g_gl.TexParameteri(kTexture2D, kTexMinFilter, kLinear);
  g_gl.TexParameteri(kTexture2D, kTexMagFilter, kLinear);
  g_gl.TexParameteri(kTexture2D, kTexWrapS, kClampToEdge);
  g_gl.TexParameteri(kTexture2D, kTexWrapT, kClampToEdge);
  // The blit target needs real storage; an FBO attached to a texture with no levels is incomplete.
  g_gl.TexImage2D(kTexture2D, 0, kRgba8, width, height, 0, kRgba, kUnsignedByte, nullptr);
  g_gl.GenFramebuffers(1, &g_fbo);
  g_gl.BindFramebuffer(kDrawFramebuffer, g_fbo);
  g_gl.FramebufferTexture2D(kDrawFramebuffer, kColorAttachment0, kTexture2D, g_texture, 0);
  g_tex_w = width;
  g_tex_h = height;
  return true;
}

struct Grade {
  float saturation = 1.0f;
  float contrast = 1.0f;
  float brightness = 1.0f;
  float gamma = 1.0f;
  float sharpen = 0.0f;
  float vignette = 0.0f;
  float grain = 0.0f;
  float scanlines = 0.0f;
  float chroma = 0.0f;
  float grayscale = 0.0f;
  float night = 0.0f;
  float invert = 0.0f;
  float sepia = 0.0f;
  float hue = 0.0f;
  float posterize = 0.0f;
  float cb_protan = 0.0f;
  float cb_deutan = 0.0f;
  float cb_tritan = 0.0f;
  float letterbox = 0.0f;
  bool neutral() const {
    return saturation == 1.0f && contrast == 1.0f && brightness == 1.0f && gamma == 1.0f &&
           sharpen == 0.0f && vignette == 0.0f && grain == 0.0f && scanlines == 0.0f &&
           chroma == 0.0f && grayscale == 0.0f && night == 0.0f && invert == 0.0f &&
           sepia == 0.0f && hue == 0.0f && posterize == 0.0f && cb_protan == 0.0f &&
           cb_deutan == 0.0f && cb_tritan == 0.0f && letterbox == 0.0f;
  }
};

float amount(const char* id, const char* key, float fallback) {
  return static_cast<float>(pc::module_number(id, key, fallback));
}

Grade read_grade() {
  Grade g;
  if (pc::module_on("platinum.visual.saturation")) g.saturation = amount("platinum.visual.saturation", "amount", 1.25f);
  if (pc::module_on("platinum.visual.contrast")) g.contrast = amount("platinum.visual.contrast", "amount", 1.1f);
  if (pc::module_on("platinum.visual.brightness")) g.brightness = 1.0f + amount("platinum.visual.brightness", "amount", 0.08f);
  if (pc::module_on("platinum.visual.gamma")) g.gamma = amount("platinum.visual.gamma", "amount", 0.9f);
  if (pc::module_on("platinum.visual.sharpen")) g.sharpen = amount("platinum.visual.sharpen", "amount", 0.6f);
  if (pc::module_on("platinum.visual.vignette")) g.vignette = amount("platinum.visual.vignette", "amount", 0.35f);
  if (pc::module_on("platinum.visual.grain")) g.grain = amount("platinum.visual.grain", "amount", 0.08f);
  if (pc::module_on("platinum.visual.scanlines")) g.scanlines = amount("platinum.visual.scanlines", "amount", 0.15f);
  if (pc::module_on("platinum.visual.chroma")) g.chroma = amount("platinum.visual.chroma", "amount", 0.4f);
  if (pc::module_on("platinum.visual.grayscale")) g.grayscale = amount("platinum.visual.grayscale", "amount", 1.0f);
  if (pc::module_on("platinum.visual.night_vision")) g.night = amount("platinum.visual.night_vision", "amount", 0.7f);
  if (pc::module_on("platinum.visual.invert")) g.invert = 1.0f;
  if (pc::module_on("platinum.visual.sepia")) g.sepia = amount("platinum.visual.sepia", "amount", 0.8f);
  if (pc::module_on("platinum.visual.hue")) g.hue = static_cast<float>(pc::module_int("platinum.visual.hue", "degrees", 0));
  if (pc::module_on("platinum.visual.posterize")) g.posterize = static_cast<float>(pc::module_int("platinum.visual.posterize", "levels", 8));
  if (pc::module_on("platinum.visual.colorblind_protan")) g.cb_protan = amount("platinum.visual.colorblind_protan", "amount", 0.6f);
  if (pc::module_on("platinum.visual.colorblind_deutan")) g.cb_deutan = amount("platinum.visual.colorblind_deutan", "amount", 0.6f);
  if (pc::module_on("platinum.visual.colorblind_tritan")) g.cb_tritan = amount("platinum.visual.colorblind_tritan", "amount", 0.6f);
  if (pc::module_on("platinum.visual.letterbox")) g.letterbox = amount("platinum.visual.letterbox", "amount", 0.06f);
  return g;
}

}  // namespace

bool wanted() { return !read_grade().neutral(); }

bool available() { return g_state.load() == 1 && g_program != 0; }

void on_frame(const pl::render::RenderContext& context) {
  const Grade grade = read_grade();
  if (grade.neutral()) return;
  if (!resolve_gl() || !build_program()) return;

  GlInt viewport[4] = {0, 0, 0, 0};
  g_gl.GetIntegerv(kViewport, viewport);
  int width = viewport[2];
  int height = viewport[3];
  if (width <= 0 || height <= 0) {
    width = context.viewportWidth;
    height = context.viewportHeight;
    if (width <= 0 || height <= 0) return;
    g_gl.Viewport(0, 0, width, height);
  }

  // Save the state this pass touches.
  GlInt previous_program = 0, previous_texture = 0, previous_active = kTexture0;
  GlInt previous_read_fbo = 0, previous_draw_fbo = 0, previous_vao = 0;
  g_gl.GetIntegerv(kCurrentProgram, &previous_program);
  g_gl.GetIntegerv(kActiveTexture, &previous_active);
  g_gl.GetIntegerv(kTextureBinding2D, &previous_texture);
  g_gl.GetIntegerv(kReadFramebufferBinding, &previous_read_fbo);
  g_gl.GetIntegerv(kDrawFramebufferBinding, &previous_draw_fbo);
  g_gl.GetIntegerv(kVertexArrayBinding, &previous_vao);
  const GlBoolean blend = g_gl.IsEnabled(kBlend);
  const GlBoolean depth = g_gl.IsEnabled(kDepthTest);
  const GlBoolean scissor = g_gl.IsEnabled(kScissorTest);
  const GlBoolean cull = g_gl.IsEnabled(kCullFace);
  GlBoolean depth_mask = 1;
  g_gl.GetBooleanv(kDepthWriteMask, &depth_mask);

  if (!ensure_target(width, height)) return;

  // Resolve the frame into our texture. A blit handles a multisampled default framebuffer, which a
  // glCopyTexImage2D cannot.
  g_gl.BindFramebuffer(kReadFramebuffer, 0);
  g_gl.BindFramebuffer(kDrawFramebuffer, g_fbo);
  g_gl.BlitFramebuffer(0, 0, width, height, 0, 0, width, height, kColorBufferBit, kLinear);
  g_gl.BindFramebuffer(kReadFramebuffer, 0);
  g_gl.BindFramebuffer(kDrawFramebuffer, 0);

  g_gl.Disable(kDepthTest);
  g_gl.Disable(kScissorTest);
  g_gl.Disable(kCullFace);
  g_gl.Disable(kBlend);
  g_gl.DepthMask(0);
  g_gl.UseProgram(g_program);
  // The shader uses gl_VertexID only, so it needs no attributes; unbinding the game's VAO keeps a
  // driver from validating attribute state that this draw does not use.
  g_gl.BindVertexArray(0);
  g_gl.ActiveTexture(kTexture0);
  g_gl.BindTexture(kTexture2D, g_texture);
  g_gl.Uniform1i(g_u.tex, 0);
  g_gl.Uniform2f(g_u.texel, 1.0f / static_cast<float>(width), 1.0f / static_cast<float>(height));
  g_gl.Uniform1f(g_u.saturation, grade.saturation);
  g_gl.Uniform1f(g_u.contrast, grade.contrast);
  g_gl.Uniform1f(g_u.brightness, grade.brightness);
  g_gl.Uniform1f(g_u.gamma, grade.gamma);
  g_gl.Uniform1f(g_u.sharpen, grade.sharpen);
  g_gl.Uniform1f(g_u.vignette, grade.vignette);
  g_gl.Uniform1f(g_u.grain, grade.grain);
  g_gl.Uniform1f(g_u.scanlines, grade.scanlines);
  g_gl.Uniform1f(g_u.chroma, grade.chroma);
  g_gl.Uniform1f(g_u.grayscale, grade.grayscale);
  g_gl.Uniform1f(g_u.night, grade.night);
  g_gl.Uniform1f(g_u.invert, grade.invert);
  g_gl.Uniform1f(g_u.sepia, grade.sepia);
  g_gl.Uniform1f(g_u.hue, grade.hue);
  g_gl.Uniform1f(g_u.posterize, grade.posterize);
  g_gl.Uniform3f(g_u.colorblind, grade.cb_protan, grade.cb_deutan, grade.cb_tritan);
  g_gl.Uniform1f(g_u.letterbox, grade.letterbox);
  g_gl.Uniform1f(g_u.time, static_cast<float>(context.frameTick % 1000) * 0.01f);
  g_gl.DrawArrays(kTriangles, 0, 3);

  // Restore.
  g_gl.UseProgram(static_cast<GlUint>(previous_program));
  g_gl.ActiveTexture(static_cast<GlEnum>(previous_active));
  g_gl.BindTexture(kTexture2D, static_cast<GlUint>(previous_texture));
  g_gl.BindFramebuffer(kReadFramebuffer, static_cast<GlUint>(previous_read_fbo));
  g_gl.BindFramebuffer(kDrawFramebuffer, static_cast<GlUint>(previous_draw_fbo));
  g_gl.BindVertexArray(static_cast<GlUint>(previous_vao));
  g_gl.DepthMask(depth_mask);
  if (blend) g_gl.Enable(kBlend);
  if (depth) g_gl.Enable(kDepthTest);
  if (scissor) g_gl.Enable(kScissorTest);
  if (cull) g_gl.Enable(kCullFace);
}

void shutdown() {
  if (!g_gl.ready) return;
  if (g_texture != 0) {
    g_gl.DeleteTextures(1, &g_texture);
    g_texture = 0;
  }
  if (g_fbo != 0) {
    g_gl.DeleteFramebuffers(1, &g_fbo);
    g_fbo = 0;
  }
  g_program = 0;
  g_tex_w = g_tex_h = 0;
}

const char* status() {
  switch (g_state.load()) {
    case 0: return "effects: not initialised";
    case 1: return g_program != 0 ? "effects: ready" : "effects: GL ready, shader not built";
    default: return "effects: unavailable (no GL)";
  }
}

}  // namespace platinum::effects
