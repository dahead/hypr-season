#include "Particles.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace season {

    namespace {
        float frand(std::mt19937& rng, float a, float b) {
            return std::uniform_real_distribution<float>(a, b)(rng);
        }

        int targetCount(float winW, float winH, float density) {
            const float area = std::max(1.f, winW * winH);
            const float t    = density * area / 26000.f;
            return static_cast<int>(std::clamp(t, 3.f, 80.f));
        }

        struct SBehavior {
            float vyMin, vyMax;       // logical px / s, vertical velocity (positive = down)
            float vxMin, vxMax;       // base horizontal drift
            float sizeMin, sizeMax;   // logical px
            float swayMin, swayMax;   // sway amplitude (logical px)
            float lifeMin, lifeMax;   // seconds
            bool  upward;             // particles spawn at bottom and rise
        };

        SBehavior behaviorFor(ESeason s) {
            switch (s) {
                case ESeason::Spring: // petals
                    return {25.f,  45.f,  -8.f,   8.f,  4.f, 8.f,  18.f, 32.f,  6.f, 11.f, false};
                case ESeason::Summer: // sun glints
                    return {-20.f, -8.f,  -5.f,   5.f,  2.f, 5.f,   6.f, 14.f,  3.f,  6.f, true};
                case ESeason::Autumn: // leaves
                    return {55.f,  90.f, -22.f,  22.f,  5.f, 10.f, 22.f, 40.f,  4.f,  8.f, false};
                case ESeason::Winter: // snowflakes
                    return {18.f,  38.f,  -6.f,   6.f,  3.f, 7.f,  10.f, 22.f,  6.f, 12.f, false};
            }
            return {25.f, 45.f, -8.f, 8.f, 4.f, 8.f, 18.f, 32.f, 6.f, 11.f, false};
        }

        // small color jitter so particles aren't a single flat color
        CHyprColor jitterColor(const CHyprColor& base, ESeason s, uint8_t kind) {
            float r = base.r, g = base.g, b = base.b, a = base.a;
            switch (s) {
                case ESeason::Autumn:
                    // 4 leaf variants
                    switch (kind & 0x3) {
                        case 0: r = 0.92f; g = 0.55f; b = 0.20f; break; // orange
                        case 1: r = 0.85f; g = 0.30f; b = 0.15f; break; // red
                        case 2: r = 0.55f; g = 0.30f; b = 0.10f; break; // brown
                        case 3: r = 1.00f; g = 0.75f; b = 0.20f; break; // gold
                    }
                    break;
                case ESeason::Spring:
                    switch (kind & 0x3) {
                        case 0: r = 1.00f; g = 0.78f; b = 0.85f; break;
                        case 1: r = 1.00f; g = 0.85f; b = 0.92f; break;
                        case 2: r = 0.90f; g = 0.95f; b = 0.70f; break; // green leaflet
                        case 3: r = 1.00f; g = 0.70f; b = 0.78f; break;
                    }
                    break;
                case ESeason::Summer:
                    switch (kind & 0x3) {
                        case 0: r = 1.00f; g = 0.92f; b = 0.55f; break;
                        case 1: r = 1.00f; g = 0.85f; b = 0.40f; break;
                        case 2: r = 1.00f; g = 0.95f; b = 0.75f; break;
                        case 3: r = 1.00f; g = 0.78f; b = 0.30f; break;
                    }
                    break;
                case ESeason::Winter:
                    // mostly white, slight blue tint variations
                    switch (kind & 0x3) {
                        case 0: r = 0.97f; g = 0.99f; b = 1.00f; break;
                        case 1: r = 0.92f; g = 0.96f; b = 1.00f; break;
                        case 2: r = 1.00f; g = 1.00f; b = 1.00f; break;
                        case 3: r = 0.85f; g = 0.92f; b = 1.00f; break;
                    }
                    break;
            }
            return CHyprColor(r, g, b, a);
        }
    }

    CParticleField::CParticleField(uint64_t seed) : m_rng(static_cast<uint32_t>(seed ^ (seed >> 32))) {
        m_particles.reserve(64);
    }

    void CParticleField::spawn(ESeason s, float winW, float winH) {
        const auto      bh = behaviorFor(s);
        SParticle p{};
        p.x     = frand(m_rng, 0.f, winW);
        p.y     = bh.upward ? winH + 4.f : -frand(m_rng, 0.f, 12.f);
        p.vx    = frand(m_rng, bh.vxMin, bh.vxMax);
        p.vy    = frand(m_rng, bh.vyMin, bh.vyMax);
        p.size  = frand(m_rng, bh.sizeMin, bh.sizeMax);
        p.age   = 0.f;
        p.life  = frand(m_rng, bh.lifeMin, bh.lifeMax);
        p.phase = frand(m_rng, 0.f, 6.2831853f);
        p.sway  = frand(m_rng, bh.swayMin, bh.swayMax);
        p.kind  = static_cast<uint8_t>(m_rng() & 0xff);
        m_particles.push_back(p);
    }

    void CParticleField::step(double dt, float winW, float winH, ESeason s, float density) {
        if (winW < 8 || winH < 8) {
            m_particles.clear();
            return;
        }

        const int  target = targetCount(winW, winH, density);
        const auto bh     = behaviorFor(s);

        // simulate
        for (auto& p : m_particles) {
            p.age += static_cast<float>(dt);
            // sway: position offset from sin(phase + t * w) handled at snapshot,
            // but we still advance vx as base drift.
            p.x  += p.vx * static_cast<float>(dt);
            p.y  += p.vy * static_cast<float>(dt);
        }

        // cull dead
        std::erase_if(m_particles, [&](const SParticle& p) {
            if (p.age >= p.life) return true;
            if (bh.upward) {
                if (p.y < -20.f) return true;
            } else {
                if (p.y > winH + 20.f) return true;
            }
            if (p.x < -40.f || p.x > winW + 40.f) return true;
            return false;
        });

        // spawn
        const int   missing = target - static_cast<int>(m_particles.size());
        if (missing > 0) {
            // smoothly rate-limit spawning so we don't dump 80 particles in one frame
            m_spawnAccum += static_cast<float>(dt) * std::max(2.f, missing * 1.2f);
            while (m_spawnAccum >= 1.f && static_cast<int>(m_particles.size()) < target) {
                spawn(s, winW, winH);
                m_spawnAccum -= 1.f;
            }
        } else {
            m_spawnAccum = 0.f;
        }
    }

    void CParticleField::snapshot(std::vector<SParticleDraw>& out,
                                  const SPalette&             pal,
                                  ESeason                     s,
                                  float                       intensity,
                                  Hyprutils::Math::Vector2D   winOriginPx,
                                  double                      scale,
                                  float                       alphaMul) const {
        out.reserve(out.size() + m_particles.size());

        for (const auto& p : m_particles) {
            // sway: small horizontal sin offset based on phase + age
            const float sway = std::sin(p.phase + p.age * 1.4f) * p.sway;
            const float lx   = p.x + sway;
            const float ly   = p.y;

            // alpha shape: fade in for first 10% of life, fade out for last 25%
            const float u    = std::clamp(p.age / std::max(0.001f, p.life), 0.f, 1.f);
            float       a    = 1.f;
            if (u < 0.10f) a = u / 0.10f;
            if (u > 0.75f) a = 1.f - (u - 0.75f) / 0.25f;

            // summer particles sparkle
            if (s == ESeason::Summer) {
                a *= 0.55f + 0.45f * (0.5f + 0.5f * std::sin(p.phase * 2.0f + p.age * 6.0f));
            }

            // global multipliers
            a *= alphaMul * std::clamp(intensity, 0.f, 1.5f);
            if (a <= 0.01f) continue;

            const CHyprColor base = jitterColor(pal.particle, s, p.kind);
            const float      finalA = std::clamp(a * static_cast<float>(base.a), 0.f, 1.f);
            const CHyprColor col    = base.modifyA(finalA);

            const double sx = winOriginPx.x + lx * scale;
            const double sy = winOriginPx.y + ly * scale;
            const double sw = std::max(1.0, p.size * scale);
            const double sh = sw;

            out.push_back(SParticleDraw{
                .x     = sx - sw * 0.5,
                .y     = sy - sh * 0.5,
                .w     = sw,
                .h     = sh,
                .color = col,
                .round = static_cast<int>(sw * 0.5),
            });
        }
    }

}
