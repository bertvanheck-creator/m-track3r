#pragma once
#include <juce_opengl/juce_opengl.h>
#include <atomic>
#include <complex>
#include "Engine.h"
#include "AudioToNotes.h"
#include "VisualBrain.h"
#include "VisualShaders.h"
#include "VisualFilters.h"
#include "VisualPost.h"
#include "VisCamera.h"

// The Visual synth (0.3.169): turns the master output into a moving picture.
//   VisualDriver      listens: the numbers of one frame from the newest samples (VisualDriver.h)
//   VisualBrain       which look, the macros, the routes, transitions, live decks (VisualBrain.h)
//   VisualDirector    feeds the brain from the engine (message thread) and hands the newest frames to the pictures (their OpenGL threads)
//   VisualRenderer    draws one look with OpenGL
//   VisualCompositor  two renderers and the transitions between them (VisualCompose.inc)
//   VisualView        a component that shows the picture
namespace tk
{
//==============================================================================
// The shader programs of one OpenGL context, shared by the drawing chains in it (0.3.223: two looks at once, and the thumbnails, without compiling
// every scene again for each). Made when first needed.
struct VisPrograms
{
    juce::OpenGLContext* context = nullptr;
    juce::String error;
    std::array<std::unique_ptr<juce::OpenGLShaderProgram>, kNumVisScenes> scenes, steps;
    std::array<std::unique_ptr<juce::OpenGLShaderProgram>, kNumVisFilters> filters;
    // the newest picture of the camera, as a texture of this context
    unsigned camTex = 0;
    juce::uint32 camSerial = 0;
    float camAspect = 16.0f / 9.0f;
    std::vector<juce::uint8> camPixels;
    std::unique_ptr<juce::OpenGLShaderProgram> mixer, finish, copy, compose, bloomDown, bloomUp, streak, add, rays, soft;

    std::unique_ptr<juce::OpenGLShaderProgram> compile (const juce::String& fragment)
    {
        auto p = std::make_unique<juce::OpenGLShaderProgram> (*context);
        if (p->addVertexShader (vis::kVertex) && p->addFragmentShader (fragment) && p->link()) return p;
        error = "A picture shader did not compile on this graphics card:\n" + p->getLastError().substring (0, 400);
        return nullptr;
    }
    bool basics()
    {
        if (mixer == nullptr) mixer = compile (vis::mixShader());
        if (finish == nullptr) finish = compile (vis::kFinishShader);
        if (copy == nullptr) copy = compile (vis::kCopyShader);
        if (bloomDown == nullptr) bloomDown = compile (vis::kBloomDownShader);
        if (bloomUp == nullptr) bloomUp = compile (vis::kBloomUpShader);
        if (streak == nullptr) streak = compile (vis::kStreakShader);
        if (add == nullptr) add = compile (vis::kAddShader);
        if (rays == nullptr) rays = compile (vis::kRaysShader);
        if (soft == nullptr) soft = compile (vis::kSoftShader);
        return mixer != nullptr && finish != nullptr && copy != nullptr && bloomDown != nullptr && bloomUp != nullptr && streak != nullptr && add != nullptr && rays != nullptr && soft != nullptr;
    }
    void release()
    {
        if (camTex != 0) juce::gl::glDeleteTextures (1, &camTex);
        camTex = 0; camSerial = 0;
        for (auto& p : scenes) p.reset();
        for (auto& p : steps) p.reset();
        for (auto& p : filters) p.reset();
        mixer.reset(); finish.reset(); copy.reset(); compose.reset();
        bloomDown.reset(); bloomUp.reset(); streak.reset(); add.reset(); rays.reset(); soft.reset();
    }
};

//==============================================================================
// Draws a VisFrame. Everything here runs on the OpenGL thread of one view.
class VisualRenderer
{
public:
    bool initialise (juce::OpenGLContext& c, VisPrograms& shared)
    {
        using namespace juce::gl;
        context = &c;
        progs = &shared;
        error.clear();
        if (glGenFramebuffers == nullptr || glCreateShader == nullptr || juce::OpenGLShaderProgram::getLanguageVersion() < 1.19)
        {
            error = "This computer's graphics driver does not offer OpenGL 2.1 with frame buffers.";
            return false;
        }
        const float corners[] = { -1.0f, -1.0f, 1.0f, -1.0f, -1.0f, 1.0f, 1.0f, 1.0f };
        glGenBuffers (1, &quad);
        glBindBuffer (GL_ARRAY_BUFFER, quad);
        glBufferData (GL_ARRAY_BUFFER, sizeof (corners), corners, GL_STATIC_DRAW);
        glBindBuffer (GL_ARRAY_BUFFER, 0);
        glGenTextures (1, &audio);
        glBindTexture (GL_TEXTURE_2D, audio);
        glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D (GL_TEXTURE_2D, 0, GL_LUMINANCE, kVisTexW, kVisTexH, 0, GL_LUMINANCE, GL_UNSIGNED_BYTE, nullptr);
        glBindTexture (GL_TEXTURE_2D, 0);
        return progs->basics();
    }

    void release()
    {
        using namespace juce::gl;
        for (auto& s : sims) { s.buf[0].release(); s.buf[1].release(); s.scene = -1; }
        layerA.release(); layerB.release(); layerC.release(); echo[0].release(); echo[1].release(); finished.release();
        work[0].release(); work[1].release(); held[0].release(); held[1].release();
        post.release();
        if (quad != 0) glDeleteBuffers (1, &quad);
        if (audio != 0) glDeleteTextures (1, &audio);
        quad = audio = 0;
        sizeW = sizeH = 0;
    }

    bool offline = false;   // a video is being made: the camera stays black
    bool still = false;     // thumbnails and pictures made on their own: never the live camera

    // The next picture starts from nothing: no trails, and the evolving scenes begin again
    void clearTrails() { clearNext = true; for (auto& s : sims) s.scene = -1; }
    juce::String getError() const { return error.isNotEmpty() || progs == nullptr ? error : progs->error; }

    // Draws `f` into the frame buffer that is bound now, `outW` x `outH` pixels
    bool draw (const VisFrame& f, int outW, int outH)
    {
        using namespace juce::gl;
        if (progs == nullptr || progs->mixer == nullptr || progs->finish == nullptr || progs->copy == nullptr || progs->soft == nullptr || outW < 2 || outH < 2) return false;
        const auto target = juce::OpenGLFrameBuffer::getCurrentFrameBufferTarget();
        const auto& s = f.settings;

        // the size the scene is drawn in: by the picture quality
        static constexpr float scales[] = { 0.5f, 0.75f, 1.0f };
        static constexpr int highest[] = { 540, 900, 1440 };
        const int q = juce::jlimit (0, 2, s.choice (vpQuality));
        const float scale = juce::jmin (scales[q], (float) highest[q] / (float) outH);
        const int w = juce::jmax (16, juce::roundToInt (outW * scale)), h = juce::jmax (16, juce::roundToInt (outH * scale));
        if (w != sizeW || h != sizeH)
        {
            bool made = true;
            for (auto* b : { &layerA, &layerB, &layerC, &echo[0], &echo[1], &finished, &work[0], &work[1], &held[0], &held[1] }) made = made && b->initialise (*context, w, h);
            made = made && post.make (*context, w, h);
            if (! made)
            {
                error = "The graphics driver could not make the picture buffers.";
                sizeW = sizeH = 0;
                return false;
            }
            sizeW = w; sizeH = h;
            clearNext = true;
        }

        glDisable (GL_BLEND);
        glDisable (GL_DEPTH_TEST);
        glDisable (GL_SCISSOR_TEST);
        glBindBuffer (GL_ARRAY_BUFFER, quad);
        glActiveTexture (GL_TEXTURE1);
        glBindTexture (GL_TEXTURE_2D, audio);
        glPixelStorei (GL_UNPACK_ALIGNMENT, 1);
        glPixelStorei (GL_UNPACK_ROW_LENGTH, 0);
        glTexSubImage2D (GL_TEXTURE_2D, 0, 0, 0, kVisTexW, kVisTexH, GL_LUMINANCE, GL_UNSIGNED_BYTE, f.audio.data());
        glPixelStorei (GL_UNPACK_ALIGNMENT, 4);
        glActiveTexture (GL_TEXTURE0);

        if (clearNext)
        {
            for (auto* b : { &echo[0], &echo[1] }) { b->makeCurrentRenderingTarget(); glClearColor (0, 0, 0, 1); glClear (GL_COLOR_BUFFER_BIT); }
            heldValid = false;
            clearNext = false;
        }

        // 1: the layers
        const int first = s.choice (vpScene), second = s.choice (vpLayer2) - 1;
        const bool two = second >= 0 && s.get (vpMix) > 0.001f;
        // an evolving scene that moves to another layer (at the end of a morph) takes what it has grown with it
        const int third = s.choice (vpLayer3) - 1;
        const bool three = third >= 0 && s.get (vpMix3) > 0.001f;
        const std::array<int, 3> wanted { first, two ? second : -1, three ? third : -1 };
        for (size_t k = 0; k < 3; ++k)
        {
            if (wanted[k] < 0 || sims[simAt[k]].scene == wanted[k]) continue;
            for (size_t j = 0; j < 3; ++j)
                if (j != k && sims[simAt[j]].scene == wanted[k] && wanted[j] != wanted[k]) { std::swap (simAt[k], simAt[j]); break; }
        }
        bool ok = drawScene (first, f, layerA, sims[simAt[0]], 0);
        if (two) ok = drawScene (second, f, layerB, sims[simAt[1]], 1) && ok;
        if (three) ok = drawScene (third, f, layerC, sims[simAt[2]], 2) && ok;
        if (! ok) { restore (target, outW, outH); return false; }

        // 2: mixed, over the trails of the frame before
        const float step = juce::jlimit (0.0f, 6.0f, f.step);
        auto& to = echo[current];
        auto& from = echo[1 - current];
        to.makeCurrentRenderingTarget();
        glViewport (0, 0, w, h);
        progs->mixer->use();
        bindTexture (0, layerA.getTextureID()); progs->mixer->setUniform ("uA", 0);
        bindTexture (2, two ? layerB.getTextureID() : layerA.getTextureID()); progs->mixer->setUniform ("uB", 2);
        bindTexture (3, from.getTextureID()); progs->mixer->setUniform ("uPrev", 3);
        bindTexture (4, three ? layerC.getTextureID() : layerA.getTextureID()); progs->mixer->setUniform ("uC", 4);
        progs->mixer->setUniform ("uHasC", three ? 1.0f : 0.0f);
        progs->mixer->setUniform ("uClock", f.clock);
        progs->mixer->setUniform ("uBeat", f.beat);
        progs->mixer->setUniform ("uMix3", s.get (vpMix3));
        progs->mixer->setUniform ("uBlend3", (float) s.choice (vpBlend3));
        progs->mixer->setUniform ("uMask", (float) s.choice (vpMask2));
        progs->mixer->setUniform ("uMask3", (float) s.choice (vpMask3));
        progs->mixer->setUniform ("uRes", (float) w, (float) h);
        progs->mixer->setUniform ("uHasB", two ? 1.0f : 0.0f);
        progs->mixer->setUniform ("uMix", s.get (vpMix));
        progs->mixer->setUniform ("uBlend", (float) s.choice (vpBlend));
        const float trails = s.get (vpTrails);
        progs->mixer->setUniform ("uDecay", trails <= 0.001f ? 0.0f : std::pow (trails, 0.25f * step));
        progs->mixer->setUniform ("uFade", 1.2f / 255.0f * juce::jmax (1.0f, step));
        progs->mixer->setUniform ("uEchoZoom", s.get (vpEchoZoom) * 0.035f * step);
        progs->mixer->setUniform ("uEchoTurn", s.get (vpEchoRotate) * 0.05f * step);
        progs->mixer->setUniform ("uEchoHue", s.get (vpEchoHue) * 0.04f * step);
        drawQuad (*progs->mixer);

        // 2b: the light that spreads from the picture (VisualPost.h)
        const bool lit = s.get (vpGlow) > 0.001f || s.get (vpStreaks) > 0.001f || s.get (vpRays) > 0.001f || s.get (vpFilm) > 0.001f || s.get (vpMist) > 0.001f || s.get (vpDust) > 0.001f;
        const bool unsharp = s.get (vpFocus) > 0.001f;
        if (lit) spreadLight (to, s);
        if (unsharp)
        {
            // (made smaller and smooth first, so that the disc of taps leaves no grain)
            post.softIn.makeCurrentRenderingTarget();
            glViewport (0, 0, post.softIn.getWidth(), post.softIn.getHeight());
            progs->bloomDown->use();
            bindTexture (0, to.getTextureID()); progs->bloomDown->setUniform ("uTex", 0);
            progs->bloomDown->setUniform ("uStep", 1.4f / (float) w, 1.4f / (float) h);
            progs->bloomDown->setUniform ("uFirst", 0.0f);
            drawQuad (*progs->bloomDown);
            post.soft.makeCurrentRenderingTarget();
            glViewport (0, 0, post.soft.getWidth(), post.soft.getHeight());
            progs->soft->use();
            bindTexture (0, post.softIn.getTextureID()); progs->soft->setUniform ("uTex", 0);
            const float far = 0.012f + 0.022f * s.get (vpFocus);
            progs->soft->setUniform ("uStep", far * (float) h / (float) w, far);
            drawQuad (*progs->soft);
        }

        // 3: the finishing touches: straight on the screen, or into a buffer when filters follow
        std::array<Use, kNumVisFilterSlots> list {};
        const int used = filtersOn (f, list);
        if (used == 0) heldValid = false;
        if (used > 0) finished.makeCurrentRenderingTarget();
        else glBindFramebuffer (GL_FRAMEBUFFER, target);
        const int fw = used > 0 ? w : outW, fh = used > 0 ? h : outH;
        glViewport (0, 0, fw, fh);
        progs->finish->use();
        bindTexture (0, to.getTextureID()); progs->finish->setUniform ("uTex", 0);
        progs->finish->setUniform ("uRes", (float) fw, (float) fh);
        progs->finish->setUniform ("uGlow", s.get (vpGlow));
        progs->finish->setUniform ("uChroma", s.get (vpChroma));
        progs->finish->setUniform ("uScan", s.get (vpScanlines));
        progs->finish->setUniform ("uGrain", s.get (vpGrain));
        progs->finish->setUniform ("uVignette", s.get (vpVignette));
        progs->finish->setUniform ("uGlitch", s.get (vpGlitch));
        progs->finish->setUniform ("uEdges", s.get (vpEdges));
        progs->finish->setUniform ("uSat", s.get (vpSat));
        progs->finish->setUniform ("uBright", s.get (vpBright));
        progs->finish->setUniform ("uContrast", s.get (vpContrast));
        progs->finish->setUniform ("uPoster", s.get (vpPosterize));
        progs->finish->setUniform ("uInvert", (float) s.choice (vpInvert));
        progs->finish->setUniform ("uFlash", s.get (vpFlash) * f.beat * 0.6f);
        progs->finish->setUniform ("uGate", 1.0f - s.get (vpStrobe) * (1.0f - juce::jmin (1.0f, f.beat * 1.4f)));
        progs->finish->setUniform ("uBeat", f.beat);
        progs->finish->setUniform ("uSeed", f.seed);
        const auto& wide = post.up[(size_t) juce::jlimit (0, juce::jmax (0, post.levels - 2), 2)];
        bindTexture (2, post.up[0].getTextureID()); progs->finish->setUniform ("uBloom", 2);
        bindTexture (3, wide.getTextureID()); progs->finish->setUniform ("uWide", 3);
        bindTexture (4, post.line[(size_t) streakAt].getTextureID()); progs->finish->setUniform ("uStreak", 4);
        bindTexture (5, post.rays.getTextureID()); progs->finish->setUniform ("uRayTex", 5);
        bindTexture (6, post.soft.getTextureID()); progs->finish->setUniform ("uSoft", 6);
        progs->finish->setUniform ("uStreaks", s.get (vpStreaks));
        progs->finish->setUniform ("uRays", s.get (vpRays));
        progs->finish->setUniform ("uFilm", s.get (vpFilm));
        progs->finish->setUniform ("uGrade", (float) s.choice (vpGrade));
        progs->finish->setUniform ("uMist", s.get (vpMist));
        progs->finish->setUniform ("uDust", s.get (vpDust));
        progs->finish->setUniform ("uFocus", s.get (vpFocus));
        progs->finish->setUniform ("uFocusShape", (float) s.choice (vpFocusShape));
        progs->finish->setUniform ("uClock", std::fmod (f.clock, 3600.0f));
        drawQuad (*progs->finish);

        // 4: the filters, one after the other, at the very end of the chain; the last result goes on the screen
        if (used > 0)
        {
            unsigned picture = finished.getTextureID();
            if (! applyFilters (f, list, used, picture)) { restore (target, outW, outH); return false; }
            glBindFramebuffer (GL_FRAMEBUFFER, target);
            glViewport (0, 0, outW, outH);
            progs->copy->use();
            bindTexture (0, picture); progs->copy->setUniform ("uTex", 0);
            drawQuad (*progs->copy);
        }

        current = 1 - current;
        restore (target, outW, outH);
        return true;
    }

private:
    static void bindTexture (int unit, unsigned id)
    {
        using namespace juce::gl;
        glActiveTexture ((GLenum) ((int) GL_TEXTURE0 + unit));
        glBindTexture (GL_TEXTURE_2D, id);
        glActiveTexture (GL_TEXTURE0);
    }
    void drawQuad (juce::OpenGLShaderProgram& p)
    {
        using namespace juce::gl;
        const auto pos = glGetAttribLocation (p.getProgramID(), "pos");
        if (pos < 0) return;
        glEnableVertexAttribArray ((GLuint) pos);
        glVertexAttribPointer ((GLuint) pos, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
        glDrawArrays (GL_TRIANGLE_STRIP, 0, 4);
        glDisableVertexAttribArray ((GLuint) pos);
    }
    // The state of an evolving scene, one for each of the two layers
    struct Sim { juce::OpenGLFrameBuffer buf[2]; int scene = -1, at = 0, tick = 0; double owed = 0; };

    // Grows the state of the evolving scene `index` by the time that passed (a scene that starts is first grown for a while)
    bool grow (int index, const vis::SimInfo& info, const VisFrame& f, Sim& sim, int layer)
    {
        using namespace juce::gl;
        auto& p = progs->steps[(size_t) index];
        if (p == nullptr) p = progs->compile (juce::String (vis::kSimHead) + info.step + vis::kSimTail);
        if (p == nullptr) return false;
        const bool begin = sim.scene != index;
        if (begin)
        {
            for (auto& b : sim.buf)
            {
                if (! b.initialise (*context, info.w, info.h)) { error = "The graphics driver could not make the picture buffers."; return false; }
                glBindTexture (GL_TEXTURE_2D, b.getTextureID());
                glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, info.smooth ? GL_LINEAR : GL_NEAREST);
                glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, info.smooth ? GL_LINEAR : GL_NEAREST);
                glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
                glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
                glBindTexture (GL_TEXTURE_2D, 0);
            }
            sim.scene = index; sim.at = 0; sim.tick = 0; sim.owed = 0.0;
        }
        const float speed = f.settings.get (vpSpeed);
        sim.owed += juce::jlimit (0.0f, 6.0f, f.step) * speed * info.rate;
        int count = juce::jmin ((int) sim.owed, juce::jmax (4, juce::roundToInt (info.rate * 5.0f)));
        sim.owed -= std::floor (sim.owed);
        if (begin) count = info.warm + 1;
        if (count <= 0) return true;
        p->use();
        p->setUniform ("uAudio", 1);
        p->setUniform ("uState", 4);
        p->setUniform ("uStateRes", (float) info.w, (float) info.h);
        p->setUniform ("uBass", f.bass);
        p->setUniform ("uMid", f.mid);
        p->setUniform ("uTreble", f.treble);
        p->setUniform ("uLevel", f.level);
        p->setUniform ("uDetail", f.settings.get (vpDetail));
        setKnobs (*p, f.settings, layer);
        for (int i = 0; i < count; ++i)
        {
            const float back = begin ? (float) (count - 1 - i) / juce::jmax (1.0f, info.rate * 60.0f) : 0.0f;   // (the warm-up runs through the moments before now)
            p->setUniform ("uTime", f.time - back);
            p->setUniform ("uBeat", begin && (i / 12) % 3 != 0 ? 0.0f : f.beat);
            p->setUniform ("uInit", begin && i == 0 ? 1.0f : 0.0f);
            p->setUniform ("uTick", (float) sim.tick);
            auto& into = sim.buf[1 - sim.at];
            into.makeCurrentRenderingTarget();
            glViewport (0, 0, info.w, info.h);
            bindTexture (4, sim.buf[sim.at].getTextureID());
            drawQuad (*p);
            sim.at = 1 - sim.at;
            sim.tick = (sim.tick + 1) % 100000;
        }
        return true;
    }
    static void setKnobs (juce::OpenGLShaderProgram& p, const VisualSettings& s, int layer)
    {
        const int k = vpKnobA1 + juce::jlimit (0, 2, layer) * 4;
        p.setUniform ("uKnob", s.get (k), s.get (k + 1), s.get (k + 2), s.get (k + 3));
    }
    bool drawScene (int index, const VisFrame& f, juce::OpenGLFrameBuffer& into, Sim& sim, int layer)
    {
        using namespace juce::gl;
        index = juce::jlimit (0, kNumVisScenes - 1, index);
        const auto info = vis::simInfo (index);
        if (info.step != nullptr && ! grow (index, info, f, sim, layer)) return false;
        auto& p = progs->scenes[(size_t) index];
        if (p == nullptr) p = progs->compile (juce::String (vis::kSceneHead) + vis::sceneSource (index) + vis::kSceneTail);
        if (p == nullptr) return false;
        const auto& s = f.settings;
        into.makeCurrentRenderingTarget();
        glViewport (0, 0, sizeW, sizeH);
        p->use();
        p->setUniform ("uAudio", 1);
        if (index == kVisCameraScene) useCamera (*p, s);
        if (info.step != nullptr)
        {
            bindTexture (4, sim.buf[sim.at].getTextureID());
            p->setUniform ("uState", 4);
            p->setUniform ("uStateRes", (float) info.w, (float) info.h);
        }
        p->setUniform ("uRes", (float) sizeW, (float) sizeH);
        p->setUniform ("uTime", f.time);
        p->setUniform ("uBeat", f.beat);
        p->setUniform ("uBass", f.bass);
        p->setUniform ("uMid", f.mid);
        p->setUniform ("uTreble", f.treble);
        p->setUniform ("uLevel", f.level);
        p->setUniform ("uDetail", s.get (vpDetail));
        setKnobs (*p, s, layer);
        p->setUniform ("uWarp", s.get (vpWarp));
        p->setUniform ("uZoom", s.get (vpZoom));
        p->setUniform ("uAngle", f.angle);
        p->setUniform ("uKaleido", s.get (vpKaleido));
        p->setUniform ("uTile", s.get (vpTile));
        p->setUniform ("uPixel", s.get (vpPixel));
        p->setUniform ("uTwist", s.get (vpTwist));
        p->setUniform ("uFisheye", s.get (vpFisheye));
        p->setUniform ("uPunch", s.get (vpPunch));
        p->setUniform ("uHue", f.hue);
        p->setUniform ("uDrift", f.driftX, f.driftY);
        p->setUniform ("uMirror", s.get (vpMirrorX), s.get (vpMirrorY));
        const int own = layer == 0 ? 0 : s.choice (layer == 1 ? vpPalette2 : vpPalette3);
        const auto& pal = vis::palette (own > 0 ? own - 1 : s.choice (vpPalette));
        p->setUniform ("uPalA", pal.a[0], pal.a[1], pal.a[2]);
        p->setUniform ("uPalB", pal.b[0], pal.b[1], pal.b[2]);
        p->setUniform ("uPalC", pal.c[0], pal.c[1], pal.c[2]);
        p->setUniform ("uPalD", pal.d[0], pal.d[1], pal.d[2]);
        drawQuad (*p);
        return true;
    }

    // The passes of VisualPost.h on `picture`: the bloom, and from its bright parts the streaks and the rays
    void spreadLight (juce::OpenGLFrameBuffer& picture, const VisualSettings& s)
    {
        using namespace juce::gl;
        auto into = [] (juce::OpenGLFrameBuffer& b) { b.makeCurrentRenderingTarget(); glViewport (0, 0, b.getWidth(), b.getHeight()); };
        auto& dn = *progs->bloomDown;
        const int n = post.levels;
        const juce::OpenGLFrameBuffer* from = &picture;
        for (int i = 0; i < n; ++i)
        {
            into (post.down[(size_t) i]);
            dn.use();
            bindTexture (0, from->getTextureID()); dn.setUniform ("uTex", 0);
            dn.setUniform ("uStep", 1.0f / (float) from->getWidth(), 1.0f / (float) from->getHeight());
            dn.setUniform ("uFirst", i == 0 ? 1.0f : 0.0f);
            drawQuad (dn);
            from = &post.down[(size_t) i];
        }
        auto& up = *progs->bloomUp;
        for (int i = n - 2; i >= 0; --i)
        {
            const auto& wider = i == n - 2 ? post.down[(size_t) (n - 1)] : post.up[(size_t) (i + 1)];
            into (post.up[(size_t) i]);
            up.use();
            bindTexture (0, post.down[(size_t) i].getTextureID()); up.setUniform ("uTex", 0);
            bindTexture (2, wider.getTextureID()); up.setUniform ("uWide", 2);
            up.setUniform ("uStep", 1.0f / (float) wider.getWidth(), 1.0f / (float) wider.getHeight());
            up.setUniform ("uSpread", 0.55f);
            drawQuad (up);
        }
        const auto& bright = post.down[1];
        if (s.get (vpStreaks) > 0.001f)
        {
            static constexpr float angles[3][3] = { { 0.0f, 0.0f, 0.0f }, { 0.0f, 90.0f, 0.0f }, { 30.0f, 90.0f, 150.0f } };
            static constexpr int counts[3] = { 1, 2, 3 };
            const int shape = juce::jlimit (0, 2, s.choice (vpStreakShape));
            auto smear = [&] (const juce::OpenGLFrameBuffer& src, juce::OpenGLFrameBuffer& dst, float dx, float dy, float cut)
            {
                into (dst);
                progs->streak->use();
                bindTexture (0, src.getTextureID()); progs->streak->setUniform ("uTex", 0);
                progs->streak->setUniform ("uStep", dx / (float) src.getWidth(), dy / (float) src.getHeight());
                progs->streak->setUniform ("uCut", cut);
                drawQuad (*progs->streak);
            };
            for (int d = 0; d < counts[shape]; ++d)
            {
                const float a = juce::degreesToRadians (angles[shape][d]), dx = std::cos (a), dy = std::sin (a);
                const float reach = (float) bright.getHeight() / 135.0f;
                smear (bright, post.line[0], dx * reach, dy * reach, 0.1f);
                if (d == 0) { smear (post.line[0], post.line[2], dx * reach * 6.0f, dy * reach * 6.0f, 0.0f); streakAt = 2; continue; }
                smear (post.line[0], post.line[1], dx * reach * 6.0f, dy * reach * 6.0f, 0.0f);
                const int next = streakAt == 2 ? 3 : 2;
                into (post.line[(size_t) next]);
                progs->add->use();
                bindTexture (0, post.line[(size_t) streakAt].getTextureID()); progs->add->setUniform ("uTex", 0);
                bindTexture (2, post.line[1].getTextureID()); progs->add->setUniform ("uWide", 2);
                drawQuad (*progs->add);
                streakAt = next;
            }
        }
        if (s.get (vpRays) > 0.001f)
        {
            into (post.rays);
            progs->rays->use();
            bindTexture (0, bright.getTextureID()); progs->rays->setUniform ("uTex", 0);
            drawQuad (*progs->rays);
        }
    }

    // Hands the newest picture of the camera to the Camera scene
    void useCamera (juce::OpenGLShaderProgram& p, const VisualSettings& s)
    {
        using namespace juce::gl;
        auto& cam = VisCamera::get();
        const bool allowed = ! offline && (! still || cam.isTest()) && cam.active();
        if (allowed)
        {
            if (progs->camTex == 0)
            {
                glGenTextures (1, &progs->camTex);
                glBindTexture (GL_TEXTURE_2D, progs->camTex);
                glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                progs->camSerial = 0;
            }
            int w = 0, h = 0;
            bindTexture (5, progs->camTex);
            if (cam.fetch (progs->camSerial, progs->camPixels, w, h))
            {
                glActiveTexture (GL_TEXTURE5);
                glTexImage2D (GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, progs->camPixels.data());
                glActiveTexture (GL_TEXTURE0);
                progs->camAspect = (float) w / (float) h;
            }
        }
        p.setUniform ("uCam", 5);
        p.setUniform ("uCamOn", offline ? -1.0f : allowed ? 1.0f : 0.0f);
        p.setUniform ("uCamAspect", progs->camAspect);
        p.setUniform ("uCamStyle", (float) s.choice (vpCamStyle));
        p.setUniform ("uCamMirror", (float) s.choice (vpCamMirror));
    }

    struct Use { int type; float amount; };
    // The filters that do something in this frame, in their order
    static int filtersOn (const VisFrame& f, std::array<Use, kNumVisFilterSlots>& list)
    {
        int count = 0;
        for (int slot = 0; slot < kNumVisFilterSlots; ++slot)
        {
            const int type = f.settings.choice (vpFx1 + slot * 3);
            const float share = f.settings.get (vpFx1Beat + slot * 3);
            const float amount = f.settings.get (vpFx1Amt + slot * 3) * (1.0f - share + share * juce::jmin (1.0f, f.beat * 1.4f));
            if (type > 0 && amount > 0.004f) list[(size_t) count++] = { juce::jmin (type, kNumVisFilters), amount };
        }
        return count;
    }
    // Puts the filters over `picture` (a texture) and leaves the texture of the result in it
    bool applyFilters (const VisFrame& f, const std::array<Use, kNumVisFilterSlots>& list, int count, unsigned& picture)
    {
        using namespace juce::gl;
        const unsigned before = heldValid ? held[1 - heldAt].getTextureID() : picture;
        for (int k = 0; k < count; ++k)
        {
            auto& p = progs->filters[(size_t) (list[(size_t) k].type - 1)];
            if (p == nullptr) p = progs->compile (juce::String (vis::kFilterHead) + vis::filterSource (list[(size_t) k].type) + vis::kFilterTail);
            if (p == nullptr) return false;
            auto& into = k == count - 1 ? held[heldAt] : work[k % 2];   // (the last one is kept: the next frame smears from it)
            into.makeCurrentRenderingTarget();
            glViewport (0, 0, sizeW, sizeH);
            p->use();
            bindTexture (0, picture); p->setUniform ("uTex", 0);
            bindTexture (2, before);  p->setUniform ("uPrev", 2);
            p->setUniform ("uRes", (float) sizeW, (float) sizeH);
            p->setUniform ("uAmt", list[(size_t) k].amount);
            p->setUniform ("uClock", f.clock);
            p->setUniform ("uTick", std::fmod (std::floor (f.clock * 12.0f), 997.0f));
            p->setUniform ("uBeat", f.beat);
            p->setUniform ("uBass", f.bass);
            drawQuad (*p);
            picture = into.getTextureID();
        }
        heldAt = 1 - heldAt;
        heldValid = true;
        return true;
    }
    void restore (unsigned target, int outW, int outH)   // (JUCE draws the components over the picture afterwards)
    {
        using namespace juce::gl;
        glBindFramebuffer (GL_FRAMEBUFFER, target);
        glViewport (0, 0, outW, outH);
        glUseProgram (0);
        for (int unit = 6; unit >= 0; --unit) bindTexture (unit, 0);
        glBindBuffer (GL_ARRAY_BUFFER, 0);
    }

    juce::OpenGLContext* context = nullptr;
    VisPrograms* progs = nullptr;
    Sim sims[3];
    std::array<size_t, 3> simAt { 0, 1, 2 };   // which of them belongs to which layer
    VisPostBuffers post;
    int streakAt = 2;
    juce::OpenGLFrameBuffer layerA, layerB, layerC, echo[2], finished, work[2], held[2];
    int heldAt = 0;
    bool heldValid = false;
    unsigned quad = 0, audio = 0;
    int sizeW = 0, sizeH = 0, current = 0;
    bool clearNext = true;
    juce::String error;
};

#include "VisualCompose.inc"
} // namespace tk
