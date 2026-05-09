#pragma once
//
// Per-window particle field. Simulated in window-local logical pixels.
// Every frame the manager calls step(dt). Decorations call snapshot()
// to emit the current state into a vector of draw records, transformed
// into monitor pixel space.
//

#include <cstdint>
#include <random>
#include <vector>

#include <hyprutils/math/Vector2D.hpp>

#include "Season.hpp"

namespace season {

    struct SParticleDraw {
        double     x, y, w, h; // monitor pixel space
        CHyprColor color;
        int        round;
    };

    struct SParticle {
        float   x, y;     // window-local logical px
        float   vx, vy;   // px / s (mostly vy, vx is base drift)
        float   size;     // px (logical)
        float   age;      // s
        float   life;     // s (max lifetime; for fade-in/out shaping)
        float   phase;    // sway phase
        float   sway;     // sway amplitude px
        uint8_t kind;     // 0..3, for color/size variation
    };

    class CParticleField {
      public:
        explicit CParticleField(uint64_t seed);

        // step the simulation forward and (re)spawn to match density target.
        void step(double dt, float winW, float winH, ESeason s, float density);

        // emit current state into draws. winOrigin/scale describe the
        // window's screen-space placement (top-left in monitor pixel space,
        // and the monitor logical->pixel scale factor).
        void snapshot(std::vector<SParticleDraw>& out,
                      const SPalette&             pal,
                      ESeason                     s,
                      float                       intensity,
                      Hyprutils::Math::Vector2D   winOriginPx,
                      double                      scale,
                      float                       alphaMul) const;

        void clear() { m_particles.clear(); }
        std::size_t size() const { return m_particles.size(); }

      private:
        void spawn(ESeason s, float winW, float winH);

        std::vector<SParticle> m_particles;
        std::mt19937           m_rng;
        float                  m_spawnAccum = 0.f;
    };

}
