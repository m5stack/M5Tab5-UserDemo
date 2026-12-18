#include "popup.h"
#include "shader.h"
#include <graphics/card_contour.h>
#include <graphics/renderer.h>
#include <GLES3/gl3.h>

namespace tab5::web {
namespace {
using namespace mcui::render;

// A section is one column or row of the same cubic silhouette used for hit
// testing. A rectangular card simply has identical near and far spans.
struct Section {
    float start, length, horizontal, reverse;
    CardWarp::Span near, far;
};

Section section(Rect box, CardWarp warp)
{
    if (!warp)
        return {
            float(box.y), float(box.height), 0, 0, {float(box.x), float(box.width)}, {float(box.x), float(box.width)}};
    return {warp.axis.start, warp.axis.size, float(warp.horizontal), float(warp.reverse), warp.nearEdge, warp.farEdge};
}

void bindTexture(GLuint& texture)
{
    if (texture) {
        glBindTexture(GL_TEXTURE_2D, texture);
        return;
    }
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

constexpr auto shadow = R"(#version 300 es
    precision highp float;
    uniform highp sampler2D home;
    uniform vec4 sections[8];
    uniform vec2 weights;
    uniform float radius;
    uniform bool opaque;
    out vec4 color;

    // The two end spans bound every slice of the bend. Leave room for
    // the circular corners, which can reach two radii along the axis.
    bool covered(vec2 pixel, vec4 axis, vec4 edges) {
        vec2 p = axis.z > 0.0 ? pixel.xy : pixel.yx;
        float along = p.x - axis.x;
        vec2 across = p.y - edges.xz;
        return min(along, axis.y - along) > 2.0 * radius &&
               all(greaterThan(min(across, edges.yw - across), vec2(1.0)));
    }

    vec3 defocus(vec2 pixel, vec2 size, float amount) {
        float sigma = 1.8 * min(1.0, 2.0 * amount);
        if (sigma < 0.25) return texelFetch(home, ivec2(pixel), 0).rgb;

        // Fold adjacent Gaussian taps into bilinear samples on the original
        // pixel grid. A 9x9 kernel then needs only 5x5 texture reads.
        vec4 w = exp(-0.5 * vec4(1.0, 4.0, 9.0, 16.0) / (sigma * sigma));
        vec2 pair = w.xz + w.yw;
        vec2 d = vec2(1.0, 3.0) + w.yw / max(pair, vec2(1e-20));
        float offsets[5] = float[5](-d.y, -d.x, 0.0, d.x, d.y);
        float taps[5] = float[5](pair.y, pair.x, 1.0, pair.x, pair.y);
        vec3 sum = vec3(0.0);
        for (int y = 0; y < 5; ++y) {
            for (int x = 0; x < 5; ++x) {
                vec2 uv = (pixel + vec2(offsets[x], offsets[y])) / size;
                sum += textureLod(home, uv, 0.0).rgb * taps[x] * taps[y];
            }
        }
        float total = 1.0 + 2.0 * (pair.x + pair.y);
        return sum / (total * total);
    }

    float coverage(vec2 p, vec4 axis, vec4 edges) {
        if (axis.y <= 0.0) return 0.0;
        vec2 local = axis.z > 0.0 ? p.xy : p.yx;
        local.x -= axis.x;
        float t = clamp(local.x / axis.y, 0.0, 1.0);
        if (axis.w > 0.0) t = 1.0 - t;
        vec2 span = mix(edges.xy, edges.zw, t*t*(2.0-t));
        local.y -= span.x;
        vec2 d = vec2(radius) - min(local, vec2(axis.y, span.y) - local);
        float distance = length(max(d, 0.0)) + min(max(d.x, d.y), 0.0) - radius;
        // Approximate the Gaussian integral across the edge (sigma 18 px).
        float x = clamp(distance / 18.0, -4.0, 4.0);
        return 1.0 / (1.0 + exp(x * (1.598 + 0.071*x*x)));
    }

    void main() {
        vec2 size = vec2(textureSize(home, 0));
        vec2 pixel = vec2(gl_FragCoord.x, size.y - gl_FragCoord.y);
        if (opaque && (covered(pixel, sections[0], sections[1]) ||
                       covered(pixel, sections[2], sections[3]))) {
            color = vec4(0.0, 0.0, 0.0, 1.0);
            return;
        }
        vec2 p = pixel - vec2(0.0, 9.0);
        float a = weights.x * max(coverage(p, sections[0], sections[1]),
                                  coverage(p, sections[2], sections[3]));
        if (weights.y > 0.0)
            a += weights.y * max(coverage(p, sections[4], sections[5]),
                                 coverage(p, sections[6], sections[7]));
        color = vec4(defocus(pixel, size, a) * (1.0 - 0.5*a), 1.0);
    })";

constexpr auto warpCard = R"(#version 300 es
    precision highp float;
    uniform sampler2D card;
    uniform vec4 axis, edges, first, last, fill, border;
    uniform float height, radius, inset, opacity;
    out vec4 color;

    void main() {
        vec2 pixel = vec2(gl_FragCoord.x, height - gl_FragCoord.y);
        vec2 p = axis.z > 0.0 ? pixel.xy : pixel.yx;
        p.x -= axis.x;
        float along = p.x / axis.y;
        float t = clamp(along, 0.0, 1.0);
        if (axis.w > 0.0) t = 1.0 - t;
        vec2 span = mix(edges.xy, edges.zw, t*t*(2.0-t));
        float across = (p.y - span.x) / span.y;
        vec2 uv = axis.z > 0.0 ? vec2(along, across) : vec2(across, along);
        // The Wasm source is little-endian premultiplied ARGB8888.
        vec4 texel = texture(card, uv).bgra;

        // Match CardContour::Row::inside, including circular corners on bends.
        vec4 arcs = along > 0.5 ? last : first;
        float depth = min(p.x, axis.y - p.x);
        float dx = max(arcs.x - p.y, p.y - arcs.z);
        float contact = p.y < arcs.x ? arcs.y : arcs.w;
        float d = min(depth, min(p.y - span.x, span.x + span.y - p.y));
        if (dx > 0.0 && depth < contact) d = radius - length(vec2(dx, radius - depth));
        color = mix(fill, texel, clamp(d - inset + 0.5, 0.0, 1.0));
        color = mix(border, color, clamp(d - 0.5, 0.0, 1.0));
        color *= opacity * clamp(d + 0.5, 0.0, 1.0);
    })";
}  // namespace

void PopupPass::init(unsigned framebuffer)
{
    _framebuffer = framebuffer;
    _shadow      = makeProgram(shadow);
    _warp        = makeProgram(warpCard);
    if (!_shadow || !_warp) {
        shutdown();
        return;
    }
    _backdrop          = {glGetUniformLocation(_shadow, "sections[0]"), glGetUniformLocation(_shadow, "weights"),
                          glGetUniformLocation(_shadow, "radius"), glGetUniformLocation(_shadow, "opaque")};
    const auto uniform = [&](const char* name) { return glGetUniformLocation(_warp, name); };
    _card              = {uniform("axis"),  uniform("edges"),   {uniform("first"), uniform("last")},
                          uniform("inset"), uniform("opacity"), uniform("fill"),
                          uniform("border")};
    glUseProgram(_warp);
    glUniform1f(uniform("height"), screen.height);
    glUniform1f(uniform("radius"), cardRadius);
    glUseProgram(0);
}

void PopupPass::shutdown()
{
    if (_shadow) glDeleteProgram(_shadow);
    if (_warp) glDeleteProgram(_warp);
    if (_home) glDeleteTextures(1, &_home);
    if (_cards[0] || _cards[1]) glDeleteTextures(2, _cards);
    *this = {};
}

void PopupPass::begin()
{
    _canvas = nullptr;
}

bool PopupPass::backdrop(Canvas& canvas, const uint16_t* pixels, bool changed, float depth,
                         const Backdrop::Focus& focus, const Backdrop::Focus& outgoing)
{
    if (!_shadow) return false;
    _canvas = &canvas;
    glBindFramebuffer(GL_FRAMEBUFFER, _framebuffer);
    glViewport(0, 0, screen.width, screen.height);
    glUseProgram(_shadow);
    bindTexture(_home);
    if (changed) {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB565, screen.width, screen.height, 0, GL_RGB, GL_UNSIGNED_SHORT_5_6_5,
                     pixels);
    }
    const Section shapes[] = {section(focus.primary, focus.warp), section(focus.secondary, focus.secondaryWarp),
                              section(outgoing.primary, outgoing.warp),
                              section(outgoing.secondary, outgoing.secondaryWarp)};
    static_assert(sizeof(Section) == 8 * sizeof(float));
    const float now = std::min(depth, focus.progress);
    glUniform4fv(_backdrop.sections, 8, &shapes->start);
    glUniform2f(_backdrop.weights, now, outgoing.primary.Empty() ? 0.f : depth - now);
    glUniform1f(_backdrop.radius, focus.radius);
    glUniform1i(_backdrop.opaque, focus.opaque);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindTexture(GL_TEXTURE_2D, 0);
    glUseProgram(0);
    return true;
}

bool PopupPass::card(Canvas& canvas, CardWarp warp, CardWarp::Layer& layer, Rect target, bool secondary, bool changed,
                     uint8_t opacity)
{
    if (_canvas != &canvas) return false;
    glUseProgram(_warp);
    bindTexture(_cards[secondary]);
    // A retained layer (e.g. Wi-Fi) may return after a different popup used this slot.
    auto& version = _versions[secondary];
    if (changed || !version || layer.version != version) {
        layer.version = ++version;
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, target.width, target.height, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                     layer.source.data());
    }
    const CardContour contour(warp);
    const auto color = [](GLint location, uint32_t c) {
        glUniform4f(location, ((c >> 16) & 255) / 255.f, ((c >> 8) & 255) / 255.f, (c & 255) / 255.f,
                    (c >> 24) / 255.f);
    };
    const auto shape = section(target, warp);
    glUniform4fv(_card.axis, 1, &shape.start);
    glUniform4fv(_card.edges, 1, &shape.near.start);
    for (int i = 0; i < 2; ++i) {
        const auto a = contour.left[i], b = contour.right[i];
        glUniform4f(_card.arcs[i], a.center, a.contact, b.center, b.contact);
    }
    glUniform1f(_card.inset, layer.inset);
    glUniform1f(_card.opacity, opacity / 255.f);
    color(_card.fill, layer.fill);
    color(_card.border, layer.border);
    const auto box = warp.extent();
    glEnable(GL_SCISSOR_TEST);
    glScissor(box.x, screen.height - box.Bottom(), box.width, box.height);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glDisable(GL_BLEND);
    glDisable(GL_SCISSOR_TEST);
    glBindTexture(GL_TEXTURE_2D, 0);
    glUseProgram(0);
    return true;
}

}  // namespace tab5::web
