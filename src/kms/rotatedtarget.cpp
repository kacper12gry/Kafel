#include "rotatedtarget.h"

#include <QDebug>
#include <QOpenGLContext>
#include <QOpenGLExtraFunctions>

#ifndef GL_DEPTH24_STENCIL8
#define GL_DEPTH24_STENCIL8 0x88F0
#endif
#ifndef GL_READ_FRAMEBUFFER
#define GL_READ_FRAMEBUFFER 0x8CA8
#define GL_DRAW_FRAMEBUFFER 0x8CA9
#endif
#ifndef GL_READ_FRAMEBUFFER_BINDING
#define GL_READ_FRAMEBUFFER_BINDING 0x8CAA
#endif
#ifndef GL_DRAW_FRAMEBUFFER_BINDING
#define GL_DRAW_FRAMEBUFFER_BINDING 0x8CA6
#endif
#ifndef GL_VERTEX_ARRAY_BINDING
#define GL_VERTEX_ARRAY_BINDING 0x85B5
#endif
#ifndef GL_SAMPLER_BINDING
#define GL_SAMPLER_BINDING 0x8919
#endif

// Prosto ze sterownika: funkcje Qt zamieniają bufor 0 na „domyślny” kontekstu, a tym na obróconym ekranie jesteśmy my
static void bindFramebuffer(QOpenGLContext *ctx, GLenum target, GLuint fbo)
{
    using Bind = void (QOPENGLF_APIENTRYP)(GLenum, GLuint);
    reinterpret_cast<Bind>(ctx->getProcAddress("glBindFramebuffer"))(target, fbo);
}

GLuint RotatedTarget::ensure(const QSize &size)
{
    if (m_fbo && size == m_size) return m_fbo;
    QOpenGLContext *ctx = QOpenGLContext::currentContext();
    if (!ctx || size.isEmpty()) return m_fbo;
    auto *gl = ctx->functions();
    GLint fbo = 0, texture = 0, rbo = 0;
    gl->glGetIntegerv(GL_FRAMEBUFFER_BINDING, &fbo);
    gl->glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture);
    gl->glGetIntegerv(GL_RENDERBUFFER_BINDING, &rbo);
    const GLuint program = m_program;
    m_program = 0;
    const bool bound = m_fbo && GLuint(fbo) == m_fbo;        // stary bufor był podpięty – potem podpinamy nowy
    release();
    m_program = program;

    gl->glGenTextures(1, &m_texture);
    gl->glBindTexture(GL_TEXTURE_2D, m_texture);
    gl->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, size.width(), size.height(), 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    // piksel w piksel, bez filtrowania
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    gl->glGenRenderbuffers(1, &m_depth);
    gl->glBindRenderbuffer(GL_RENDERBUFFER, m_depth);
    gl->glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, size.width(), size.height());
    gl->glGenFramebuffers(1, &m_fbo);
    bindFramebuffer(ctx, GL_FRAMEBUFFER, m_fbo);
    gl->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_texture, 0);
    gl->glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, m_depth);
    gl->glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_STENCIL_ATTACHMENT, GL_RENDERBUFFER, m_depth);
    const bool ok = gl->glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    m_size = size;
    bindFramebuffer(ctx, GL_FRAMEBUFFER, bound ? m_fbo : GLuint(fbo));
    gl->glBindRenderbuffer(GL_RENDERBUFFER, GLuint(rbo));
    gl->glBindTexture(GL_TEXTURE_2D, GLuint(texture));
    if (!ok || !buildProgram()) {
        qWarning("kafel: KMS: obrót ekranu: karta nie przyjęła bufora %dx%d", size.width(), size.height());
        release();
    }
    return m_fbo;
}

bool RotatedTarget::buildProgram()
{
    if (m_program) return true;
    auto *gl = QOpenGLContext::currentContext()->functions();
    static const char *vertex = "attribute vec2 pos;\nattribute vec2 tex;\nvarying vec2 at;\n"
                                "void main() { at = tex; gl_Position = vec4(pos, 0.0, 1.0); }\n";
    static const char *fragment = "#ifdef GL_ES\nprecision highp float;\n#endif\nuniform sampler2D image;\nvarying vec2 at;\n"
                                  "void main() { gl_FragColor = vec4(texture2D(image, at).rgb, 1.0); }\n";
    m_program = gl->glCreateProgram();
    for (auto [type, source] : { std::pair<GLenum, const char *>{ GL_VERTEX_SHADER, vertex }, { GL_FRAGMENT_SHADER, fragment } }) {
        const GLuint shader = gl->glCreateShader(type);
        gl->glShaderSource(shader, 1, &source, nullptr);
        gl->glCompileShader(shader);
        gl->glAttachShader(m_program, shader);
        gl->glDeleteShader(shader);
    }
    gl->glBindAttribLocation(m_program, 0, "pos");
    gl->glBindAttribLocation(m_program, 1, "tex");
    gl->glLinkProgram(m_program);
    GLint linked = 0;
    gl->glGetProgramiv(m_program, GL_LINK_STATUS, &linked);
    if (!linked) { gl->glDeleteProgram(m_program); m_program = 0; }
    return linked;
}

void RotatedTarget::blit(int degrees, const QSize &panel)
{
    QOpenGLContext *ctx = QOpenGLContext::currentContext();
    if (!m_fbo || !ctx) return;
    QOpenGLExtraFunctions *gl = ctx->extraFunctions();
    const bool gl3 = ctx->format().majorVersion() >= 3;

    // narożniki ekranu (0..1 od lewej góry) i odpowiadające im miejsca obrazu
    static const float corners[4][2] = { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 1, 1 } };
    float data[16];
    for (int i = 0; i < 4; ++i) {
        const float px = corners[i][0], py = corners[i][1];
        float cx = px, cy = py;
        if (degrees == 90) { cx = py; cy = 1 - px; }
        else if (degrees == 180) { cx = 1 - px; cy = 1 - py; }
        else if (degrees == 270) { cx = 1 - py; cy = px; }
        data[i * 4] = 2 * px - 1;
        data[i * 4 + 1] = 1 - 2 * py;
        data[i * 4 + 2] = cx;
        data[i * 4 + 3] = 1 - cy;                           // tekstura ma wiersze od dołu
    }

    GLint readFbo = 0, drawFbo = 0, program = 0, texture = 0, unit = 0, buffer = 0, vao = 0, sampler = 0, viewport[4];
    GLboolean mask[4];
    gl->glGetIntegerv(gl3 ? GL_DRAW_FRAMEBUFFER_BINDING : GL_FRAMEBUFFER_BINDING, &drawFbo);
    if (gl3) gl->glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readFbo);
    gl->glGetIntegerv(GL_CURRENT_PROGRAM, &program);
    gl->glGetIntegerv(GL_ACTIVE_TEXTURE, &unit);
    gl->glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &buffer);
    gl->glGetIntegerv(GL_VIEWPORT, viewport);
    gl->glGetBooleanv(GL_COLOR_WRITEMASK, mask);
    static const GLenum caps[] = { GL_BLEND, GL_DEPTH_TEST, GL_STENCIL_TEST, GL_SCISSOR_TEST, GL_CULL_FACE };
    bool on[5];
    for (int i = 0; i < 5; ++i) { on[i] = gl->glIsEnabled(caps[i]); gl->glDisable(caps[i]); }
    gl->glActiveTexture(GL_TEXTURE0);
    gl->glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture);
    if (gl3) {
        gl->glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
        gl->glGetIntegerv(GL_SAMPLER_BINDING, &sampler);
        gl->glBindVertexArray(0);
        gl->glBindSampler(0, 0);
    }

    bindFramebuffer(ctx, GL_FRAMEBUFFER, 0);
    gl->glViewport(0, 0, panel.width(), panel.height());
    gl->glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    gl->glUseProgram(m_program);
    gl->glUniform1i(gl->glGetUniformLocation(m_program, "image"), 0);
    gl->glBindTexture(GL_TEXTURE_2D, m_texture);
    gl->glBindBuffer(GL_ARRAY_BUFFER, 0);
    gl->glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), data);
    gl->glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), data + 2);
    gl->glEnableVertexAttribArray(0);
    gl->glEnableVertexAttribArray(1);
    gl->glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    gl->glDisableVertexAttribArray(0);
    gl->glDisableVertexAttribArray(1);

    gl->glBindTexture(GL_TEXTURE_2D, GLuint(texture));
    if (gl3) {
        gl->glBindSampler(0, GLuint(sampler));
        gl->glBindVertexArray(GLuint(vao));
    }
    gl->glActiveTexture(GLenum(unit));
    gl->glBindBuffer(GL_ARRAY_BUFFER, GLuint(buffer));
    gl->glUseProgram(GLuint(program));
    gl->glColorMask(mask[0], mask[1], mask[2], mask[3]);
    gl->glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
    for (int i = 0; i < 5; ++i) if (on[i]) gl->glEnable(caps[i]);
    if (gl3) {
        bindFramebuffer(ctx, GL_DRAW_FRAMEBUFFER, GLuint(drawFbo));
        bindFramebuffer(ctx, GL_READ_FRAMEBUFFER, GLuint(readFbo));
    } else {
        bindFramebuffer(ctx, GL_FRAMEBUFFER, GLuint(drawFbo));
    }
}

void RotatedTarget::release()
{
    if (auto *ctx = QOpenGLContext::currentContext()) {
        auto *gl = ctx->functions();
        if (m_fbo) gl->glDeleteFramebuffers(1, &m_fbo);
        if (m_texture) gl->glDeleteTextures(1, &m_texture);
        if (m_depth) gl->glDeleteRenderbuffers(1, &m_depth);
        if (m_program) gl->glDeleteProgram(m_program);
    }
    m_fbo = m_texture = m_depth = m_program = 0;
    m_size = {};
}
