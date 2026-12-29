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

#ifndef INCLUDE_SST_BASIC_BLOCKS_TABLES_GENERICLINEARLUT_H
#define INCLUDE_SST_BASIC_BLOCKS_TABLES_GENERICLINEARLUT_H

#include <math.h>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace sst::basic_blocks::tables
{
/*
 * A function read from a table of N steps with a straight line between the points.
 *
 * Fn says what the table holds:
 *
 *   struct MyFn
 *   {
 *       static double f(double x) { return ...; }
 *       static constexpr double lo{0}, hi{1};               // the range the table covers
 *       static constexpr LUTEnds ends{LUTEnds::HOLD_ENDS};  // what is read outside it
 *   };
 *   static inline const GenericLinearLUT<1024, MyFn> myLUT;
 *   auto y = myLUT.at(x);
 *
 * The constructor fills the table, so share one rather than making one per voice. The error is at
 * most h^2 / 8 times the largest second derivative, where h = (hi - lo) / N. For a sine that is
 * 5e-6 at N = 1024, and a quarter of it for each doubling.
 */
enum class LUTEnds
{
    WRAP,        // the function repeats every hi - lo; N must be a power of two
    HOLD_ENDS,   // f(lo) below and f(hi) above
    ZERO_OUTSIDE // 0 on either side
};

template <size_t N, typename Fn> struct GenericLinearLUT
{
    static constexpr size_t size{N};
    static constexpr double lo{Fn::lo}, hi{Fn::hi};
    static constexpr LUTEnds ends{Fn::ends};

    static_assert(N > 0 && N <= (1 << 24));
    static_assert(hi > lo);
    static_assert(ends != LUTEnds::WRAP || (N & (N - 1)) == 0, "a table that wraps is 2^k long");

    GenericLinearLUT()
    {
        auto x = [](size_t i) { return lo + (hi - lo) * i / N; };
        for (size_t i = 0; i < N; ++i)
        {
            auto a = Fn::f(x(i)), b = Fn::f(x(i + 1));
            points[i] = {(float)a, (float)(b - a)};
        }
        points[N] = {(float)Fn::f(hi), 0.f};
    }

    // a table that wraps takes any x within 2^31 periods of lo, either side
    float at(double x) const
    {
        if constexpr (ends == LUTEnds::WRAP)
        {
            // 2^32 is a period, so dropping the high bits wraps it with no floor
            static constexpr double toPhase{4294967296.0 / (hi - lo)};
            static constexpr uint32_t perPoint{(uint32_t)(4294967296ULL / N - 1)};
            static constexpr float toFrac{(float)(N / 4294967296.0)};
            auto phase = (uint32_t)(int64_t)((x - lo) * toPhase);
            auto &p = points[(size_t)(((uint64_t)phase * N) >> 32)];
            return p.value + p.step * ((float)(phase & perPoint) * toFrac);
        }
        else
        {
            static constexpr double toPoint{N / (hi - lo)};
            auto pos = (x - lo) * toPoint;
            // written so a nan is caught too
            if (!(pos >= 0))
                return ends == LUTEnds::HOLD_ENDS ? points[0].value : 0.f;
            if (pos > N)
                return ends == LUTEnds::HOLD_ENDS ? points[N].value : 0.f;
            auto i = (size_t)pos;
            return points[i].value + points[i].step * (float)(pos - i);
        }
    }

  private:
    // side by side, so a read is one cache line
    struct Point
    {
        float value, step;
    };
    alignas(64) Point points[N + 1];
};

namespace lut_functions
{
struct Sin01Phase
{
    static double f(double x) { return std::sin(2 * M_PI * x); }
    static constexpr double lo{0}, hi{1};
    static constexpr LUTEnds ends{LUTEnds::WRAP};
};

struct SinRadians
{
    static double f(double x) { return std::sin(x); }
    static constexpr double lo{0}, hi{2 * M_PI};
    static constexpr LUTEnds ends{LUTEnds::WRAP};
};

template <int Sigmas> struct Gaussian
{
    static double f(double x) { return std::exp(-0.5 * x * x); }
    static constexpr double lo{-Sigmas}, hi{Sigmas};
    static constexpr LUTEnds ends{LUTEnds::ZERO_OUTSIDE};
};
} // namespace lut_functions

// sin(2 pi x), for an oscillator whose phase runs 0 to 1
template <size_t N> using Sin01PhaseLUT = GenericLinearLUT<N, lut_functions::Sin01Phase>;

// sin(x)
template <size_t N> using SinRadiansLUT = GenericLinearLUT<N, lut_functions::SinRadians>;

// exp(-x^2 / 2), peak 1, and 0 past Sigmas either side. It is 3e-4 where it cuts off at 4, and
// 4e-6 at 5
template <size_t N, int Sigmas = 4>
using GaussianLUT = GenericLinearLUT<N, lut_functions::Gaussian<Sigmas>>;
} // namespace sst::basic_blocks::tables
#endif // INCLUDE_SST_BASIC_BLOCKS_TABLES_GENERICLINEARLUT_H
