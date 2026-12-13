#pragma once
#include <juce_opengl/juce_opengl.h>
#include <array>

// 0.3.233: the passes between the mixed picture and the finish (VisualShaders.h):
//   bloom    the bright parts, made smaller step by step and added up again, so that the glow is wide and smooth
//   streaks  the bright parts smeared out in one or more directions
//   rays     the bright parts smeared away from the middle (shafts of light)
//   soft     a half size copy of the whole picture out of focus (the depth of field)
// All buffers are small, so these cost little next to the scenes.
namespace tk
{
namespace vis
{
// a step down: the thirteen taps that do not flicker on small bright dots; the first step keeps only the bright parts
inline const char* const kBloomDownShader = R"GLSL(#version 120
varying vec2 vUv;
uniform sampler2D uTex;
uniform vec2 uStep;
uniform float uFirst;
vec3 at (float x, float y) { return texture2D (uTex, vUv + uStep * vec2 (x, y)).rgb; }
void main()
{
    vec3 c = at (0.0, 0.0) * 0.125;
    c += (at (-2.0, -2.0) + at (2.0, -2.0) + at (-2.0, 2.0) + at (2.0, 2.0)) * 0.03125;
    c += (at (0.0, -2.0) + at (-2.0, 0.0) + at (2.0, 0.0) + at (0.0, 2.0)) * 0.0625;
    c += (at (-1.0, -1.0) + at (1.0, -1.0) + at (-1.0, 1.0) + at (1.0, 1.0)) * 0.125;
    if (uFirst > 0.5)
    {
        float top = max (c.r, max (c.g, c.b));
        c *= smoothstep (0.22, 0.78, top) * 1.1;
    }
    gl_FragColor = vec4 (c, 1.0);
}
)GLSL";

// a step up: the wider glow of the smaller picture, mixed into this one (a mix, so that 8 bits never overflow)
inline const char* const kBloomUpShader = R"GLSL(#version 120
varying vec2 vUv;
uniform sampler2D uTex, uWide;
uniform vec2 uStep;
uniform float uSpread;
vec3 at (float x, float y) { return texture2D (uWide, vUv + uStep * vec2 (x, y)).rgb; }
void main()
{
    vec3 w = at (0.0, 0.0) * 4.0;
    w += (at (-1.0, 0.0) + at (1.0, 0.0) + at (0.0, -1.0) + at (0.0, 1.0)) * 2.0;
    w += at (-1.0, -1.0) + at (1.0, -1.0) + at (-1.0, 1.0) + at (1.0, 1.0);
    gl_FragColor = vec4 (mix (texture2D (uTex, vUv).rgb, w / 16.0, uSpread), 1.0);
}
)GLSL";

// one smear along a line, both ways; run twice (short steps, then long ones) it becomes one long soft streak
inline const char* const kStreakShader = R"GLSL(#version 120
varying vec2 vUv;
uniform sampler2D uTex;
uniform vec2 uStep;
uniform float uCut;
void main()
{
    vec3 sum = vec3 (0.0);
    float all = 0.0;
    for (int i = -7; i <= 7; ++i)
    {
        float w = 1.0 - abs (float (i)) / 8.0;
        vec2 p = vUv + uStep * float (i);
        float inside = step (0.0, p.x) * step (p.x, 1.0) * step (0.0, p.y) * step (p.y, 1.0);
        vec3 c = texture2D (uTex, p).rgb * inside;
        sum += max (c - uCut, 0.0) * w;
        all += w;
    }
    gl_FragColor = vec4 (min (sum / all * (1.0 + uCut * 6.0), 1.0), 1.0);
}
)GLSL";

// adds the streaks of one direction to those there are
inline const char* const kAddShader = R"GLSL(#version 120
varying vec2 vUv;
uniform sampler2D uTex, uWide;
void main()
{
    vec3 a = texture2D (uTex, vUv).rgb, b = texture2D (uWide, vUv).rgb;
    gl_FragColor = vec4 (a + b * (1.0 - a), 1.0);
}
)GLSL";

inline const char* const kRaysShader = R"GLSL(#version 120
varying vec2 vUv;
uniform sampler2D uTex;
void main()
{
    vec2 d = (vUv - 0.5) / 40.0;
    float jitter = fract (sin (dot (gl_FragCoord.xy, vec2 (12.9898, 78.233))) * 43758.5453);
    vec3 sum = vec3 (0.0);
    float w = 1.0, all = 0.0;
    for (int i = 0; i < 32; ++i)
    {
        sum += texture2D (uTex, vUv - d * (float (i) + jitter) * 0.85).rgb * w;
        all += w;
        w *= 0.94;
    }
    gl_FragColor = vec4 (sum / all, 1.0);
}
)GLSL";

// out of focus: a disc of taps; the bright ones weigh more, so that lights become discs
inline const char* const kSoftShader = R"GLSL(#version 120
varying vec2 vUv;
uniform sampler2D uTex;
uniform vec2 uStep;
void main()
{
    vec3 sum = vec3 (0.0);
    float all = 0.0, a = 0.0;
    for (int i = 0; i < 40; ++i)
    {
        float r = sqrt ((float (i) + 0.5) / 40.0);
        a += 2.3999632;
        vec3 c = texture2D (uTex, clamp (vUv + uStep * vec2 (cos (a), sin (a)) * r, 0.0, 1.0)).rgb;
        float w = 0.8 + dot (c, c);
        sum += c * w;
        all += w;
    }
    gl_FragColor = vec4 (sum / all, 1.0);
}
)GLSL";
} // namespace vis

constexpr int kVisBloomLevels = 6;

// The buffers of those passes, for one drawing chain
struct VisPostBuffers
{
    std::array<juce::OpenGLFrameBuffer, kVisBloomLevels> down, up;
    juce::OpenGLFrameBuffer line[4], softIn, soft, rays;   // line[0, 1]: working copies of one direction, line[2 / 3]: the streaks gathered so far
    int levels = 0, w = 0, h = 0;

    bool make (juce::OpenGLContext& c, int width, int height)
    {
        using namespace juce::gl;
        if (width == w && height == h) return true;
        w = h = 0; levels = 0;
        auto one = [&c] (juce::OpenGLFrameBuffer& b, int bw, int bh)
        {
            if (! b.initialise (c, bw, bh)) return false;
            glBindTexture (GL_TEXTURE_2D, b.getTextureID());
            glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glBindTexture (GL_TEXTURE_2D, 0);
            return true;
        };
        int bw = width, bh = height;
        for (int i = 0; i < kVisBloomLevels; ++i)
        {
            bw = juce::jmax (1, bw / 2); bh = juce::jmax (1, bh / 2);
            if (i > 1 && bh < 8) break;
            if (! one (down[(size_t) i], bw, bh) || ! one (up[(size_t) i], bw, bh)) return false;
            ++levels;
        }
        const int qw = down[1].getWidth(), qh = down[1].getHeight();
        for (auto& b : line) if (! one (b, qw, qh)) return false;
        if (! one (rays, qw, qh) || ! one (soft, down[0].getWidth(), down[0].getHeight()) || ! one (softIn, qw, qh)) return false;
        w = width; h = height;
        return true;
    }
    void release()
    {
        for (auto& b : down) b.release();
        for (auto& b : up) b.release();
        for (auto& b : line) b.release();
        softIn.release(); soft.release(); rays.release();
        w = h = levels = 0;
    }
};
} // namespace tk
