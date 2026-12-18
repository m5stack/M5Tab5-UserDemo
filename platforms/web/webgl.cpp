#include "webgl.h"
#include "popup.h"
#include "shader.h"
#include <graphics/renderer.h>
#include <GLES3/gl3.h>
#include <emscripten.h>
#include <cstdio>

namespace {
using namespace mcui;

// Bind the GLES3 entry points directly. Dynamic GL lookup pulls in the entire WebGL API.
const backend::GlApi api{
    .CreateShader            = glCreateShader,
    .ShaderSource            = glShaderSource,
    .CompileShader           = glCompileShader,
    .GetShaderiv             = glGetShaderiv,
    .GetShaderInfoLog        = glGetShaderInfoLog,
    .DeleteShader            = glDeleteShader,
    .CreateProgram           = glCreateProgram,
    .AttachShader            = glAttachShader,
    .LinkProgram             = glLinkProgram,
    .GetProgramiv            = glGetProgramiv,
    .GetProgramInfoLog       = glGetProgramInfoLog,
    .DeleteProgram           = glDeleteProgram,
    .UseProgram              = glUseProgram,
    .GetUniformLocation      = glGetUniformLocation,
    .Uniform1i               = glUniform1i,
    .Uniform1f               = glUniform1f,
    .Uniform2f               = glUniform2f,
    .Uniform4f               = glUniform4f,
    .GenVertexArrays         = glGenVertexArrays,
    .DeleteVertexArrays      = glDeleteVertexArrays,
    .BindVertexArray         = glBindVertexArray,
    .GenBuffers              = glGenBuffers,
    .DeleteBuffers           = glDeleteBuffers,
    .BindBuffer              = glBindBuffer,
    .BufferData              = glBufferData,
    .EnableVertexAttribArray = glEnableVertexAttribArray,
    .VertexAttribPointer     = glVertexAttribPointer,
    .DrawArrays              = glDrawArrays,
    .DrawElements            = glDrawElements,
    .GenTextures             = glGenTextures,
    .DeleteTextures          = glDeleteTextures,
    .ActiveTexture           = glActiveTexture,
    .BindSampler             = glBindSampler,
    .BindTexture             = glBindTexture,
    .TexParameteri           = glTexParameteri,
    .TexImage2D              = glTexImage2D,
    .TexSubImage2D           = glTexSubImage2D,
    .PixelStorei             = glPixelStorei,
    .GenFramebuffers         = glGenFramebuffers,
    .DeleteFramebuffers      = glDeleteFramebuffers,
    .BindFramebuffer         = glBindFramebuffer,
    .FramebufferTexture2D    = glFramebufferTexture2D,
    .CheckFramebufferStatus  = glCheckFramebufferStatus,
    .BlitFramebuffer         = glBlitFramebuffer,
    .GetIntegerv             = glGetIntegerv,
    .GetError                = glGetError,
    .Viewport                = glViewport,
    .Scissor                 = glScissor,
    .Enable                  = glEnable,
    .Disable                 = glDisable,
    .BlendFuncSeparate       = glBlendFuncSeparate,
    .BlendEquationSeparate   = glBlendEquationSeparate,
    .ClearColor              = glClearColor,
    .Clear                   = glClear,
    .ColorMask               = glColorMask,
    .ReadPixels              = glReadPixels,
};

}  // namespace

unsigned makeProgram(const char* fragment)
{
    const auto program = glCreateProgram();
    auto attach        = [program](GLenum type, const char* source) {
        const auto shader = glCreateShader(type);
        glShaderSource(shader, 1, &source, nullptr);
        glCompileShader(shader);
        glAttachShader(program, shader);
        glDeleteShader(shader);
    };
    attach(GL_VERTEX_SHADER, R"(#version 300 es
        out vec2 uv;
        void main() {
            uv = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
            gl_Position = vec4(uv * 2.0 - 1.0, 0.0, 1.0);
        })");
    attach(GL_FRAGMENT_SHADER, fragment);
    glLinkProgram(program);
    GLint linked = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &linked);
    if (linked) return program;
    char error[512]{};
    glGetProgramInfoLog(program, sizeof(error), nullptr, error);
    std::fprintf(stderr, "WebGL program failed to link. %s\n", error);
    glDeleteProgram(program);
    return 0;
}

namespace {
// MSAA covers geometry, but the launcher itself is a single RGB565 image.
// Filter it before the browser projects the canvas onto the tilted bezel.
GLuint make_filter()
{
    return makeProgram(R"(#version 300 es
        precision highp float;
        in vec2 uv;
        uniform sampler2D lcd;
        uniform float footprint;
        out vec4 color;
        float luma(vec4 c) { return dot(c.rgb, vec3(0.299, 0.587, 0.114)); }
        void main() {
            vec2 texel = 1.0 / vec2(textureSize(lcd, 0));
            // Four bilinear samples cover one display pixel. For reductions
            // beyond 2:1 take them from the matching mip levels.
            float spacing = max(1.0, footprint * 0.5);
            float level = log2(spacing);
            vec2 d = texel * (0.5 * spacing);
            vec4 nw = textureLod(lcd, uv + vec2(-d.x,  d.y), level);
            vec4 ne = textureLod(lcd, uv + d, level);
            vec4 sw = textureLod(lcd, uv - d, level);
            vec4 se = textureLod(lcd, uv + vec2( d.x, -d.y), level);
            color = 0.25 * (nw + ne + sw + se);
            if (footprint >= 2.0) return;

            // At native size and above, smooth along high-contrast contours
            // instead of spreading thin strokes across their background.
            vec4 center = textureLod(lcd, uv, 0.0);
            vec2 tangent = vec2(luma(nw + ne - sw - se), luma(nw + sw - ne - se));
            float contrast = max(abs(tangent.x), abs(tangent.y));
            if (contrast > 0.125) {
                vec2 stepUV = 0.6 * texel * tangent / contrast;
                vec4 along = 0.5 * (textureLod(lcd, uv + stepUV, 0.0) +
                                    textureLod(lcd, uv - stepUV, 0.0));
                center = mix(center, along, 0.45);
            }
            // Interpolate by pixel area between the 1x and 2x footprints.
            color = mix(center, color, max(0.0, (footprint * footprint - 1.0) / 3.0));
        })");
}
}  // namespace

void WebGL::open(const char* selector)
{
    EmscriptenWebGLContextAttributes attrs;
    emscripten_webgl_init_context_attributes(&attrs);
    attrs.majorVersion = 2;
    // Keep the last frame visible while the board is paused between selections.
    attrs.preserveDrawingBuffer = true;
    attrs.alpha = attrs.depth = attrs.stencil = false;
    attrs.antialias                           = true;

    _context = emscripten_webgl_create_context(selector, &attrs);
    if (_context <= 0) return;
    if (emscripten_webgl_make_context_current(_context) != EMSCRIPTEN_RESULT_SUCCESS ||
        _renderer.Init(api) != render::RenderStatus::kOk) {
        fallback();
        return;
    }
    initFilter();
    tab5::web::popup.init(_framebuffer);
}

bool WebGL::present(const render::DisplayList& list)
{
    if (_context <= 0) return false;
    const bool popup = tab5::web::popup.painted();
    const backend::GlesFrameTarget target{.framebuffer = popup ? _framebuffer : 0,
                                          .width       = tab5::screen.width,
                                          .height      = tab5::screen.height,
                                          .clear_color = render::Color::FromHex(0xffffff),
                                          .clear       = !popup};
    if (!emscripten_is_webgl_context_lost(_context) && (!popup || glGetError() == GL_NO_ERROR) &&
        _renderer.RenderDisplayList(list, target).status == render::RenderStatus::kOk) {
        filterLcd(target.framebuffer != 0);
        return true;
    }
    fallback();
    return false;
}

void WebGL::initFilter()
{
    _filter = make_filter();
    if (!_filter) return;
    _footprint = glGetUniformLocation(_filter, "footprint");
    glGenTextures(1, &_screen);
    glBindTexture(GL_TEXTURE_2D, _screen);
    // The opaque default framebuffer is RGB. WebGL checks the copy format strictly.
    glTexStorage2D(GL_TEXTURE_2D, 4, GL_RGB8, tab5::screen.width, tab5::screen.height);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    // Verify the browser can copy the opaque drawing buffer before using
    // this texture for either path. Keep raw GLES output if it cannot.
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, 1, 1);
    glBindTexture(GL_TEXTURE_2D, 0);
    if (glGetError() != GL_NO_ERROR) {
        glDeleteProgram(_filter);
        glDeleteTextures(1, &_screen);
        _filter = _screen = 0;
        return;
    }

    // The popup shaders already compute edge coverage. Render them into the
    // filter input directly, avoiding an MSAA resolve and a full LCD copy.
    glGenFramebuffers(1, &_framebuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, _framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, _screen, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        glDeleteFramebuffers(1, &_framebuffer);
        _framebuffer = 0;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void WebGL::filterLcd(bool direct)
{
    if (!_filter) return;
    const auto width      = EM_ASM_INT({ return Math.round(Module['canvas'].clientWidth * devicePixelRatio); });
    const float footprint = width > 0 ? float(tab5::screen.width) / width : 1.f;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glBindTexture(GL_TEXTURE_2D, _screen);
    if (!direct) glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, tab5::screen.width, tab5::screen.height);
    if (footprint > 2.f) glGenerateMipmap(GL_TEXTURE_2D);
    glUseProgram(_filter);
    glUniform1f(_footprint, footprint);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glUseProgram(0);
    glBindTexture(GL_TEXTURE_2D, 0);
}

void WebGL::fallback()
{
    if (*_renderer.LastError()) std::fprintf(stderr, "Switching to software rendering. %s\n", _renderer.LastError());
    tab5::web::popup.shutdown();
    if (_framebuffer) glDeleteFramebuffers(1, &_framebuffer);
    if (_screen) glDeleteTextures(1, &_screen);
    if (_filter) glDeleteProgram(_filter);
    _renderer.Shutdown();
    emscripten_webgl_destroy_context(_context);
    _context = 0;
}
