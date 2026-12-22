/*
 * sst-basic-blocks - an open source library of core audio utilities
 * built by Surge Synth Team.
 *
 * Provides a collection of tools useful on the audio thread for blocks,
 * modulation, etc... or useful for adapting code to multiple environments.
 *
 * Copyright 2023, various authors, as described in the GitHub
 * transaction log. Parts of this code are derived from similar
 * functions original in Surge or ShortCircuit.
 *
 * sst-basic-blocks is released under the GNU General Public Licence v3
 * or later (GPL-3.0-or-later). The license is found in the "LICENSE"
 * file in the root of this repository, or at
 * https://www.gnu.org/licenses/gpl-3.0.en.html.
 *
 * A very small number of explicitly chosen header files can also be
 * used in an MIT/BSD context. Please see the README.md file in this
 * repo or the comments in the individual files. Only headers with an
 * explicit mention that they are dual licensed may be copied and reused
 * outside the GPL3 terms.
 *
 * All source in sst-basic-blocks available at
 * https://github.com/surge-synthesizer/sst-basic-blocks
 */

#include "catch2.hpp"
#include "sst/basic-blocks/simd/setup.h"
#include <cmath>
#include <array>
#include <tuple>
#include <iostream>
#include <limits>

#include "sst/basic-blocks/dsp/BlockInterpolators.h"
#include "sst/basic-blocks/dsp/QuadratureOscillators.h"
#include "sst/basic-blocks/dsp/LanczosResampler.h"
#include "sst/basic-blocks/dsp/HilbertTransform.h"
#include "sst/basic-blocks/dsp/FastMath.h"
#include "sst/basic-blocks/dsp/Clippers.h"
#include "sst/basic-blocks/dsp/Lag.h"
#include "sst/basic-blocks/dsp/LagCollection.h"
#include "sst/basic-blocks/mechanics/block-ops.h"
#include "sst/basic-blocks/tables/SincTableProvider.h"
#include "sst/basic-blocks/dsp/SSESincDelayLine.h"
#include "sst/basic-blocks/dsp/OnePoles.h"
#include "sst/basic-blocks/dsp/FollowSlewAndSmooth.h"
#include "sst/basic-blocks/dsp/OscillatorDriftUnisonCharacter.h"
#include "sst/basic-blocks/dsp/EllipticBlepOscillators.h"

TEST_CASE("lipol_sse basic", "[dsp]")
{
    SECTION("Block Size 16")
    {
        constexpr int bs{16};
        auto lip = sst::basic_blocks::dsp::lipol_sse<bs, false>();

        float where alignas(16)[bs];
        lip.set_target_instant(0.2);
        auto prev = 0.2;
        for (const auto &t : {0.6, 0.2, 0.4})
        {
            lip.set_target(t);
            lip.store_block(where);
            for (int i = 0; i < bs; i++)
            {
                REQUIRE(where[i] == Approx(prev + (t - prev) / bs * (i + 1)).margin(1e-5));
            }
            prev = t;
        }
    }

    SECTION("Block Size with FirstRun")
    {
        constexpr int bs{16};
        auto lip = sst::basic_blocks::dsp::lipol_sse<bs, true>();

        float where alignas(16)[bs];
        auto prev = 0.2;
        for (const auto &t : {0.2, 0.6, 0.2, 0.4})
        {
            lip.set_target(t);
            lip.store_block(where);
            for (int i = 0; i < bs; i++)
            {
                REQUIRE(where[i] == Approx(prev + (t - prev) / bs * (i + 1)).margin(1e-5));
            }
            prev = t;
        }
    }

    SECTION("Block Size without FirstRun starts at 0")
    {
        constexpr int bs{16};
        auto lip = sst::basic_blocks::dsp::lipol_sse<bs, false>();

        float where alignas(16)[bs];
        auto prev = 0.0;
        for (const auto &t : {0.2, 0.6, 0.2, 0.4})
        {
            lip.set_target(t);
            lip.store_block(where);
            for (int i = 0; i < bs; i++)
            {
                REQUIRE(where[i] == Approx(prev + (t - prev) / bs * (i + 1)).margin(1e-5));
            }
            prev = t;
        }
    }

    SECTION("Block Size 32")
    {
        constexpr int bs{32};
        auto lip = sst::basic_blocks::dsp::lipol_sse<bs, false>();

        float where alignas(16)[bs];
        lip.set_target_instant(0.2);
        auto prev = 0.2;
        for (const auto &t : {0.6, 0.2, 0.4})
        {
            lip.set_target(t);
            lip.store_block(where);
            for (int i = 0; i < bs; i++)
            {
                REQUIRE(where[i] == Approx(prev + (t - prev) / bs * (i + 1)).margin(1e-5));
            }
            prev = t;
        }
    }

    SECTION("Block Size 8")
    {
        constexpr int bs{8};
        auto lip = sst::basic_blocks::dsp::lipol_sse<bs, false>();

        float where alignas(16)[bs];
        lip.set_target_instant(0.2);
        auto prev = 0.2;
        for (const auto &t : {0.6, 0.2, 0.4})
        {
            lip.set_target(t);
            lip.store_block(where);
            for (int i = 0; i < bs; i++)
            {
                REQUIRE(where[i] == Approx(prev + (t - prev) / bs * (i + 1)).margin(1e-5));
            }
            prev = t;
        }
    }
}

TEST_CASE("SimpleLerp", "[dsp]")
{
    using sst::basic_blocks::dsp::SimpleLerp;

    SECTION("fill ramps start->end with the end-of-block convention")
    {
        constexpr int bs{16};
        const float start{0.2f}, end{0.6f};
        float where alignas(16)[bs];
        SimpleLerp<bs>::fill(start, end, where);
        for (int i = 0; i < bs; ++i)
            REQUIRE(where[i] == Approx(start + (end - start) / bs * (i + 1)).margin(1e-5));
        REQUIRE(where[bs - 1] == Approx(end).margin(1e-5)); // last sample lands on end
    }

    SECTION("fill works for a non-power-of-two block")
    {
        constexpr int bs{6};
        const float start{-0.3f}, end{0.9f};
        float where alignas(16)[bs];
        SimpleLerp<bs>::fill(start, end, where);
        for (int i = 0; i < bs; ++i)
            REQUIRE(where[i] == Approx(start + (end - start) / bs * (i + 1)).margin(1e-5));
    }

    SECTION("multiplyAccumulate adds ramp*src into dst")
    {
        constexpr int bs{32};
        const float start{0.1f}, end{0.7f};
        float src alignas(16)[bs], dst alignas(16)[bs], seed alignas(16)[bs];
        for (int i = 0; i < bs; ++i)
        {
            src[i] = std::sin(i * 0.2 * M_PI);
            seed[i] = 0.01f * i - 0.1f; // pre-existing content it must accumulate onto
            dst[i] = seed[i];
        }
        SimpleLerp<bs>::multiplyAccumulate(start, end, src, dst);
        for (int i = 0; i < bs; ++i)
        {
            auto ramp = start + (end - start) / bs * (i + 1);
            REQUIRE(dst[i] == Approx(seed[i] + ramp * src[i]).margin(1e-5));
        }
    }

    SECTION("multiply writes ramp*src into dst (no accumulate)")
    {
        constexpr int bs{8};
        const float start{0.2f}, end{0.6f};
        float src alignas(16)[bs], dst alignas(16)[bs];
        for (int i = 0; i < bs; ++i)
        {
            src[i] = std::sin(i * 0.2 * M_PI);
            dst[i] = 12345.f; // overwritten, not accumulated
        }
        SimpleLerp<bs>::multiply(start, end, src, dst);
        for (int i = 0; i < bs; ++i)
        {
            auto ramp = start + (end - start) / bs * (i + 1);
            REQUIRE(dst[i] == Approx(ramp * src[i]).margin(1e-5));
        }
    }

    SECTION("a flat ramp is a plain constant scale (steady-state identity)")
    {
        // start == end must reduce to a scalar multiply — the property the block-rate mixer relies
        // on so a constant parameter renders identically to the pre-lerp code.
        constexpr int bs{16};
        const float level{0.42f};
        float src alignas(16)[bs], dst alignas(16)[bs], line alignas(16)[bs];
        for (int i = 0; i < bs; ++i)
        {
            src[i] = std::sin(i * 0.37);
            dst[i] = 0.f;
        }
        SimpleLerp<bs>::fill(level, level, line);
        SimpleLerp<bs>::multiplyAccumulate(level, level, src, dst);
        for (int i = 0; i < bs; ++i)
        {
            REQUIRE(line[i] == Approx(level).margin(1e-6));         // ramp is flat
            REQUIRE(dst[i] == Approx(level * src[i]).margin(1e-6)); // == plain scalar multiply
        }
    }
}

TEST_CASE("lipol_sse multiply_block", "[dsp]")
{
    SECTION("Block Size 16")
    {
        constexpr int bs{16};
        auto lip = sst::basic_blocks::dsp::lipol_sse<bs, false>();

        lip.set_target_instant(0.2);
        lip.set_target(0.6);
        float f alignas(16)[bs], r alignas(16)[bs];
        for (int i = 0; i < bs; ++i)
        {
            f[i] = std::sin(i * 0.2 * M_PI);
        }
        lip.multiply_block_to(f, r);
        for (int i = 0; i < bs; i++)
        {
            auto x = (0.2 + (0.6 - 0.2) / bs * (i + 1)) * f[i];
            REQUIRE(x == Approx(r[i]).margin(1e-5));
        }
    }
}

TEST_CASE("lipol_sse fade_block", "[dsp]")
{
    SECTION("Block Size 16")
    {
        constexpr int bs{16};
        auto lip = sst::basic_blocks::dsp::lipol_sse<bs, false>();

        lip.set_target_instant(0.2);
        lip.set_target(0.6);
        float f alignas(16)[bs], g alignas(16)[bs], r alignas(16)[bs];
        for (int i = 0; i < bs; ++i)
        {
            f[i] = std::sin(i * 0.2 * M_PI);
            g[i] = std::cos(i * 0.3 * M_PI);
        }
        lip.fade_blocks(f, g, r);
        for (int i = 0; i < bs; i++)
        {
            auto cx = (0.2 + (0.6 - 0.2) / bs * (i + 1));
            auto rx = f[i] * (1 - cx) + g[i] * cx;
            REQUIRE(rx == Approx(r[i]).margin(1e-5));
        }
    }
}

TEST_CASE("Quadrature Oscillator", "[dsp]")
{
    for (const auto omega : {0.04, 0.12, 0.43, 0.97})
    {
        DYNAMIC_SECTION("Vicanek Quadrature omega=" << omega)
        {
            auto q = sst::basic_blocks::dsp::QuadratureOscillator();

            float p0 = 0;
            q.setRate(omega);
            for (int i = 0; i < 200; ++i)
            {
                REQUIRE(q.v == Approx(sin(p0)).margin(1e-3));
                REQUIRE(q.u == Approx(cos(p0)).margin(1e-3));

                q.step();
                p0 += omega;
            }
        }
    }
}

TEST_CASE("Surge Quadrature Oscillator", "[dsp]")
{
    for (const auto omega : {0.04, 0.12, 0.43, 0.97})
    {
        DYNAMIC_SECTION("Surge Quadrature omega=" << omega)
        {
            auto q = sst::basic_blocks::dsp::SurgeQuadrOsc();

            float p0 = 0;
            q.setRate(omega);
            for (int i = 0; i < 200; ++i)
            {
                REQUIRE(q.r == Approx(sin(p0)).margin(1e-3));
                REQUIRE(q.i == Approx(-cos(p0)).margin(1e-3));

                q.step();
                p0 += omega;
            }
        }
    }
}

TEST_CASE("Ramped Surge Quadrature Oscillator", "[dsp]")
{
    static constexpr int bs{32};

    SECTION("Matches SurgeQuadrOsc at a constant rate")
    {
        for (const auto omega : {0.04, 0.12, 0.43, 0.97})
        {
            auto q = sst::basic_blocks::dsp::SurgeQuadrOsc();
            auto qr = sst::basic_blocks::dsp::SurgeQuadrOscRamped<float, bs>();

            q.set_phase(0.3);
            qr.set_phase(0.3);

            for (int b = 0; b < 20; ++b)
            {
                q.set_rate(omega);
                qr.set_rate(omega);

                for (int s = 0; s < bs; ++s)
                {
                    q.process();
                    qr.process();
                    // Not ==, since a compiler which contracts to fused multiply-adds (such as GCC
                    // with FMA available) may contract the two implementations differently
                    REQUIRE(qr.r == Approx(q.r).margin(1e-4));
                    REQUIRE(qr.i == Approx(q.i).margin(1e-4));
                }
            }
        }
    }

    SECTION("Ramps the rate but lands on the stepped phase at each block boundary")
    {
        auto q = sst::basic_blocks::dsp::SurgeQuadrOsc();
        auto qr = sst::basic_blocks::dsp::SurgeQuadrOscRamped<float, bs>();

        q.set_phase(0);
        qr.set_phase(0);

        for (int b = 0; b < 200; ++b)
        {
            // sweep up and down, with occasional large jumps
            float omega = 0.3 + 0.25 * sin(b * 0.05) + ((b % 37 == 0) ? 1.5 : 0);
            q.set_rate(omega);
            qr.set_rate(omega);

            float maxDeviation{0};
            for (int s = 0; s < bs; ++s)
            {
                q.process();
                qr.process();
                maxDeviation = std::max(maxDeviation, std::fabs(qr.r - q.r));
            }

            // amplitude is preserved, and the phase agrees again at the end of the block
            REQUIRE(qr.r * qr.r + qr.i * qr.i == Approx(1).margin(1e-3));
            REQUIRE(qr.r == Approx(q.r).margin(1e-3));
            REQUIRE(qr.i == Approx(q.i).margin(1e-3));

            // and within the block it actually followed a different, ramped, path
            if (b > 0 && b % 37 == 0)
                REQUIRE(maxDeviation > 1e-2);
        }
    }
}

TEST_CASE("LanczosResampler", "[dsp]")
{
    SECTION("Input Initializes to Zero")
    {
        sst::basic_blocks::dsp::LanczosResampler<32> lr(48000, 88100);
        auto bs = lr.BUFFER_SZ;
        for (int i = 0; i < 2 * bs; ++i)
        {
            REQUIRE(lr.input[0][i] == 0.f);
            REQUIRE(lr.input[1][i] == 0.f);
        }
    }

    SECTION("Can Interpolate Sine")
    {
        sst::basic_blocks::dsp::LanczosResampler<32> lr(48000, 88100);

        // plot 'lancos_raw.csv' using 1:2 with lines, 'lancos_samp.csv' using 1:2 with lines
        int points = 1000;
        double dp = 1.0 / 370;
        float phase = 0;
        for (auto i = 0; i < points; ++i)
        {
            auto obsS = std::sin(phase * 2.0 * M_PI);
            auto obsR = phase * 2 - 1;
            phase += dp;
            if (phase > 1)
                phase -= 1;
            lr.push(obsS, obsR);
        }

        float outBlock alignas(16)[64], outBlockR alignas(16)[64];
        int gen;
        dp /= 88100.0 / 48000.0;

        phase = 0;
        while ((gen = lr.populateNext(outBlock, outBlockR, 64)) > 0)
        {
            for (int i = 0; i < gen; ++i)
            {
                auto d = outBlock[i] - std::sin(phase * 2.0 * M_PI);
                REQUIRE(fabs(d) < 0.025);
                phase += dp;
            }
        }
    }

    SECTION("441 / 48 up down")
    {
        sst::basic_blocks::dsp::LanczosResampler<32> lUp(44100, 48000);
        sst::basic_blocks::dsp::LanczosResampler<32> lDn(48000, 44100);

        // plot 'lancos_raw.csv' using 1:2 with lines, 'lancos_samp.csv' using 1:2 with lines
        int points = lUp.BUFFER_SZ - 400;
        double dp = 1.0 / 370;
        float phase = 0;
        for (auto i = 0; i < points; ++i)
        {
            auto obsS = std::sin(phase * 2.0 * M_PI);
            auto obsR = phase * 2 - 1;
            phase += dp;
            if (phase > 1)
                phase -= 1;
            lUp.push(obsS, obsR);
        }

        std::cout << lUp.inputsRequiredToGenerateOutputs(1) << std::endl;
        while (lUp.inputsRequiredToGenerateOutputs(1) <= 0)
        {
            float L, R;
            lUp.populateNext(&L, &R, 1);
            lDn.push(L, R);
        }

        phase = 0;
        int spool{0};
        float diff{0};
        float maxDiff{0};
        for (auto i = 0; i < points - 80; ++i)
        {
            float L, R;
            lDn.populateNext(&L, &R, 1);

            if (spool > 10)
            {
                auto expL = std::sin((phase - 2 * dp) * 2.0 * M_PI);

                diff += fabs(expL - L);
                maxDiff = std::max((float)fabs(expL - L), maxDiff);
            }
            spool++;
            phase += dp;
        }
        REQUIRE(diff / (points - 80) < 1e-2);
        REQUIRE(maxDiff < 0.015);
    }
}

TEST_CASE("Check FastMath Functions", "[dsp]")
{
    SECTION("Clamp to -PI,PI")
    {
        for (float f = -2132.7; f < 37424.3; f += 0.741)
        {
            float q = sst::basic_blocks::dsp::clampToPiRange(f);
            INFO("Clamping " << f << " to " << q);
            REQUIRE(q > -M_PI);
            REQUIRE(q < M_PI);
        }
    }

    SECTION("fastSin and fastCos in range -PI, PI")
    {
        float sds = 0, md = 0;
        int nsamp = 100000;
        for (int i = 0; i < nsamp; ++i)
        {
            float p = 2.f * M_PI * rand() / RAND_MAX - M_PI;
            float cp = std::cos(p);
            float sp = std::sin(p);
            float fcp = sst::basic_blocks::dsp::fastcos(p);
            float fsp = sst::basic_blocks::dsp::fastsin(p);

            float cd = fabs(cp - fcp);
            float sd = fabs(sp - fsp);
            if (cd > md)
                md = cd;
            if (sd > md)
                md = sd;
            sds += cd * cd + sd * sd;
        }
        sds = sqrt(sds) / nsamp;
        REQUIRE(md < 1e-4);
        REQUIRE(sds < 1e-6);
    }

    SECTION("fastSin and fastCos in range -10*PI, 10*PI with clampRange")
    {
        float sds = 0, md = 0;
        int nsamp = 100000;
        for (int i = 0; i < nsamp; ++i)
        {
            float p = 2.f * M_PI * rand() / RAND_MAX - M_PI;
            p *= 10;
            p = sst::basic_blocks::dsp::clampToPiRange(p);
            float cp = std::cos(p);
            float sp = std::sin(p);
            float fcp = sst::basic_blocks::dsp::fastcos(p);
            float fsp = sst::basic_blocks::dsp::fastsin(p);

            float cd = fabs(cp - fcp);
            float sd = fabs(sp - fsp);
            if (cd > md)
                md = cd;
            if (sd > md)
                md = sd;
            sds += cd * cd + sd * sd;
        }
        sds = sqrt(sds) / nsamp;
        REQUIRE(md < 1e-4);
        REQUIRE(sds < 1e-6);
    }

    SECTION("fastSin and fastCos in range -100*PI, 100*PI with clampRange")
    {
        float sds = 0, md = 0;
        int nsamp = 100000;
        for (int i = 0; i < nsamp; ++i)
        {
            float p = 2.f * M_PI * rand() / RAND_MAX - M_PI;
            p *= 100;
            p = sst::basic_blocks::dsp::clampToPiRange(p);
            float cp = std::cos(p);
            float sp = std::sin(p);
            float fcp = sst::basic_blocks::dsp::fastcos(p);
            float fsp = sst::basic_blocks::dsp::fastsin(p);

            float cd = fabs(cp - fcp);
            float sd = fabs(sp - fsp);
            if (cd > md)
                md = cd;
            if (sd > md)
                md = sd;
            sds += cd * cd + sd * sd;
        }
        sds = sqrt(sds) / nsamp;
        REQUIRE(md < 1e-4);
        REQUIRE(sds < 1e-6);
    }

    SECTION("fastTanh and fastTanhSSE")
    {
        for (float x = -4.9; x < 4.9; x += 0.02)
        {
            INFO("Testing unclamped at " << x);
            auto q = SIMD_MM(set_ps1)(x);
            auto r = sst::basic_blocks::dsp::fasttanhSSE(q);
            auto rn = tanh(x);
            auto rd = sst::basic_blocks::dsp::fasttanh(x);
            union
            {
                SIMD_M128 v;
                float a[4];
            } U;
            U.v = r;
            REQUIRE(U.a[0] == Approx(rn).epsilon(1e-4));
            REQUIRE(rd == Approx(rn).epsilon(1e-4));
        }

        for (float x = -10; x < 10; x += 0.02)
        {
            INFO("Testing clamped at " << x);
            auto q = SIMD_MM(set_ps1)(x);
            auto r = sst::basic_blocks::dsp::fasttanhSSEclamped(q);
            auto cn = tanh(x);
            union
            {
                SIMD_M128 v;
                float a[4];
            } U;
            U.v = r;
            REQUIRE(U.a[0] == Approx(cn).epsilon(5e-4));
        }
    }

    SECTION("fasttan and fasttanSSE")
    {
        // need to bump start point slightly, fasttan is only valid just after -PI/2
        for (float x = -M_PI / 2.0 + 0.001; x < M_PI / 2.0; x += 0.02)
        {
            INFO("Testing fasttan at " << x);
            auto rn = tanf(x);
            auto rd = sst::basic_blocks::dsp::fasttan(x);
            REQUIRE(rd == Approx(rn).epsilon(1e-4));
        }

        // need to bump start point slightly, fasttan is only valid just after -PI/2
        for (float x = -M_PI / 2.0 + 0.001; x < M_PI / 2.0; x += 0.08)
        {
            float r alignas(16)[4], tv alignas(16)[4], res alignas(16)[4];
            for (int i = 0; i < 4; ++i)
            {
                r[i] = x + 0.02 * i;
                tv[i] = tanf(r[i]);
            }

            INFO("Testing fasttanSSE at " << r[0] << " " << r[1] << " " << r[2] << " " << r[3]);
            auto xsse = SIMD_MM(load_ps)(r);
            auto rsse = sst::basic_blocks::dsp::fasttanSSE(xsse);
            SIMD_MM(store_ps)(res, rsse);

            for (int i = 0; i < 4; ++i)
                REQUIRE(res[i] == Approx(tv[i]).epsilon(1e-4));
        }
    }

    SECTION("fastexp and fastexpSSE")
    {
        for (float x = -3.9; x < 2.9; x += 0.02)
        {
            INFO("Testing fastexp at " << x);
            auto q = SIMD_MM(set_ps1)(x);
            auto r = sst::basic_blocks::dsp::fastexpSSE(q);
            auto rn = exp(x);
            auto rd = sst::basic_blocks::dsp::fastexp(x);
            union
            {
                SIMD_M128 v;
                float a[4];
            } U;
            U.v = r;

            if (x < 0)
            {
                REQUIRE(U.a[0] == Approx(rn).margin(1e-3));
                REQUIRE(rd == Approx(rn).margin(1e-3));
            }
            else
            {
                REQUIRE(U.a[0] == Approx(rn).epsilon(1e-3));
                REQUIRE(rd == Approx(rn).epsilon(1e-3));
            }
        }
    }

    SECTION("fastSine and fastSinSSE")
    {
        for (float x = -3.14; x < 3.14; x += 0.02)
        {
            INFO("Testing unclamped at " << x);
            auto q = SIMD_MM(set_ps1)(x);
            auto r = sst::basic_blocks::dsp::fastsinSSE(q);
            auto rn = sin(x);
            auto rd = sst::basic_blocks::dsp::fastsin(x);
            union
            {
                SIMD_M128 v;
                float a[4];
            } U;
            U.v = r;
            REQUIRE(U.a[0] == Approx(rn).margin(1e-4));
            REQUIRE(rd == Approx(rn).margin(1e-4));
            REQUIRE(U.a[0] == Approx(rd).margin(1e-6));
        }
    }

    SECTION("fastCos and fastCosSSE")
    {
        for (float x = -3.14; x < 3.14; x += 0.02)
        {
            INFO("Testing unclamped at " << x);
            auto q = SIMD_MM(set_ps1)(x);
            auto r = sst::basic_blocks::dsp::fastcosSSE(q);
            auto rn = cos(x);
            auto rd = sst::basic_blocks::dsp::fastcos(x);
            union
            {
                SIMD_M128 v;
                float a[4];
            } U;
            U.v = r;
            REQUIRE(U.a[0] == Approx(rn).margin(1e-4));
            REQUIRE(rd == Approx(rn).margin(1e-4));
            REQUIRE(U.a[0] == Approx(rd).margin(1e-6));
        }
    }

    SECTION("Clamp to -PI,PI SSE")
    {
        for (float f = -800.7; f < 816.4; f += 0.245)
        {
            auto fs = SIMD_MM(set_ps1)(f);

            auto q = sst::basic_blocks::dsp::clampToPiRangeSSE(fs);
            union
            {
                SIMD_M128 v;
                float a[4];
            } U;
            U.v = q;
            for (int s = 0; s < 4; ++s)
            {
                REQUIRE(U.a[s] == Approx(sst::basic_blocks::dsp::clampToPiRange(f)).margin(1e-4));
            }
        }
    }
}

TEST_CASE("SoftClip", "[dsp]")
{
    float r alignas(16)[4];
    r[0] = -1.6;
    r[1] = -0.8;
    r[2] = 0.6;
    r[3] = 1.7;

    auto v = SIMD_MM(load_ps)(r);
    auto c = sst::basic_blocks::dsp::softclip_ps(v);
    SIMD_MM(store_ps)(r, c);
    REQUIRE(r[0] == Approx(-1.0).margin(0.0001));
    REQUIRE(r[1] == Approx(-0.8 - 4.f / 27.f * pow(-0.8, 3)).margin(0.0001));
    REQUIRE(r[2] == Approx(0.6 - 4.f / 27.f * pow(0.6, 3)).margin(0.0001));
    REQUIRE(r[3] == Approx(1.0).margin(0.0001));
}

TEST_CASE("SoftClip Block", "[dsp]")
{
    float r alignas(16)[32], q alignas(16)[32], h alignas(16)[32], h8 alignas(16)[32],
        t7 alignas(16)[32];
    for (int i = 0; i < 32; ++i)
    {
        r[i] = rand() * 20.4 / RAND_MAX - 10.0;
    }
    sst::basic_blocks::mechanics::copy_from_to<32>(r, q);
    sst::basic_blocks::mechanics::copy_from_to<32>(r, h);
    sst::basic_blocks::mechanics::copy_from_to<32>(r, h8);
    sst::basic_blocks::mechanics::copy_from_to<32>(r, t7);

    sst::basic_blocks::dsp::softclip_block<32>(q);
    sst::basic_blocks::dsp::hardclip_block<32>(h);
    sst::basic_blocks::dsp::hardclip_block8<32>(h8);
    sst::basic_blocks::dsp::tanh7_block<32>(t7);
    for (int i = 0; i < 32; ++i)
    {
        auto sci = std::clamp(r[i], -1.5f, 1.5f);
        auto sc = sci - 4.0 / 27.0 * sci * sci * sci;
        auto hc = std::clamp(r[i], -1.f, 1.f);
        auto hc8 = std::clamp(r[i], -8.f, 8.f);
        REQUIRE(q[i] == Approx(sc).margin(0.00001));
        REQUIRE(h[i] == Approx(hc).margin(0.00001));
        REQUIRE(h8[i] == Approx(hc8).margin(0.00001));
        REQUIRE(t7[i] >= -1);
        REQUIRE(t7[i] <= 1);
    }
}

TEST_CASE("HardClip Block Limit", "[dsp]")
{
    SECTION("Limit Defaults To One And Is Configurable")
    {
        float d alignas(16)[32], c alignas(16)[32];

        for (int i = 0; i < 32; ++i)
        {
            d[i] = rand() * 20.4 / RAND_MAX - 10.0;
            c[i] = d[i];
        }

        sst::basic_blocks::dsp::hardclip_block<32>(d);
        sst::basic_blocks::dsp::hardclip_block<32>(c, 2.7f);

        for (int i = 0; i < 32; ++i)
        {
            REQUIRE(d[i] == Approx(std::clamp(d[i], -1.f, 1.f)).margin(0.00001));
            REQUIRE(c[i] == Approx(std::clamp(c[i], -2.7f, 2.7f)).margin(0.00001));
        }
    }

    SECTION("Non Finite Input Lands On The Limit")
    {
        auto inf = std::numeric_limits<float>::infinity();
        float v alignas(16)[4] = {std::numeric_limits<float>::quiet_NaN(), inf, -inf, 0.25f};

        sst::basic_blocks::dsp::hardclip_block<4>(v, 2.f);

        REQUIRE(v[0] == 2.f);
        REQUIRE(v[1] == 2.f);
        REQUIRE(v[2] == -2.f);
        REQUIRE(v[3] == 0.25f);
    }

    SECTION("The Eight Variant Still Clips To Eight")
    {
        float v alignas(16)[4] = {9.f, -9.f, 7.5f, std::numeric_limits<float>::quiet_NaN()};

        sst::basic_blocks::dsp::hardclip_block8<4>(v);

        REQUIRE(v[0] == 8.f);
        REQUIRE(v[1] == -8.f);
        REQUIRE(v[2] == 7.5f);
        REQUIRE(v[3] == 8.f);
    }
}

TEST_CASE("Sinc Delay Line", "[dsp]")
{ // This requires SurgeStorate to initialize its tables.
    // Easiest way to do that is to just make a surge
    SECTION("Test Constants")
    {
        float val = 1.324;
        sst::basic_blocks::tables::SurgeSincTableProvider st;
        sst::basic_blocks::dsp::SSESincDelayLine<4096> dl4096(st.sinctable);

        for (int i = 0; i < 10000; ++i)
        {
            dl4096.write(val);
        }
        for (int i = 0; i < 20000; ++i)
        {
            INFO("Iteration " << i);
            float a = dl4096.read(174.3);
            float b = dl4096.read(1732.4);
            float c = dl4096.read(3987.2);
            float d = dl4096.read(256.0);

            REQUIRE(a == Approx(val).margin(1e-3));
            REQUIRE(b == Approx(val).margin(1e-3));
            REQUIRE(c == Approx(val).margin(1e-3));
            REQUIRE(d == Approx(val).margin(1e-3));

            dl4096.write(val);
        }
    }

    SECTION("Test Ramp")
    {
        float val = 0;
        float dRamp = 0.01;
        sst::basic_blocks::tables::SurgeSincTableProvider st;
        sst::basic_blocks::dsp::SSESincDelayLine<4096> dl4096(st.sinctable);

        for (int i = 0; i < 10000; ++i)
        {
            dl4096.write(val);
            val += dRamp;
        }
        for (int i = 0; i < 20000; ++i)
        {
            INFO("Iteration " << i);
            float a = dl4096.read(174.3);
            float b = dl4096.read(1732.4);
            float c = dl4096.read(3987.2);
            float d = dl4096.read(256.0);

            auto cval = val - dRamp;

            REQUIRE(a == Approx(cval - 174.3 * dRamp).epsilon(1e-3));
            REQUIRE(b == Approx(cval - 1732.4 * dRamp).epsilon(1e-3));
            REQUIRE(c == Approx(cval - 3987.2 * dRamp).epsilon(1e-3));
            REQUIRE(d == Approx(cval - 256.0 * dRamp).epsilon(1e-3));

            float aL = dl4096.readLinear(174.3);
            float bL = dl4096.readLinear(1732.4);
            float cL = dl4096.readLinear(3987.2);
            float dL = dl4096.readLinear(256.0);

            REQUIRE(aL == Approx(cval - 174.3 * dRamp).epsilon(1e-3));
            REQUIRE(bL == Approx(cval - 1732.4 * dRamp).epsilon(1e-3));
            REQUIRE(cL == Approx(cval - 3987.2 * dRamp).epsilon(1e-3));
            REQUIRE(dL == Approx(cval - 256.0 * dRamp).epsilon(1e-3));

            dl4096.write(val);
            val += dRamp;
        }
    }

#if 0
// This prints output I used for debugging
    SECTION( "Generate Output" )
    {
        float dRamp = 0.01;
        SSESincDelayLine<4096> dl4096;

        float v = 0;
        int nsamp = 500;
        for( int i=0; i<nsamp; ++i )
        {
            dl4096.write(v);
            v += dRamp;
        }

        for( int i=100; i<300; ++i )
        {
            auto bi = dl4096.buffer[i];
            auto off = nsamp - i;
            auto bsv = dl4096.read(off - 1);
            auto bsl = dl4096.readLinear(off);

            auto bsvh = dl4096.read(off - 1 - 0.5);
            auto bslh = dl4096.readLinear(off - 0.0 );
            std::cout << off << ", " << bi << ", " << bsv
                      << ", " << bsl << ", " << bi -bsv << ", " << bi-bsl
                      << ", " << bslh << ", " << bi - bslh << std::endl;

            for( int q=0; q<111; ++q )
            {
                std::cout << " " << q << " "
                          << ( dl4096.read(off - q * 0.1) - bi ) / dRamp
                          << " " << ( dl4096.readLinear(off - q * 0.1) - bi ) / dRamp
                          << std::endl;
            }
        }
    }
#endif
}

TEST_CASE("Sinc Interpolator", "[dsp]")
{
    SECTION("Ramp from Zero")
    {
        static constexpr size_t np{1000},
            off{sst::basic_blocks::tables::SurgeSincTableProvider::FIRipol_N};
        float buffer[np + 2 * off];
        memset(buffer, 0, sizeof(buffer));
        for (int i = 0; i < np; ++i)
        {
            buffer[i + off] = i * 1.0 / np;
        }

        sst::basic_blocks::tables::SurgeSincTableProvider st;
        sst::basic_blocks::dsp::SSESincInterpolater<1> si(st, buffer, np + 2 * off);

        for (int i = 5; i < np - 5; ++i)
        {
            int nFracs{7};
            for (auto frac = 0; frac < nFracs; ++frac)
            {
                auto ffrac = frac * 1.0 / (nFracs);
                INFO("i=" << i << " ffrac=" << ffrac);
                REQUIRE(si.read(i + ffrac) == Approx((i + ffrac) * 1.0 / np).margin(5e-2));
                REQUIRE(si.readLinear(i + ffrac) == Approx((i + ffrac) * 1.0 / np).margin(5e-2));
                if (frac == 0)
                    REQUIRE(si.readZOH(i + ffrac) == Approx((i + ffrac) * 1.0 / np).margin(5e-2));
            }
        }
    }

    SECTION("Stride Data")
    {
        static constexpr size_t np{1000},
            off{sst::basic_blocks::tables::SurgeSincTableProvider::FIRipol_N};
        float buffer[2 * (np + 2 * off)];
        memset(buffer, 0, sizeof(buffer));

        auto dS = 2.0 * M_PI / np;

        for (int i = 0; i < np; ++i)
        {
            buffer[2 * (i + off)] = std::sin(i * dS);
            buffer[2 * (i + off) + 1] = std::cos(i * dS);
        }

        sst::basic_blocks::tables::SurgeSincTableProvider st;
        sst::basic_blocks::dsp::SSESincInterpolater<2> si(st, buffer, np + 2 * off);
        sst::basic_blocks::dsp::SSESincInterpolater<2> ci(st, buffer + 1, np + 2 * off);

        for (int i = 10; i < np - 10; ++i)
        {
            int nFracs{7};
            for (auto frac = 0; frac < nFracs; ++frac)
            {
                auto ffrac = frac * 1.0 / (nFracs);

                auto siVal = si.read(i + ffrac);
                auto siAns = std::sin((i + ffrac) * dS);
                auto ciVal = ci.read(i + ffrac);
                auto ciAns = std::cos((i + ffrac) * dS);
                REQUIRE(siVal == Approx(siAns).margin(1e-3));
                REQUIRE(ciVal == Approx(ciAns).margin(1e-3));

                if (frac == 0)
                {
                    REQUIRE(si.readLinear(i) == Approx(siAns).margin(1e-5));
                    REQUIRE(si.readZOH(i) == Approx(siAns).margin(1e-5));
                    REQUIRE(ci.readLinear(i) == Approx(ciAns).margin(1e-5));
                    REQUIRE(ci.readZOH(i) == Approx(ciAns).margin(1e-5));
                }
            }
        }
    }
}

TEST_CASE("lipol_ps class", "[dsp]")
{
    using lipol_ps = sst::basic_blocks::dsp::lipol_sse<64, false>;
    lipol_ps mypol;
    float prevtarget = -1.0;
    mypol.set_target(prevtarget);
    mypol.instantize();

    constexpr size_t nfloat = 64;
    constexpr size_t nfloat_quad = 16;
    float storeTarget alignas(16)[nfloat];
    assert(mypol.blockSize == nfloat);
    mypol.store_block(storeTarget);

    for (auto i = 0U; i < nfloat; ++i)
        REQUIRE(storeTarget[i] == prevtarget); // should be constant in the first instance

    for (int i = 0; i < 10; ++i)
    {
        float target = (i) * (i) / 100.0;
        mypol.set_target(target);

        mypol.store_block(storeTarget, nfloat_quad);

        REQUIRE(storeTarget[nfloat - 1] == Approx(target));

        float dy = storeTarget[1] - storeTarget[0];
        for (auto j = 1U; j < nfloat; ++j)
        {
            REQUIRE(storeTarget[j] - storeTarget[j - 1] == Approx(dy).epsilon(1e-3));
        }

        REQUIRE(prevtarget + dy == Approx(storeTarget[0]));

        prevtarget = target;
    }
}

TEST_CASE("Hilbert Float", "[dsp]")
{
    SECTION("Hilbert has Positive Frequencies")
    {
        /*
         * This test does the hibert transform of real sin
         * and shows that the angle of the resulting complex
         * tracks only positive frequencies. Which is basically
         * the definition.
         */
        auto sr = 48000;
        sst::basic_blocks::dsp::QuadratureOscillator<float> src, qoP, qoN;
        sst::basic_blocks::dsp::HilbertTransformMonoFloat hilbert;
        hilbert.setSampleRate(sr);

        src.setRate(2.0 * M_PI * 440 / sr);
        qoP.setRate(2.0 * M_PI * 440 / sr);
        qoN.setRate(-2.0 * M_PI * 440 / sr);

        auto accDP{0.f}, accDN{0.f}, dP{0.f}, dN{0.f};
        constexpr int nSteps = 2500, warmUp = 100;
        for (auto i = 0; i < nSteps; ++i)
        {
            auto sC = hilbert.stepComplex(src.u);
            auto qP = std::complex<float>(qoP.u, -qoP.v);
            auto qN = std::complex<float>(qoN.u, -qoN.v);

            auto aC = std::arg(sC);
            auto aP = std::arg(qP);
            auto aN = std::arg(qN);

            if (i == warmUp)
            {
                dP = aC - aP;
                dN = aC - aN;
            }
            if (i > warmUp)
            {
                if (aC < aP)
                {
                    aP -= 2.0 * M_PI;
                }
                if (aC < aN)
                {
                    aN -= 2.0 * M_PI;
                }
                accDN += std::abs(aC - aN - dN);
                accDP += std::abs(aC - aP - dP);
            }
            src.step();
            qoP.step();
            qoN.step();
        }

        accDN /= (nSteps - warmUp);
        accDP /= (nSteps - warmUp);
        REQUIRE(accDP < 0.1);
        REQUIRE(accDN > 1);
    }
}

TEST_CASE("Hilbert SSE", "[dsp]")
{
    SECTION("Hilbert SSE has Positive Frequencies")
    {
        /*
         * This test does the hibert transform of real sin
         * and shows that the angle of the resulting complex
         * tracks only positive frequencies. Which is basically
         * the definition.
         */
        auto sr = 48000;
        sst::basic_blocks::dsp::QuadratureOscillator<float> src, qoP, qoN;
        sst::basic_blocks::dsp::QuadratureOscillator<float> srcR, qoPR, qoNR;
        sst::basic_blocks::dsp::HilbertTransformStereoSSE hilbert;
        hilbert.setSampleRate(sr);

        src.setRate(2.0 * M_PI * 440 / sr);
        qoP.setRate(2.0 * M_PI * 440 / sr);
        qoN.setRate(-2.0 * M_PI * 440 / sr);

        srcR.setRate(2.0 * M_PI * 762 / sr);
        qoPR.setRate(2.0 * M_PI * 762 / sr);
        qoNR.setRate(-2.0 * M_PI * 762 / sr);

        auto accDP{0.f}, accDN{0.f}, dP{0.f}, dN{0.f};
        auto accDPR{0.f}, accDNR{0.f}, dPR{0.f}, dNR{0.f};
        constexpr int nSteps = 2500, warmUp = 100;
        for (auto i = 0; i < nSteps; ++i)
        {
            auto [sC, sR] = hilbert.stepToComplex(src.u, srcR.u);
            auto qP = std::complex<float>(qoP.u, -qoP.v);
            auto qN = std::complex<float>(qoN.u, -qoN.v);

            auto qPR = std::complex<float>(qoPR.u, -qoPR.v);
            auto qNR = std::complex<float>(qoNR.u, -qoNR.v);

            auto aC = std::arg(sC);
            auto aP = std::arg(qP);
            auto aN = std::arg(qN);

            auto aCR = std::arg(sR);
            auto aPR = std::arg(qPR);
            auto aNR = std::arg(qNR);

            if (aC < aP)
            {
                aP -= 2.0 * M_PI;
            }
            if (aC < aN)
            {
                aN -= 2.0 * M_PI;
            }
            if (aCR < aPR)
            {
                aPR -= 2.0 * M_PI;
            }
            if (aCR < aNR)
            {
                aNR -= 2.0 * M_PI;
            }

            if (i == warmUp)
            {
                dP = aC - aP;
                dN = aC - aN;
                dPR = aCR - aPR;
                dNR = aCR - aNR;
            }
            if (i > warmUp)
            {
                accDN += std::abs(aC - aN - dN);
                accDP += std::abs(aC - aP - dP);

                accDNR += std::abs(aCR - aNR - dNR);
                accDPR += std::abs(aCR - aPR - dPR);
            }
            src.step();
            srcR.step();
            qoP.step();
            qoN.step();
            qoPR.step();
            qoNR.step();
        }

        accDN /= (nSteps - warmUp);
        accDP /= (nSteps - warmUp);
        accDNR /= (nSteps - warmUp);
        accDPR /= (nSteps - warmUp);
        REQUIRE(accDP < 0.1);
        REQUIRE(accDN > 1);
        REQUIRE(accDPR < 0.1);
        REQUIRE(accDNR > 1);
    }
}

TEST_CASE("OnePoleLag (aka SurgeLag)", "[dsp]")
{
    SECTION("Basic Default Construct")
    {
        auto l = sst::basic_blocks::dsp::SurgeLag<float, true>();
        // First Run works
        l.newValue(1.f);
        REQUIRE(l.v == 1.f);
        for (auto i = 0; i < 10; ++i)
        {
            l.process();
            REQUIRE(l.v == 1.f);
        }

        // Decreaes is monotonic
        l.newValue(0.9);
        REQUIRE(l.v == 1.f);
        auto pv = l.v;
        for (auto i = 0; i < 10; ++i)
        {
            l.process();
            REQUIRE(l.v < pv);
            pv = l.v;
        }

        // The default speed is fixed. Don't break it
        REQUIRE(l.v == Approx(0.99607f).margin(0.0001f));

        // Turns around
        l.newValue(1.0);
        for (auto i = 0; i < 10; ++i)
        {
            l.process();
            REQUIRE(l.v > pv);
            pv = l.v;
        }
        // Doesn't make it back - its' not linear
        REQUIRE(l.v == Approx(0.99623f).margin(0.0001f));
    }

    SECTION("Speeds Work")
    {
        auto l1 = sst::basic_blocks::dsp::SurgeLag<float, true>(0.05);
        auto l2 = sst::basic_blocks::dsp::SurgeLag<float, true>(0.07);
        // First Run works
        l1.newValue(1.f);
        l2.newValue(1.f);
        REQUIRE(l1.v == 1.f);
        REQUIRE(l2.v == 1.f);

        l1.newValue(0.9);
        l2.newValue(0.9);
        for (auto i = 0; i < 100; ++i)
        {
            l1.process();
            l2.process();
            REQUIRE(l1.v > l2.v);
        }
    }

    SECTION("Instantize Works")
    {
        auto l1 = sst::basic_blocks::dsp::SurgeLag<float, true>(0.05);
        // First Run works
        l1.newValue(1.f);
        REQUIRE(l1.v == 1.f);

        l1.newValue(0.9);
        auto pv = l1.v;
        for (auto i = 0; i < 100; ++i)
        {
            l1.process();
            REQUIRE(l1.v < pv);
            pv = l1.v;
        }

        l1.newValue(0.7);
        l1.process();
        REQUIRE(l1.v != 0.7f);
        l1.instantize();
        REQUIRE(l1.v == 0.7f);
    }

    SECTION("Name Alias in place")
    {
        auto l1 = sst::basic_blocks::dsp::OnePoleLag<float, true>(0.05);
        l1.snapTo(1.f);
        REQUIRE(l1.v == 1.f);
    }

    SECTION("Time in miliseconds is basicaly OK")
    {
        for (auto time : {20, 50, 100, 500})
        {
            for (auto sr : {44100, 48000, 88200, 96000})
            {
                for (auto bs : {8, 16, 32})
                {
                    INFO("Lag Test " << time << " ms " << sr << " sr " << bs << " block");
                    auto l1 = sst::basic_blocks::dsp::OnePoleLag<float, true>();

                    l1.setRateInMilliseconds(time, sr, 1.0 / bs);
                    l1.snapTo(0.f);
                    l1.setTarget(1.f);

                    auto requiredIts = (time / 1000.0) * sr / bs;
                    // So 100ms at 48k with 16 block size is .1 * 48k / 16 = 300
                    for (int i = 0; i < requiredIts / 2; ++i)
                    {
                        l1.process();
                        REQUIRE(l1.v > 0);
                        REQUIRE(l1.v < 1.);
                    }

                    // Most of the way there in half the time
                    REQUIRE(l1.v > 0.9);
                    REQUIRE(l1.v < 0.96);

                    for (int i = 0; i < requiredIts / 2; ++i)
                    {
                        l1.process();
                        REQUIRE(l1.v > 0);
                        REQUIRE(l1.v < 1.);
                    }
                    REQUIRE(l1.v == Approx(1.f).margin(5e-3));
                }
            }
        }
    }
}

TEST_CASE("LinearLag", "[dsp]")
{
    SECTION("Time in miliseconds is basicaly OK")
    {
        for (auto time : {20, 50, 100, 500})
        {
            for (auto sr : {44100, 48000, 88200, 96000})
            {
                for (auto bs : {8, 16, 32})
                {
                    INFO("Lag Test " << time << " ms " << sr << " sr " << bs << " block");
                    auto l1 = sst::basic_blocks::dsp::LinearLag<float, true>();

                    l1.setRateInMilliseconds(time, sr, 1.0 / bs);
                    l1.snapTo(0.f);
                    l1.setTarget(1.f);

                    auto requiredIts = (time / 1000.0) * sr / bs;
                    // So 100ms at 48k with 16 block size is .1 * 48k / 16 = 300
                    for (int i = 0; i < requiredIts / 2; ++i)
                    {
                        l1.process();
                        REQUIRE(l1.v > 0);
                        REQUIRE(l1.v < 1.);
                    }

                    // Half of the way there in half the time
                    REQUIRE(l1.v > 0.49);
                    REQUIRE(l1.v < 0.51);

                    for (int i = 0; i < requiredIts / 2 + 1; ++i)
                    {
                        l1.process();
                        REQUIRE(l1.v > 0.5);
                        REQUIRE(l1.v <= 1.);
                    }
                    REQUIRE(l1.v == Approx(1.f).margin(5e-3));
                }
            }
        }
    }
}

TEMPLATE_TEST_CASE("LinearLag Long Lags Stay On The Line", "[dsp]", float, double)
{
    for (auto time : {2000, 5000})
    {
        for (auto bs : {8, 16})
        {
            for (auto [from, to] : std::initializer_list<std::pair<double, double>>{
                     {0, 1}, {1, 0}, {10, 11}, {-3, 7}, {1000, 1001}})
            {
                INFO("Lag " << time << "ms block " << bs << " from " << from << " to " << to);
                auto sr = 48000;
                auto l1 = sst::basic_blocks::dsp::LinearLag<TestType, false>();
                l1.setRateInMilliseconds(time, sr, 1.0 / bs);
                l1.snapTo(from);
                l1.setTarget(to);

                auto requiredIts = (int)std::round(time * 0.001 * sr / bs);
                auto tol =
                    1e-4 * std::fabs(to - from) + 4 * std::numeric_limits<TestType>::epsilon() *
                                                      std::max(std::fabs(from), std::fabs(to));

                int its{0};
                while (l1.isActive() && its < 2 * requiredIts)
                {
                    l1.process();
                    its++;
                    auto ideal = from + (to - from) * std::min(1.0, 1.0 * its / requiredIts);
                    INFO("Iteration " << its << " value " << l1.v << " ideal " << ideal);
                    REQUIRE(std::fabs(l1.v - ideal) <= tol);
                }
                REQUIRE(!l1.isActive());
                REQUIRE(std::abs(its - requiredIts) <= 1);
                REQUIRE(l1.v == (TestType)to);
            }
        }
    }
}

TEST_CASE("UIComponentLagHandler", "[dsp]")
{
    SECTION("Basics Up")
    {
        sst::basic_blocks::dsp::UIComponentLagHandler lag;

        lag.setRate(120, 16, 48000);
        float f{0};
        lag.setNewDestination(&f, 0.5);
        REQUIRE(f == 0);
        REQUIRE(lag.active);
        lag.process();
        REQUIRE(f > 0);
        auto fp = f;
        int its{0};
        while (lag.active && its++ < 100)
        {
            lag.process();
            REQUIRE(fp <= f);
            fp = f;
            REQUIRE(f <= 0.5);
        }
        REQUIRE(!lag.active);
        REQUIRE(its < 100);
        REQUIRE(f == 0.5);
    }

    SECTION("Basics Down")
    {
        sst::basic_blocks::dsp::UIComponentLagHandler lag;

        lag.setRate(120, 16, 48000);
        float f{1.0};
        lag.setNewDestination(&f, 0.5);
        REQUIRE(f == 1.0);
        REQUIRE(lag.active);
        lag.process();
        REQUIRE(f < 1.0);
        auto fp = f;
        int its{0};
        while (lag.active && its++ < 100)
        {
            lag.process();
            REQUIRE(fp >= f);
            fp = f;
            REQUIRE(f >= 0.5);
        }
        REQUIRE(!lag.active);
        REQUIRE(its < 100);
        REQUIRE(f == 0.5);
    }

    SECTION("Instant")
    {
        sst::basic_blocks::dsp::UIComponentLagHandler lag;

        lag.setRate(120, 16, 48000);
        float f{0};
        lag.setNewDestination(&f, 0.5);
        REQUIRE(f == 0);
        REQUIRE(lag.active);
        lag.instantlySnap();
        REQUIRE(f == 0.5);
        REQUIRE(!lag.active);
    }

    SECTION("Interrupt")
    {
        sst::basic_blocks::dsp::UIComponentLagHandler lag;

        lag.setRate(120, 16, 48000);
        float f{0};
        float g{1};
        lag.setNewDestination(&f, 0.5);
        REQUIRE(f == 0);
        for (int i = 0; i < 4; ++i)
            lag.process();
        REQUIRE(f < 0.5);
        REQUIRE(lag.active);
        lag.setNewDestination(&g, 0.7);
        REQUIRE(f == 0.5);
        lag.process();
        REQUIRE(g < 1.0);
    }

    SECTION("Long Lags Stay On The Line")
    {
        for (auto bs : {8, 16})
        {
            for (auto [from, to] : std::initializer_list<std::pair<float, float>>{
                     {0, 1}, {1, 0}, {10, 11}, {-3, 7}, {1000, 1001}})
            {
                INFO("Block " << bs << " from " << from << " to " << to);
                sst::basic_blocks::dsp::UIComponentLagHandler lag;
                lag.setRate(0.5, bs, 48000);
                float f{from};
                lag.setNewDestination(&f, to);

                auto requiredIts = (int)std::round(48000 / 0.5 / bs);
                auto tol =
                    1e-4 * std::fabs(to - from) + 4 * std::numeric_limits<float>::epsilon() *
                                                      std::max(std::fabs(from), std::fabs(to));

                int its{0};
                while (lag.active && its < 2 * requiredIts)
                {
                    lag.process();
                    its++;
                    auto ideal = from + (to - from) * std::min(1.0, 1.0 * its / requiredIts);
                    INFO("Iteration " << its << " value " << f << " ideal " << ideal);
                    REQUIRE(std::fabs(f - ideal) <= tol);
                }
                REQUIRE(!lag.active);
                REQUIRE(std::abs(its - requiredIts) <= 1);
                REQUIRE(f == to);
            }
        }
    }

    SECTION("Target Equal To Value Finishes")
    {
        sst::basic_blocks::dsp::UIComponentLagHandler lag;

        lag.setRate(120, 16, 48000);
        float f{0.5};
        lag.setNewDestination(&f, 0.5);
        int its{0};
        while (lag.active && its++ < 100)
            lag.process();
        REQUIRE(!lag.active);
        REQUIRE(f == 0.5);
    }
}

TEST_CASE("Slew", "[dsp]")
{
    auto sl = sst::basic_blocks::dsp::SlewLimiter();
    sl.setParams(100, 1.0, 1000);

    for (int i = 0; i < 100; ++i)
    {
        auto val = sl.step(0.5);
        if (i < 50)
            REQUIRE(val == Approx((i + 1) * 0.01));
        else
            REQUIRE(val == 0.5);
    }

    for (int i = 0; i < 200; ++i)
    {
        auto val = sl.step(-0.5);
        if (i < 100)
            REQUIRE(val == Approx(0.5 - (i + 1) * 0.01).margin(1e-5));
        else
            REQUIRE(val == -0.5);
    }
}

TEST_CASE("Running Avg", "[dsp]")
{
    SECTION("Constants")
    {
        std::array<float, 1000> data{};
        auto ra = sst::basic_blocks::dsp::RunningAverage();
        ra.setStorage(data.data(), data.size());
        for (int i = 0; i < data.size() - 1; ++i)
        {
            auto val = ra.step(3.2);
            REQUIRE(val == Approx(3.2 * (i + 1) / 1000.0).margin(0.005));
        }
    }

    SECTION("RAMP")
    {
        std::array<float, 101> data{};
        auto ra = sst::basic_blocks::dsp::RunningAverage();
        ra.setStorage(data.data(), data.size());
        for (int i = 0; i < 500; ++i)
        {
            auto val = ra.step(i * 0.1);
            if (i > data.size() - 1)
            {
                // Filled with a ramp. Average is start - end / count
                auto avg = (i + (i - (data.size() - 1 - 1))) * 0.5 * 0.1;
                REQUIRE(val == Approx(avg).margin(0.005));
            }
        }
    }
}

TEST_CASE("OscillatorSupportFunctions", "[dsp]")
{
    SECTION("Drift LFO")
    {
        auto dfo = sst::basic_blocks::dsp::DriftLFO();
        dfo.init(true);
        REQUIRE(dfo.val() == 0.f);

        REQUIRE(dfo.next() != 0.f);
    }

    SECTION("Unison")
    {
        auto us = sst::basic_blocks::dsp::UnisonSetup<float>(3);
        float L, R;
        us.panLaw(0, L, R);
        REQUIRE(L < R);
        us.panLaw(1, L, R);
        REQUIRE(L == Approx(R));
        us.panLaw(2, L, R);
        REQUIRE(L > R);
    }
}

TEST_CASE("Lag Collection", "[dsp]")
{
    SECTION("Collection Instantiates")
    {
        sst::basic_blocks::dsp::LagCollection<16> lags;
        lags.setRateInMilliseconds(100, 48000, 1.0 / 16);
        lags.processAll();
    }

    SECTION("Collection Instantiates")
    {
        std::array<float, 16> vals{};
        sst::basic_blocks::dsp::LagCollection<16> lags;
        std::fill(vals.begin(), vals.end(), 0.f);
        lags.setRateInMilliseconds(1000, 48000, 1.0 / 16);
        lags.processAll();
        lags.setTarget(5, 0.0, &vals[5]);
        lags.processAll();
        lags.setTarget(5, 1.0, &vals[5]);

        auto pv5 = vals[5];
        for (int i = 0; i < 3; ++i)
        {
            lags.processAll();
            ;
            REQUIRE(vals[5] > pv5);
            pv5 = vals[5];
        }
        REQUIRE(vals[5] < 1);
        lags.snapAllActiveToTarget();
        REQUIRE(vals[5] == 1);
        REQUIRE(lags.activeSet.activeCount == 0);
    }

    SECTION("Lags get done eventually")
    {
        std::array<float, 16> vals{};
        sst::basic_blocks::dsp::LagCollection<16> lags;
        std::fill(vals.begin(), vals.end(), 0.f);
        lags.setRateInMilliseconds(1000, 48000, 1.0 / 16);
        lags.setTarget(5, 0.0, &vals[5]);
        lags.processAll();
        lags.setTarget(5, 1.0, &vals[5]);
        int its{0}, maxIts{10000};
        while (its < maxIts && lags.activeSet.activeCount > 0)
        {
            lags.processAll();
            its++;
        }
        REQUIRE(its != maxIts);
    }

    SECTION("Fire on Single Targets")
    {
        std::array<float, 16> vals{};
        sst::basic_blocks::dsp::LagCollection<16> lags;
        std::fill(vals.begin(), vals.end(), 0.f);
        lags.setRateInMilliseconds(1000, 48000, 1.0 / 16);

        float lv{0.f};
        for (int i = 0; i < 100; ++i)
        {
            lv = (float)rand() / (float)RAND_MAX;
            lags.setTarget(7, lv, &vals[7]);
            lags.processAll();
            ;
        }
        REQUIRE(vals[7] != lv);
        lags.snapAllActiveToTarget();
        REQUIRE(vals[7] == lv);
        REQUIRE(lags.activeSet.activeCount == 0);
    }

    SECTION("Fire on Two Targes")
    {
        std::array<float, 16> vals{};
        sst::basic_blocks::dsp::LagCollection<16> lags;
        std::fill(vals.begin(), vals.end(), 0.f);
        lags.setRateInMilliseconds(1000, 48000, 1.0 / 16);

        float lv{0.f};
        for (int i = 0; i < 100; ++i)
        {
            lv = (float)rand() / (float)RAND_MAX;
            lags.setTarget(7, lv, &vals[7]);
            if (i % 14 == 0)
            {
                lags.setTarget(3, 0.7 + lv * 0.72, &vals[3]);
            }
            lags.processAll();
            if (i == 0)
                REQUIRE(lags.activeSet.activeCount == 0);
            else if (i < 14 && i >= 1)
                REQUIRE(lags.activeSet.activeCount == 1);
            else
                REQUIRE(lags.activeSet.activeCount == 2);
        }
        REQUIRE(vals[7] != lv);
        lags.snapAllActiveToTarget();
        REQUIRE(vals[7] == lv);
        REQUIRE(lags.activeSet.activeCount == 0);
    }

    SECTION("Lags Take The Time Asked For")
    {
        for (auto [ms, sr, bs] : {std::tuple{10.0, 48000.0, 16}, std::tuple{10.0, 96000.0, 16},
                                  std::tuple{25.0, 44100.0, 4}, std::tuple{100.0, 48000.0, 32}})
        {
            INFO(ms << "ms at " << sr << " in blocks of " << bs);
            std::array<float, 16> vals{};
            sst::basic_blocks::dsp::LagCollection<16> lags;
            lags.setRateInMilliseconds(ms, sr, 1.0 / bs);
            lags.setTarget(2, 0.0, &vals[2]);
            lags.processAll();
            lags.setTarget(2, 1.0, &vals[2]);

            int its{0};
            while (lags.activeSet.activeCount > 0 && its < 100000)
            {
                lags.processAll();
                its++;
            }

            REQUIRE(vals[2] == 1.f);
            REQUIRE(its * bs / sr * 1000.0 == Approx(ms).margin(1000.0 * bs / sr));
        }
    }
}

struct CustomLC : sst::basic_blocks::dsp::LagCollectionBase<4, CustomLC>
{
    std::array<int, 4> updates;
    void setTarget(int index, float target)
    {
        this->setTargetValue(index, target);
        updates[index] = 0;
    }

    void applyLag(int index) { updates[index]++; }

    void lagCompleted(size_t index) {}
};

TEST_CASE("Lag Collection Custom", "[dsp]")
{
    INFO("Just test that we can redirect to custom lag impl");
    auto c = CustomLC();
    c.setRateInMilliseconds(100, 48000, 1.0 / 16);
    c.setTarget(2, 3);
    c.processAll();
    c.setTarget(2, 7);
    REQUIRE(c.updates[2] == 0);
    c.processAll();
    REQUIRE(c.updates[2] == 1);
    c.processAll();
    REQUIRE(c.updates[2] == 2);
    c.snapAllActiveToTarget();
    REQUIRE(c.activeSet.activeCount == 0);
}

TEST_CASE("OnePole family", "[dsp]")
{
    namespace bbd = sst::basic_blocks::dsp;
    constexpr float sr = 48000.f;

    // Steady-state peak gain of a unit-amplitude sine at f through a stepper.
    auto sineGain = [&](auto &filt, float f) {
        double w = 2.0 * M_PI * f / sr;
        float peak = 0.f;
        const int warm = 20000, meas = 20000;
        for (int n = 0; n < warm + meas; ++n)
        {
            float y = filt.step((float)std::sin(w * n));
            if (n >= warm)
            {
                auto ay = std::fabs(y);
                if (ay > peak)
                    peak = ay;
            }
        }
        return peak;
    };

    SECTION("DCBlocker: step() matches filter() and removes DC")
    {
        constexpr uint32_t bs = 8;
        bbd::DCBlocker<bs> viaFilter, viaStep;
        float in[bs], out[bs];
        for (uint32_t i = 0; i < bs; ++i)
            in[i] = 0.3f * i - 0.5f;
        viaFilter.filter(in, out);
        bool same = true;
        for (uint32_t i = 0; i < bs; ++i)
            same = same && (out[i] == viaStep.step(in[i]));
        REQUIRE(same);

        bbd::DCBlocker<bs> dc;
        float y = 0.f;
        for (int i = 0; i < 200000; ++i)
            y = dc.step(1.0f);
        REQUIRE(std::fabs(y) < 1e-3f);
    }

    SECTION("OnePoleLP: unity DC gain, -3dB at fc, monotonic rolloff")
    {
        bbd::OnePoleLP lp;
        lp.setCutoff(1000.f, sr);

        lp.reset();
        float y = 0.f;
        for (int i = 0; i < 100000; ++i)
            y = lp.step(1.0f);
        REQUIRE(y == Approx(1.0f).margin(1e-4));

        lp.reset();
        auto gFc = sineGain(lp, 1000.f);
        REQUIRE(gFc == Approx(0.70710678f).margin(0.02f));

        lp.reset();
        auto gLow = sineGain(lp, 100.f);
        lp.reset();
        auto gHigh = sineGain(lp, 8000.f);
        REQUIRE(gLow == Approx(1.0f).margin(0.02f));
        REQUIRE(gLow > gFc);
        REQUIRE(gFc > gHigh);
    }

    SECTION("OnePoleHP: removes DC, -3dB at fc, passes highs")
    {
        bbd::OnePoleHP hp;
        hp.setCutoff(1000.f, sr);

        hp.reset();
        float y = 0.f;
        for (int i = 0; i < 100000; ++i)
            y = hp.step(1.0f);
        REQUIRE(std::fabs(y) < 1e-4f);

        hp.reset();
        auto gFc = sineGain(hp, 1000.f);
        REQUIRE(gFc == Approx(0.70710678f).margin(0.02f));

        hp.reset();
        auto gHigh = sineGain(hp, 12000.f);
        REQUIRE(gHigh > 0.9f);
        REQUIRE(gHigh > gFc);
    }

    SECTION("reset() equals a fresh instance")
    {
        bbd::OnePoleLP used;
        used.setCutoff(2000.f, sr);
        for (int i = 0; i < 5000; ++i)
            used.step((float)std::sin(0.03 * i));
        used.reset();

        bbd::OnePoleLP fresh;
        fresh.setCutoff(2000.f, sr);

        bool same = true;
        for (int i = 0; i < 2000; ++i)
        {
            float x = (float)std::sin(0.017 * i + 0.3);
            same = same && (used.step(x) == fresh.step(x));
        }
        REQUIRE(same);
    }
}

TEST_CASE("Sinc Delay Line interpolated reads", "[dsp]")
{
    namespace bbd = sst::basic_blocks::dsp;
    sst::basic_blocks::tables::SurgeSincTableProvider st;

    SECTION("ramp: linear and cubic exact, zoh truncates to the integer delay")
    {
        float val = 0.f;
        const float dRamp = 0.01f;
        bbd::SSESincDelayLine<4096> dl(st.sinctable);
        for (int i = 0; i < 10000; ++i)
        {
            dl.write(val);
            val += dRamp;
        }
        for (int i = 0; i < 4000; ++i)
        {
            auto cval = val - dRamp; // most recently written value
            for (double D : {174.3, 1732.4, 256.0})
            {
                // a ramp is linear, so both interpolators reproduce it exactly
                REQUIRE(dl.readLinear((float)D) == Approx(cval - D * dRamp).epsilon(1e-3));
                REQUIRE(dl.readCubic((float)D) == Approx(cval - D * dRamp).epsilon(1e-3));
            }
            // zoh holds the exact integer-delay sample, reading one sample longer
            // than linear (readZOH(D) == readLinear(D+1) at integer D)
            REQUIRE(dl.readZOH(256.0f) == Approx(cval - 257.0 * dRamp).epsilon(1e-3));
            dl.write(val);
            val += dRamp;
        }
    }

    SECTION("cubic is closer than linear on a curved signal")
    {
        bbd::SSESincDelayLine<4096> dl(st.sinctable);
        const double w = 0.05; // smooth sine, ~125-sample period
        const int N = 6000;
        for (int k = 0; k < N; ++k)
            dl.write((float)std::sin(w * k));

        // read(D) returns the value D samples back from the most recent write
        double sumLin = 0, sumCub = 0;
        for (double D = 100.25; D < 200.0; D += 1.0)
        {
            double truth = std::sin(w * (N - 1 - D));
            sumLin += std::fabs(dl.readLinear((float)D) - truth);
            sumCub += std::fabs(dl.readCubic((float)D) - truth);
        }
        REQUIRE(sumCub < sumLin);
    }
}
TEST_CASE("Elliptic Blep Oscillator Onset", "[dsp]")
{
    namespace bbd = sst::basic_blocks::dsp;
    using strat_t = bbd::BlockInterpSmoothingStrategy<16>;

    // peak of the first onsetN samples, and of a fully settled second afterwards
    auto onsetAndSteady = [](auto &osc, double sampleRate, double freq, int onsetN) {
        osc.setSampleRate(sampleRate);
        osc.setFrequency(freq);
        osc.setSyncRatio(1.f);

        double onset{0}, steady{0};
        for (int i = 0; i < onsetN; ++i)
            onset = std::max(onset, (double)std::fabs(osc.step()));
        for (int i = 0; i < (int)sampleRate / 2; ++i)
            osc.step();
        for (int i = 0; i < (int)sampleRate; ++i)
            steady = std::max(steady, (double)std::fabs(osc.step()));
        return std::make_pair(onset, steady);
    };

    // the semisine turns around once a cycle and always in the same direction, so
    // its second order corrections all push the blep's slow poles the same way. from
    // a cold start those have to charge, which used to ring up as f^2
    SECTION("semisine does not blow up at high frequency")
    {
        for (double sampleRate : {44100., 48000., 96000.})
        {
            for (double freq : {110., 440., 1760., 4186., 8372., 16744.})
            {
                bbd::EBApproxSemiSin<strat_t> osc;
                auto [onset, steady] = onsetAndSteady(osc, sampleRate, freq, 4000);
                INFO("semisine sr=" << sampleRate << " freq=" << freq << " onset=" << onset
                                    << " steady=" << steady);
                REQUIRE(onset < 1.1 * std::max(steady, 1.0));
            }
        }
    }

    // a pitch LFO re-charges those poles faster than their ~100ms settling time, so the
    // onset charge alone is not enough; the mean has to come out of the train every sample
    SECTION("semisine survives a fast pitch sweep")
    {
        for (double lfoHz : {0.5, 2., 8., 30.})
        {
            bbd::EBApproxSemiSin<strat_t> osc;
            osc.setSampleRate(96000);
            osc.setFrequency(262);
            osc.setSyncRatio(1.f);

            double peak{0};
            for (int i = 0; i < 96000 * 2; ++i)
            {
                if (i % 16 == 0)
                {
                    // five octaves either side of 262Hz, so up past 8kHz
                    auto ph = std::sin(2 * M_PI * lfoHz * i / 96000.);
                    osc.setFrequency(262 * std::pow(2., 2.5 * (ph + 1.)));
                }
                peak = std::max(peak, (double)std::fabs(osc.step()));
            }
            INFO("semisine lfo=" << lfoHz << "Hz peak=" << peak);
            REQUIRE(peak < 1.5);
        }
    }

    SECTION("the other waveforms stay bounded too")
    {
        for (double sampleRate : {48000., 96000.})
        {
            for (double freq : {440., 4186., 8372.})
            {
                bbd::EBSaw<strat_t> saw;
                auto [so, ss] = onsetAndSteady(saw, sampleRate, freq, 4000);
                INFO("saw sr=" << sampleRate << " freq=" << freq << " onset=" << so);
                REQUIRE(so < 2.5);

                bbd::EBTri<strat_t> tri;
                auto [to, ts] = onsetAndSteady(tri, sampleRate, freq, 4000);
                INFO("tri sr=" << sampleRate << " freq=" << freq << " onset=" << to);
                REQUIRE(to < 2.6);

                bbd::EBApproxSin<strat_t> sin;
                auto [no, ns] = onsetAndSteady(sin, sampleRate, freq, 4000);
                INFO("sin sr=" << sampleRate << " freq=" << freq << " onset=" << no);
                REQUIRE(no < 1.1);

                bbd::EBPulse<strat_t> pulse;
                auto [po, ps] = onsetAndSteady(pulse, sampleRate, freq, 4000);
                INFO("pulse sr=" << sampleRate << " freq=" << freq << " onset=" << po);
                REQUIRE(po < 1.6);
            }
        }
    }
}

TEST_CASE("Elliptic Blep Triangle To Saw", "[dsp]")
{
    namespace bbd = sst::basic_blocks::dsp;
    using strat_t = bbd::BlockInterpSmoothingStrategy<16>;

    SECTION("the naive shape runs -1 to 1 and is the triangle at a half")
    {
        for (float w : {0.1f, 0.3f, 0.5f, 0.8f, 0.95f})
        {
            const float bottom = (1 - w) / 2;
            REQUIRE(bbd::EBTriToSaw<strat_t>::valueAt(bottom, w) == Approx(-1).margin(1e-5));
            REQUIRE(bbd::EBTriToSaw<strat_t>::valueAt(bottom + w, w) == Approx(1).margin(1e-5));
            REQUIRE(bbd::EBTriToSaw<strat_t>::valueAt(0, w) == Approx(0).margin(1e-5));
        }
        for (float p = 0; p < 1; p += 0.01f)
            REQUIRE(bbd::EBTriToSaw<strat_t>::valueAt(p, 0.5f) ==
                    Approx(bbd::EBTri<strat_t>::valueAt(p)).margin(1e-5));
    }

    SECTION("it rises for the width's share of each cycle and stays bounded")
    {
        for (float w : {0.1f, 0.3f, 0.5f, 0.7f, 0.9f})
        {
            bbd::EBTriToSaw<strat_t> tri;
            tri.setSampleRate(48000);
            tri.setFrequency(110);
            tri.setSyncRatio(1.f);
            tri.setWidth(w);

            int rising{0}, n{48000};
            double peak{0};
            float last = tri.step();
            for (int i = 0; i < n; ++i)
            {
                const float v = tri.step();
                rising += v > last;
                peak = std::max(peak, (double)std::fabs(v));
                last = v;
            }
            INFO("width " << w << " rising " << rising / (double)n << " peak " << peak);
            REQUIRE(rising / (double)n == Approx(w).margin(0.02));
            REQUIRE(peak < 1.2);
        }
    }

    SECTION("at a half it plays the triangle")
    {
        bbd::EBTri<strat_t> tri;
        bbd::EBTriToSaw<strat_t> skew;
        tri.setSampleRate(48000);
        skew.setSampleRate(48000);
        double d{0};
        for (int i = 0; i < 48000; ++i)
        {
            if (i % 16 == 0)
            {
                tri.setFrequency(440);
                tri.setSyncRatio(i < 24000 ? 1.f : 2.7f);
                skew.setFrequency(440);
                skew.setSyncRatio(i < 24000 ? 1.f : 2.7f);
                skew.setWidth(0.5f);
            }
            d = std::max(d, (double)std::fabs(tri.step() - skew.step()));
        }
        REQUIRE(d < 1e-4);
    }
}

TEST_CASE("Elliptic Blep Triangle Sync", "[dsp]")
{
    namespace bbd = sst::basic_blocks::dsp;
    using strat_t = bbd::BlockInterpSmoothingStrategy<16>;

    // the peak of a second; set every block as an engine would, with sync switched on half
    // way through if it is to switch, and counted from there
    auto peakOf = [](auto &tri, auto setWidth, double freq, float sync, bool switchOn) {
        tri.setSampleRate(48000);
        double peak{0};
        for (int i = 0; i < 48000; ++i)
        {
            if (i % 16 == 0)
            {
                tri.setFrequency(freq);
                tri.setSyncRatio(switchOn && i < 24000 ? 1.f : sync);
                setWidth(tri);
            }
            const double v = std::fabs(tri.step());
            if (!switchOn || i >= 24000)
                peak = std::max(peak, v);
        }
        return peak;
    };

    // a sync restart kinks the slope as well as jumping the value. unreported, or with a
    // corner lost inside the restart's sample, the kinks stop cancelling and the blep's slow
    // poles charge until the output runs away: a triangle at 4186Hz synced at 2.7 used to
    // peak over 50
    for (bool switchOn : {false, true})
    {
        for (double freq : {440., 2000., 4186., 8372.})
        {
            for (float sync : {1.f, 1.5f, 2.7f, 4.3f})
            {
                INFO("freq " << freq << " sync " << sync << " switched on " << switchOn);
                // from the first sample a synced saw gets to about 4 up here
                const double bound = switchOn ? 4.5 : 3;

                bbd::EBTri<strat_t> tri;
                const auto plain = peakOf(tri, [](auto &) {}, freq, sync, switchOn);
                INFO("triangle peak " << plain);
                REQUIRE(std::isfinite(plain));
                REQUIRE(plain < bound);

                for (float w : {0.05f, 0.5f, 0.95f})
                {
                    bbd::EBTriToSaw<strat_t> skew;
                    const auto p =
                        peakOf(skew, [w](auto &o) { o.setWidth(w); }, freq, sync, switchOn);
                    INFO("width " << w << " peak " << p);
                    REQUIRE(std::isfinite(p));
                    REQUIRE(p < bound);
                }
            }
        }
    }
}

TEST_CASE("Elliptic Blep Aliasing With Edges Close Together", "[dsp]")
{
    namespace bbd = sst::basic_blocks::dsp;
    using strat_t = bbd::BlockInterpSmoothingStrategy<16>;

    // the loudest thing below 18kHz which isn't a harmonic, in dB. an odd number of cycles
    // in a power of two samples puts harmonics and aliases exactly on different bins
    static constexpr int N{4096};
    auto worstAlias = [](auto &osc, int cycles, float sync) {
        osc.setSampleRate(48000);
        osc.setFrequency(48000.f * cycles / N);
        osc.setSyncRatio(sync);
        for (int i = 0; i < 48000; ++i)
            osc.step();
        std::vector<double> samples(N), cosine(N);
        for (int i = 0; i < N; ++i)
        {
            samples[i] = osc.step();
            cosine[i] = std::cos(2 * M_PI * i / N);
        }
        double worst{0};
        for (int bin = 1; bin < N * 18 / 48; ++bin)
        {
            if (bin % cycles == 0)
                continue;
            double re{0}, im{0};
            for (int i = 0; i < N; ++i)
            {
                re += samples[i] * cosine[(bin * i) % N];
                im += samples[i] * cosine[(bin * i + N / 4) % N];
            }
            worst = std::max(worst, 2 * std::sqrt(re * re + im * im) / N);
        }
        return 20 * std::log10(worst + 1e-12);
    };

    SECTION("pulse")
    {
        struct Case
        {
            int cycles;
            float sync, width;
        };
        for (auto [cycles, sync, width] :
             {Case{87, 1.f, 0.5f}, Case{87, 1.f, 0.99f}, Case{715, 1.f, 0.9f},
              Case{357, 2.7f, 0.5f}, Case{111, 2.05f, 0.5f}, Case{357, 2.7f, 0.1f}})
        {
            bbd::EBPulse<strat_t> osc;
            osc.setWidth(width);
            const auto alias = worstAlias(osc, cycles, sync);
            INFO("cycles " << cycles << " sync " << sync << " width " << width << " alias "
                           << alias);
            REQUIRE(alias < -60);
        }
    }

    SECTION("synced saw")
    {
        for (int cycles : {111, 357, 715})
        {
            for (float sync : {2.05f, 2.7f, 4.3f})
            {
                bbd::EBSaw<strat_t> osc;
                const auto alias = worstAlias(osc, cycles, sync);
                INFO("cycles " << cycles << " sync " << sync << " alias " << alias);
                REQUIRE(alias < -55);
            }
        }
    }

    // the restart also kinks the sine's slope, which isn't corrected; that is small at 2.05
    SECTION("synced sine")
    {
        for (int cycles : {111, 251, 357})
        {
            bbd::EBApproxSin<strat_t> osc;
            const auto alias = worstAlias(osc, cycles, 2.05f);
            INFO("cycles " << cycles << " alias " << alias);
            REQUIRE(alias < -55);
        }
    }
}

TEST_CASE("Elliptic Blep Pole Sharing", "[dsp]")
{
    namespace bbd = sst::basic_blocks::dsp;
    using strat_t = bbd::BlockInterpSmoothingStrategy<16>;

    // oscillators share one pole table per sample rate. assigning a blep has to rebind
    // which table it reads, not overwrite the table it is already pointing at
    auto render = [](double sampleRate) {
        bbd::EBSaw<strat_t> osc;
        osc.setSampleRate(sampleRate);
        osc.setFrequency(440);
        osc.setSyncRatio(1.f);
        double acc{0};
        for (int i = 0; i < 2000; ++i)
            acc += std::fabs(osc.step());
        return acc;
    };

    auto alone = render(48000);

    bbd::EBSaw<strat_t> held;
    held.setSampleRate(48000);
    held.setFrequency(440);
    held.setSyncRatio(1.f);

    // a second oscillator at twice the rate, the way an oversampled processor would be
    bbd::EBSaw<strat_t> oversampled;
    oversampled.setSampleRate(96000);
    oversampled.setFrequency(440);
    oversampled.setSyncRatio(1.f);

    double acc{0};
    for (int i = 0; i < 2000; ++i)
        acc += std::fabs(held.step());

    REQUIRE(acc == Approx(alone).epsilon(1e-6));
}
