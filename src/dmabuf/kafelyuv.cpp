#include "kafelyuv.h"

#include <QOpenGLContext>
#include <QOpenGLExtraFunctions>
#include <QOpenGLFunctions>

#include <drm_fourcc.h>

#ifndef GL_DRAW_FRAMEBUFFER_BINDING
#define GL_DRAW_FRAMEBUFFER_BINDING 0x8CA6
#endif
#ifndef GL_READ_FRAMEBUFFER_BINDING
#define GL_READ_FRAMEBUFFER_BINDING 0x8CAA
#endif
#ifndef GL_DRAW_FRAMEBUFFER
#define GL_DRAW_FRAMEBUFFER 0x8CA9
#endif
#ifndef GL_READ_FRAMEBUFFER
#define GL_READ_FRAMEBUFFER 0x8CA8
#endif
#ifndef GL_VERTEX_ARRAY_BINDING
#define GL_VERTEX_ARRAY_BINDING 0x85B5
#endif
#ifndef GL_SAMPLER_BINDING
#define GL_SAMPLER_BINDING 0x8919
#endif
#ifndef GL_FRAMEBUFFER_SRGB
#define GL_FRAMEBUFFER_SRGB 0x8DB9
#endif

namespace {

using Plane = KafelYuvLayout::Plane;

void setSelect(KafelYuvLayout *l, int component, int tex, int channel)
{
    l->tex[component] = tex;
    for (float &f : l->select[component])
        f = 0;
    l->select[component][channel] = 1;
}

enum { R, G };

// Shadery w GLSL działającym na desktopowym OpenGL (profil zgodności i core) oraz OpenGL ES.
const char *kVertex = R"(
#if __VERSION__ >= 130
#define ATTR in
#define VARY out
#else
#define ATTR attribute
#define VARY varying
#endif
ATTR vec2 pos;
VARY vec2 uv;
void main() {
    uv = pos * 0.5 + 0.5;
    gl_Position = vec4(pos, 0.0, 1.0);
}
)";

const char *kFragment = R"(
#if __VERSION__ >= 130
#define VARY in
#define TEX texture
out vec4 fragColor;
#else
#define VARY varying
#define TEX texture2D
#define fragColor gl_FragColor
#endif
VARY vec2 uv;
uniform sampler2D t0;
uniform sampler2D t1;
uniform sampler2D t2;
uniform vec4 s0;
uniform vec4 s1;
uniform vec4 s2;
uniform mat3 m;
uniform vec3 off;
void main() {
    vec3 yuv = vec3(dot(TEX(t0, uv), s0), dot(TEX(t1, uv), s1), dot(TEX(t2, uv), s2));
    fragColor = vec4(clamp(m * (yuv - off), 0.0, 1.0), 1.0);
}
)";

// Nagłówek wersji zależny od kontekstu (Qt Quick może dostać desktopowy GL albo GLES).
QByteArray versionHeader(QOpenGLContext *ctx)
{
    const QSurfaceFormat f = ctx->format();
    if (ctx->isOpenGLES())
        return f.majorVersion() >= 3 ? "#version 300 es\nprecision highp float;\n" : "#version 100\nprecision highp float;\n";
    if (f.profile() == QSurfaceFormat::CoreProfile)
        return "#version 140\n";
    return "#version 120\n";
}

} // namespace

bool kafelYuvLayout(uint32_t format, KafelYuvLayout *l)
{
    *l = KafelYuvLayout();
    switch (format) {
    // dwie płaszczyzny: Y + przeplecione CbCr
    case DRM_FORMAT_NV12: case DRM_FORMAT_NV21: case DRM_FORMAT_NV16: case DRM_FORMAT_NV24: {
        const int wdiv = format == DRM_FORMAT_NV24 ? 1 : 2;
        const int hdiv = (format == DRM_FORMAT_NV12 || format == DRM_FORMAT_NV21) ? 2 : 1;
        l->count = 2;
        l->plane[0] = Plane { DRM_FORMAT_R8, 0, 1, 1 };
        l->plane[1] = Plane { DRM_FORMAT_GR88, 1, wdiv, hdiv };
        const bool swap = format == DRM_FORMAT_NV21;
        setSelect(l, 0, 0, R);
        setSelect(l, 1, 1, swap ? G : R);
        setSelect(l, 2, 1, swap ? R : G);
        return true;
    }
    // 10/12/16 bitów w 16-bitowych słowach (wartość w starszych bitach – próbkowanie znormalizowane to uwzględnia)
    case DRM_FORMAT_P010: case DRM_FORMAT_P012: case DRM_FORMAT_P016:
        l->count = 2;
        l->deep = true;
        l->plane[0] = Plane { DRM_FORMAT_R16, 0, 1, 1 };
        l->plane[1] = Plane { DRM_FORMAT_GR1616, 1, 2, 2 };
        setSelect(l, 0, 0, R);
        setSelect(l, 1, 1, R);
        setSelect(l, 2, 1, G);
        return true;
    // trzy płaszczyzny
    case DRM_FORMAT_YUV420: case DRM_FORMAT_YVU420: case DRM_FORMAT_YUV422: case DRM_FORMAT_YUV444: {
        const int wdiv = format == DRM_FORMAT_YUV444 ? 1 : 2;
        const int hdiv = (format == DRM_FORMAT_YUV420 || format == DRM_FORMAT_YVU420) ? 2 : 1;
        l->count = 3;
        l->plane[0] = Plane { DRM_FORMAT_R8, 0, 1, 1 };
        l->plane[1] = Plane { DRM_FORMAT_R8, 1, wdiv, hdiv };
        l->plane[2] = Plane { DRM_FORMAT_R8, 2, wdiv, hdiv };
        const bool swap = format == DRM_FORMAT_YVU420;
        setSelect(l, 0, 0, R);
        setSelect(l, 1, swap ? 2 : 1, R);
        setSelect(l, 2, swap ? 1 : 2, R);
        return true;
    }
    default:
        return false;
    }
}

bool KafelYuvConverter::init()
{
    QOpenGLContext *ctx = QOpenGLContext::currentContext();
    QOpenGLExtraFunctions *gl = ctx->extraFunctions();
    const QByteArray header = versionHeader(ctx);

    auto compile = [&](unsigned int type, const char *src) -> KafelGLuint {
        KafelGLuint s = gl->glCreateShader(type);
        const QByteArray code = header + src;
        const char *p = code.constData();
        gl->glShaderSource(s, 1, &p, nullptr);
        gl->glCompileShader(s);
        GLint ok = 0;
        gl->glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[1024] = {};
            gl->glGetShaderInfoLog(s, sizeof log, nullptr, log);
            qWarning("kafel-dmabuf: shader YUV nie skompilował się: %s", log);
            gl->glDeleteShader(s);
            return 0;
        }
        return s;
    };
    const KafelGLuint vs = compile(GL_VERTEX_SHADER, kVertex);
    const KafelGLuint fs = compile(GL_FRAGMENT_SHADER, kFragment);
    if (!vs || !fs)
        return false;
    m_program = gl->glCreateProgram();
    gl->glAttachShader(m_program, vs);
    gl->glAttachShader(m_program, fs);
    gl->glBindAttribLocation(m_program, 0, "pos");
    gl->glLinkProgram(m_program);
    gl->glDeleteShader(vs);
    gl->glDeleteShader(fs);
    GLint ok = 0;
    gl->glGetProgramiv(m_program, GL_LINK_STATUS, &ok);
    if (!ok) {
        qWarning("kafel-dmabuf: program YUV nie zlinkował się");
        return false;
    }

    GLint prevProgram = 0;
    gl->glGetIntegerv(GL_CURRENT_PROGRAM, &prevProgram);
    gl->glUseProgram(m_program);
    gl->glUniform1i(gl->glGetUniformLocation(m_program, "t0"), 0);
    gl->glUniform1i(gl->glGetUniformLocation(m_program, "t1"), 1);
    gl->glUniform1i(gl->glGetUniformLocation(m_program, "t2"), 2);
    gl->glUseProgram(prevProgram);
    m_uSelect[0] = gl->glGetUniformLocation(m_program, "s0");
    m_uSelect[1] = gl->glGetUniformLocation(m_program, "s1");
    m_uSelect[2] = gl->glGetUniformLocation(m_program, "s2");
    m_uMatrix = gl->glGetUniformLocation(m_program, "m");
    m_uOffset = gl->glGetUniformLocation(m_program, "off");

    static const float quad[] = { -1, -1, 1, -1, -1, 1, 1, 1 };
    GLint prevBuffer = 0;
    gl->glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &prevBuffer);
    gl->glGenBuffers(1, &m_vbo);
    gl->glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    gl->glBufferData(GL_ARRAY_BUFFER, sizeof quad, quad, GL_STATIC_DRAW);
    gl->glBindBuffer(GL_ARRAY_BUFFER, prevBuffer);

    // własny VAO (profil core go wymaga; w innych nie ruszamy stanu atrybutów Qt)
    const QSurfaceFormat f = ctx->format();
    m_useVao = f.majorVersion() >= 3;
    if (m_useVao) {
        GLint prevVao = 0;
        gl->glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &prevVao);
        gl->glGenVertexArrays(1, &m_vao);
        gl->glBindVertexArray(m_vao);
        gl->glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
        gl->glEnableVertexAttribArray(0);
        gl->glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
        gl->glBindVertexArray(prevVao);
        gl->glBindBuffer(GL_ARRAY_BUFFER, prevBuffer);
    }
    return true;
}

KafelYuvColors kafelYuvColors(uint32_t color, QSize size)
{
    const uint32_t coefficients = color & 0xff;
    KafelYuvColors out;
    if (coefficients == 4 /* bt601 */ || (coefficients == 0 && size.height() < 720)) out.matrix = 0;
    else if (coefficients == 6 /* bt2020 */) out.matrix = 2;
    out.fullRange = ((color >> 8) & 0xff) == 1;
    return out;
}

bool KafelYuvConverter::convert(const KafelYuvLayout &layout, const KafelGLuint planeTex[3], uint32_t color,
                                KafelGLuint dst, KafelGLuint &fbo, QSize size)
{
    if (m_failed)
        return false;
    QOpenGLContext *ctx = QOpenGLContext::currentContext();
    if (!ctx)
        return false;
    QOpenGLExtraFunctions *gl = ctx->extraFunctions();
    if (!m_ready) {
        if (!init()) {
            m_failed = true;
            return false;
        }
        m_ready = true;
    }

    // --- macierz YCbCr → RGB (H.273) ---
    const KafelYuvColors colors = kafelYuvColors(color, size);
    float kr = 0.2126f, kb = 0.0722f;                       // BT.709
    if (colors.matrix == 0)
        kr = 0.299f, kb = 0.114f;
    else if (colors.matrix == 2)
        kr = 0.2627f, kb = 0.0593f;
    const float kg = 1.0f - kr - kb;
    const bool full = colors.fullRange;
    // zakres ograniczony: Y 16–235, C 16–240 (dla 10 bitów te same ułamki z dokładnością do 1/1023)
    const float ys = full ? 1.0f : 255.0f / 219.0f;
    const float cs = full ? 1.0f : 255.0f / 224.0f;
    const float yoff = full ? 0.0f : 16.0f / 255.0f;
    const float coff = 128.0f / 255.0f;
    const float rv = 2 * (1 - kr), bu = 2 * (1 - kb);
    const float gu = 2 * kb * (1 - kb) / kg, gv = 2 * kr * (1 - kr) / kg;
    const float matrix[9] = {           // kolumnami
        ys, ys, ys,
        0, -gu * cs, bu * cs,
        rv * cs, -gv * cs, 0,
    };
    const float offset[3] = { yoff, coff, coff };

    // --- zapamiętanie stanu GL używanego przez Qt Quick ---
    const bool gl3 = ctx->format().majorVersion() >= 3;
    const bool samplers = ctx->isOpenGLES() ? gl3 : (ctx->format().version() >= qMakePair(3, 3));
    GLint drawFbo = 0, readFbo = 0, viewport[4], program = 0, vao = 0, arrayBuffer = 0, activeTex = 0;
    GLint tex[3] = {}, sampler[3] = {};
    GLboolean colorMask[4];
    gl->glGetIntegerv(gl3 ? GL_DRAW_FRAMEBUFFER_BINDING : GL_FRAMEBUFFER_BINDING, &drawFbo);
    if (gl3)
        gl->glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readFbo);
    gl->glGetIntegerv(GL_VIEWPORT, viewport);
    gl->glGetIntegerv(GL_CURRENT_PROGRAM, &program);
    if (m_useVao)
        gl->glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
    gl->glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &arrayBuffer);
    gl->glGetIntegerv(GL_ACTIVE_TEXTURE, &activeTex);
    for (int i = 0; i < 3; ++i) {
        gl->glActiveTexture(GL_TEXTURE0 + i);
        gl->glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex[i]);
        if (samplers)
            gl->glGetIntegerv(GL_SAMPLER_BINDING, &sampler[i]);
    }
    gl->glGetBooleanv(GL_COLOR_WRITEMASK, colorMask);
    const GLenum caps[] = { GL_BLEND, GL_SCISSOR_TEST, GL_DEPTH_TEST, GL_STENCIL_TEST, GL_CULL_FACE, GL_FRAMEBUFFER_SRGB };
    const int capCount = ctx->isOpenGLES() ? 5 : 6;
    GLboolean capOn[6] = {};
    for (int i = 0; i < capCount; ++i)
        capOn[i] = gl->glIsEnabled(caps[i]);
    GLint attribOn = 0;
    if (!m_useVao)
        gl->glGetVertexAttribiv(0, GL_VERTEX_ATTRIB_ARRAY_ENABLED, &attribOn);

    // --- przebieg konwersji ---
    if (!fbo) {
        gl->glGenFramebuffers(1, &fbo);
        gl->glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        gl->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, dst, 0);
    } else {
        gl->glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    }
    const bool complete = gl->glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    if (complete) {
        gl->glViewport(0, 0, size.width(), size.height());
        for (int i = 0; i < capCount; ++i)
            gl->glDisable(caps[i]);
        gl->glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        gl->glUseProgram(m_program);
        for (int i = 0; i < 3; ++i) {
            gl->glUniform4fv(m_uSelect[i], 1, layout.select[i]);
            gl->glActiveTexture(GL_TEXTURE0 + i);
            gl->glBindTexture(GL_TEXTURE_2D, planeTex[layout.tex[i]]);
            if (samplers)
                gl->glBindSampler(i, 0);
        }
        gl->glUniformMatrix3fv(m_uMatrix, 1, GL_FALSE, matrix);
        gl->glUniform3fv(m_uOffset, 1, offset);
        if (m_useVao) {
            gl->glBindVertexArray(m_vao);
        } else {
            gl->glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
            gl->glEnableVertexAttribArray(0);
            gl->glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
        }
        gl->glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    } else {
        qWarning("kafel-dmabuf: bufor ramki konwersji YUV niekompletny");
    }

    // --- przywrócenie stanu ---
    if (m_useVao) {
        gl->glBindVertexArray(vao);
    } else if (complete && !attribOn) {
        gl->glDisableVertexAttribArray(0);
    }
    gl->glBindBuffer(GL_ARRAY_BUFFER, arrayBuffer);
    for (int i = 0; i < 3; ++i) {
        gl->glActiveTexture(GL_TEXTURE0 + i);
        gl->glBindTexture(GL_TEXTURE_2D, tex[i]);
        if (samplers)
            gl->glBindSampler(i, sampler[i]);
    }
    gl->glActiveTexture(activeTex);
    gl->glUseProgram(program);
    for (int i = 0; i < capCount; ++i)
        if (capOn[i])
            gl->glEnable(caps[i]);
    gl->glColorMask(colorMask[0], colorMask[1], colorMask[2], colorMask[3]);
    gl->glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
    if (gl3) {
        gl->glBindFramebuffer(GL_DRAW_FRAMEBUFFER, drawFbo);
        gl->glBindFramebuffer(GL_READ_FRAMEBUFFER, readFbo);
    } else {
        gl->glBindFramebuffer(GL_FRAMEBUFFER, drawFbo);
    }
    return complete;
}
