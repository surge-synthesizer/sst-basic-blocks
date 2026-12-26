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
#include <iostream>
#include <type_traits>
#include <atomic>
#include <cstdlib>
#include <new>

#include "sst/basic-blocks/params/ParamMetadata.h"

namespace pmd = sst::basic_blocks::params;

// Heap-allocation instrumentation for the quanta-mode test below. Replacing the global operator
// new lets us count allocations inside a tight window; it is otherwise a plain malloc wrapper, so
// it does not change behaviour for the rest of the test binary.
namespace
{
std::atomic<uint64_t> gAllocCount{0};
bool gAllocCounting{false};
} // namespace
void *operator new(std::size_t n)
{
    if (gAllocCounting)
        gAllocCount.fetch_add(1, std::memory_order_relaxed);
    auto *p = std::malloc(n == 0 ? 1 : n);
    if (!p)
        throw std::bad_alloc();
    return p;
}
void operator delete(void *p) noexcept { std::free(p); }
void operator delete(void *p, std::size_t) noexcept { std::free(p); }
TEST_CASE("Percent and BiPolar Percent", "[param]")
{
    SECTION("Percent")
    {
        auto p = pmd::ParamMetaData().asPercent();
        std::string ems;
        REQUIRE(p.minVal == 0.f);
        REQUIRE(p.maxVal == 1.f);
        REQUIRE(p.naturalToNormalized01(0.37f) == 0.37f);
        REQUIRE(p.supportsStringConversion);
        REQUIRE(p.valueToString(0.731) == "73.10 %");
        REQUIRE(p.valueToString(0.03123456, pmd::ParamMetaData::FeatureState().withHighPrecision(
                                                true)) == "3.123456 %");
        REQUIRE(*(p.valueFromString(*(p.valueToString(0.731)), ems)) == 0.731f);
        REQUIRE(p.modulationNaturalToString(0, 0.2, true)->summary == "+/- 20.00 %");
    }
    SECTION("PercentBipolar")
    {
        auto p = pmd::ParamMetaData().asPercentBipolar();
        std::string ems;

        REQUIRE(p.minVal == -1.f);
        REQUIRE(p.maxVal == 1.f);
        REQUIRE(p.naturalToNormalized01(0.37f) == 0.5 + 0.5 * 0.37f);
        REQUIRE(p.supportsStringConversion);
        REQUIRE(p.valueToString(0.731) == "73.10 %");
        REQUIRE(*(p.valueFromString(*(p.valueToString(0.731)), ems)) == 0.731f);
        REQUIRE(p.modulationNaturalToString(0, 0.2, true)->summary == "+/- 20.00 %");
    }

    SECTION("Audible Frequency")
    {
        auto p = pmd::ParamMetaData().asAudibleFrequency();

        std::string ems;
        REQUIRE(p.supportsStringConversion);
        REQUIRE(*(p.valueToString(0)) == "440.00 Hz");
        REQUIRE(*(p.valueToString(12)) == "880.00 Hz");
        REQUIRE(*(p.valueFromString("440", ems)) == 0);
        REQUIRE(*(p.valueFromString("220", ems)) == -12);
    }
}
TEST_CASE("Parameter Constructability", "[param]")
{
    SECTION("Default Constructors")
    {
        static_assert(std::is_copy_constructible_v<pmd::ParamMetaData::FeatureState>);
        static_assert(std::is_move_constructible_v<pmd::ParamMetaData::FeatureState>);
        static_assert(std::is_copy_assignable_v<pmd::ParamMetaData::FeatureState>);
        static_assert(std::is_move_assignable_v<pmd::ParamMetaData::FeatureState>);
    }
}

TEST_CASE("Parameter Polarity", "[param]")
{
    SECTION("Polarity Test")
    {
        auto p = pmd::ParamMetaData().withRange(0, 4);
        REQUIRE(p.getPolarity() == pmd::ParamMetaData::Polarity::UNIPOLAR_POSITIVE);
        REQUIRE(p.isUnipolar());
        REQUIRE(!p.isBipolar());
        p = pmd::ParamMetaData().withRange(-4, 4);
        REQUIRE(p.getPolarity() == pmd::ParamMetaData::Polarity::BIPOLAR);
        REQUIRE(p.isBipolar());
        REQUIRE(!p.isUnipolar());

        p = pmd::ParamMetaData().withRange(-4, 0);
        REQUIRE(p.getPolarity() == pmd::ParamMetaData::Polarity::UNIPOLAR_NEGATIVE);
        REQUIRE(p.isUnipolar());
        REQUIRE(!p.isBipolar());

        p = pmd::ParamMetaData().withRange(-4, 7);
        REQUIRE(p.getPolarity() == pmd::ParamMetaData::Polarity::NO_POLARITY);
        REQUIRE(!p.isBipolar());
        REQUIRE(!p.isUnipolar());

        p = pmd::ParamMetaData().withRange(-4, 7).withPolarity(
            pmd::ParamMetaData::Polarity::BIPOLAR);
        REQUIRE(p.getPolarity() == pmd::ParamMetaData::Polarity::BIPOLAR);
    }
}

TEST_CASE("Extended Float Parameter", "[param]")
{
    SECTION("Simple Extend Value to String")
    {
        auto p = pmd::ParamMetaData()
                     .asFloat()
                     .withRange(-2, 4)
                     .withExtendFactors(10)
                     .withLinearScaleFormatting("whoozits");

        auto nonEV = p.valueToString(0.2);
        REQUIRE(nonEV.has_value());
        REQUIRE(*nonEV == "0.20 whoozits");

        auto ev = p.valueToString(0.2, pmd::ParamMetaData::FeatureState().withExtended(true));
        REQUIRE(ev.has_value());
        REQUIRE(*ev == "2.00 whoozits");
    }

    SECTION("Simple Extend String to Value")
    {
        auto p = pmd::ParamMetaData()
                     .asFloat()
                     .withRange(-2, 4)
                     .withExtendFactors(10)
                     .withLinearScaleFormatting("whoozits");

        std::string emsg;
        auto nonEV = p.valueFromString("0.20 whoozits", emsg);
        REQUIRE(nonEV.has_value());
        REQUIRE(*nonEV == 0.2f);

        auto ev = p.valueFromString("2.00 whoozits", emsg,
                                    pmd::ParamMetaData::FeatureState().withExtended(true));
        REQUIRE(ev.has_value());
        REQUIRE(*ev == 0.2f);
    }

    SECTION("AB Extend Value to String")
    {
        auto p = pmd::ParamMetaData()
                     .asFloat()
                     .withRange(0, 4)
                     .withExtendFactors(10, -20)
                     .withLinearScaleFormatting("jimbobs");

        auto nonEV = p.valueToString(0.2);
        REQUIRE(nonEV.has_value());
        REQUIRE(*nonEV == "0.20 jimbobs");

        auto ev = p.valueToString(0.2, pmd::ParamMetaData::FeatureState().withExtended(true));
        REQUIRE(ev.has_value());
        REQUIRE(*ev == "-18.00 jimbobs");
    }

    SECTION("AB Extend String to Value")
    {
        auto p = pmd::ParamMetaData()
                     .asFloat()
                     .withRange(0, 4)
                     .withExtendFactors(10, -20)
                     .withLinearScaleFormatting("jimbobs");

        std::string emsg;
        auto nonEV = p.valueFromString("0.20 jimbobs", emsg);
        REQUIRE(nonEV.has_value());
        REQUIRE(*nonEV == 0.2f);

        auto ev = p.valueFromString("-18.00 jimbobs", emsg,
                                    pmd::ParamMetaData::FeatureState().withExtended(true));
        REQUIRE(ev.has_value());
        REQUIRE(*ev == 0.2f);
    }
}

TEST_CASE("Alternate Scales Above and Below", "[param]")
{
    SECTION("Linear no alternate")
    {
        auto p = pmd::ParamMetaData().asFloat().withRange(0, 10).withLinearScaleFormatting("s");

        REQUIRE(*(p.valueToString(0.2)) == "0.20 s");
        REQUIRE(*(p.valueToString(1.2)) == "1.20 s");
        REQUIRE(*(p.valueToString(4.2)) == "4.20 s");

        std::string em;
        REQUIRE(*(p.valueFromString("0.20 s", em)) == Approx(0.2f));
        REQUIRE(*(p.valueFromString("1.20 s", em)) == Approx(1.2f));
        REQUIRE(*(p.valueFromString("4.20 s", em)) == Approx(4.2f));
    }

    SECTION("Linear no alternate with offset")
    {
        auto p = pmd::ParamMetaData().asFloat().withLinearScaleFormatting("%", 1.f, 0.5f);

        REQUIRE(*(p.valueToString(0.2)) == "0.70 %");
        REQUIRE(*(p.valueToString(0.5)) == "1.00 %");
        REQUIRE(*(p.valueToString(0.9)) == "1.40 %");

        std::string em;
        REQUIRE(*(p.valueFromString("0.70 %", em)) == Approx(0.2));
        REQUIRE(*(p.valueFromString("1.00 %", em)) == Approx(0.5));
        REQUIRE(*(p.valueFromString("1.40 %", em)) == Approx(0.9));
    }

    SECTION("Linear no alternate with scale and offset")
    {
        auto p = pmd::ParamMetaData().asFloat().withRange(0, 1).withLinearScaleFormatting(
            "%", 47.5f, 50.f);

        REQUIRE(*(p.valueToString(0.0)) == "50.00 %");
        REQUIRE(*(p.valueToString(0.5)) == "73.75 %");
        REQUIRE(*(p.valueToString(1.0)) == "97.50 %");

        std::string em;
        REQUIRE(*(p.valueFromString("50.00 %", em)) == Approx(0.0));
        REQUIRE(*(p.valueFromString("73.75 %", em)) == Approx(0.5));
        REQUIRE(*(p.valueFromString("97.50 %", em)) == Approx(1.0));
    }

    SECTION("Linear alternate below")
    {
        auto p = pmd::ParamMetaData()
                     .asFloat()
                     .withRange(0, 10)
                     .withLinearScaleFormatting("s")
                     .withDisplayRescalingBelow(1.f, 1000.f, "ms");

        REQUIRE(*(p.valueToString(0.2)) == "200.00 ms");
        REQUIRE(*(p.valueToString(1.2)) == "1.20 s");
        REQUIRE(*(p.valueToString(4.2)) == "4.20 s");

        std::string em;
        REQUIRE(*(p.valueFromString("0.20 s", em)) == Approx(0.2f));
        REQUIRE(*(p.valueFromString("200.00 ms", em)) == Approx(0.2f));
        REQUIRE(*(p.valueFromString("1.20 s", em)) == Approx(1.2f));
        REQUIRE(*(p.valueFromString("4.20 s", em)) == Approx(4.2f));
        REQUIRE(*(p.valueFromString("4.20", em)) == Approx(4.2f));
    }

    SECTION("Linear alternate below with typein default")
    {
        auto p = pmd::ParamMetaData()
                     .asFloat()
                     .withRange(0, 10)
                     .withLinearScaleFormatting("s")
                     .withDisplayRescalingBelow(1.f, 1000.f, "ms")
                     .withAlternateAsDefaultFromStringUnit(true);

        REQUIRE(*(p.valueToString(0.2)) == "200.00 ms");
        REQUIRE(*(p.valueToString(1.2)) == "1.20 s");
        REQUIRE(*(p.valueToString(4.2)) == "4.20 s");

        std::string em;
        REQUIRE(*(p.valueFromString("0.20 s", em)) == Approx(0.2f));
        REQUIRE(*(p.valueFromString("200.00 ms", em)) == Approx(0.2f));
        REQUIRE(*(p.valueFromString("1.20 s", em)) == Approx(1.2f));
        REQUIRE(*(p.valueFromString("4.20 s", em)) == Approx(4.2f));
        REQUIRE(*(p.valueFromString("200", em)) == Approx(0.2f));
    }

    SECTION("Linear alternate above")
    {
        auto p = pmd::ParamMetaData()
                     .asFloat()
                     .withRange(100, 10000)
                     .withLinearScaleFormatting("Hz")
                     .withDisplayRescalingAbove(1000.f, 0.001f, "kHz");

        REQUIRE(*(p.valueToString(400)) == "400.00 Hz");
        REQUIRE(*(p.valueToString(1100)) == "1.10 kHz");
        REQUIRE(*(p.valueToString(9840)) == "9.84 kHz");

        std::string em;
        REQUIRE(*(p.valueFromString("400 Hz", em)) == Approx(400.f));
        REQUIRE(*(p.valueFromString("1100 Hz", em)) == Approx(1100.f));
        REQUIRE(*(p.valueFromString("1.10 kHz", em)) == Approx(1100.f));
        REQUIRE(*(p.valueFromString("9840 Hz", em)) == Approx(9840.f));
        REQUIRE(*(p.valueFromString("9.84 kHz", em)) == Approx(9840.f));
    }

    SECTION("Linear alternate above Substring")
    {
        auto p = pmd::ParamMetaData()
                     .asFloat()
                     .withRange(100, 10000)
                     .withLinearScaleFormatting("ms")
                     .withDisplayRescalingAbove(1000.f, 0.001f, "s");

        REQUIRE(*(p.valueToString(400)) == "400.00 ms");
        REQUIRE(*(p.valueToString(1100)) == "1.10 s");
        REQUIRE(*(p.valueToString(9840)) == "9.84 s");

        std::string em;
        REQUIRE(*(p.valueFromString("400 ms", em)) == Approx(400.f));
        REQUIRE(*(p.valueFromString("1100 ms", em)) == Approx(1100.f));
        REQUIRE(*(p.valueFromString("1.10 s", em)) == Approx(1100.f));
        REQUIRE(*(p.valueFromString("9840 ms", em)) == Approx(9840.f));
        REQUIRE(*(p.valueFromString("9840", em)) == Approx(9840.f));
        REQUIRE(*(p.valueFromString("9.84 s", em)) == Approx(9840.f));
    }

    SECTION("Two To The alternate above Substring")
    {
        auto p = pmd::ParamMetaData()
                     .asFloat()
                     .withRange(-3, 5)
                     .withATwoToTheBFormatting(1000, 1, "ms")
                     .withDisplayRescalingAbove(1000.f, 0.001f, "s");

        REQUIRE(*(p.valueToString(-1)) == "500.00 ms");
        REQUIRE(*(p.valueToString(-2)) == "250.00 ms");
        REQUIRE(*(p.valueToString(2)) == "4.00 s");

        std::string em;
        REQUIRE(*(p.valueFromString("500 ms", em)) == Approx(-1.f));
        REQUIRE(*(p.valueFromString("2 s", em)) == Approx(1.f));
        REQUIRE(*(p.valueFromString("500", em)) == Approx(-1.f));
    }

    SECTION("Scaled Linear no alternate")
    {
        auto p =
            pmd::ParamMetaData().asFloat().withRange(0, 10).withLinearScaleFormatting("s", 4.f);

        REQUIRE(*(p.valueToString(0.2)) == "0.80 s");
        REQUIRE(*(p.valueToString(1.2)) == "4.80 s");
        REQUIRE(*(p.valueToString(4.2)) == "16.80 s");

        std::string em;
        REQUIRE(*(p.valueFromString("0.80 s", em)) == Approx(0.2f));
        REQUIRE(*(p.valueFromString("4.80 s", em)) == Approx(1.2f));
        REQUIRE(*(p.valueFromString("16.80 s", em)) == Approx(4.2f));
    }

    SECTION("Scaled Linear alternate below")
    {
        auto p = pmd::ParamMetaData()
                     .asFloat()
                     .withRange(0, 10)
                     .withLinearScaleFormatting("s", 4.f)
                     .withDisplayRescalingBelow(1.f, 1000.f, "ms");

        REQUIRE(*(p.valueToString(0.2)) == "800.00 ms");
        REQUIRE(*(p.valueToString(1.2)) == "4.80 s");
        REQUIRE(*(p.valueToString(4.2)) == "16.80 s");

        std::string em;
        REQUIRE(*(p.valueFromString("0.80 s", em)) == Approx(0.2f));
        REQUIRE(*(p.valueFromString("800.00 ms", em)) == Approx(0.2f));
        REQUIRE(*(p.valueFromString("4.80 s", em)) == Approx(1.2f));
        REQUIRE(*(p.valueFromString("16.80 s", em)) == Approx(4.2f));
    }

    SECTION("Scaled Linear alternate above")
    {
        auto p = pmd::ParamMetaData()
                     .asFloat()
                     .withRange(0, 10)
                     .withLinearScaleFormatting("s", 4.f)
                     .withDisplayRescalingAbove(1.f, 0.1f, "ds");

        REQUIRE(*(p.valueToString(0.2)) == "0.80 s");
        REQUIRE(*(p.valueToString(1.2)) == "0.48 ds");
        REQUIRE(*(p.valueToString(4.2)) == "1.68 ds");

        std::string em;
        REQUIRE(*(p.valueFromString("0.80 s", em)) == Approx(0.2f));
        REQUIRE(*(p.valueFromString("4.80 s", em)) == Approx(1.2f));
        REQUIRE(*(p.valueFromString("0.48 ds", em)) == Approx(1.2f));
        REQUIRE(*(p.valueFromString("16.80 s", em)) == Approx(4.2f));
        REQUIRE(*(p.valueFromString("1.68 ds", em)) == Approx(4.2f));
    }

    SECTION("ABX")
    {
        auto p = pmd::ParamMetaData().asEnvelopeTime().withoutDisplayRescaling();

        REQUIRE(*(p.valueToString(0.0)) == "1.00 s");
        REQUIRE(*(p.valueToString(2.0)) == "4.00 s");
        REQUIRE(*(p.valueToString(-1.0)) == "0.50 s");

        std::string em;
        REQUIRE(*(p.valueFromString("1.00 s", em)) == Approx(0.0f));
        REQUIRE(*(p.valueFromString("4.00 0s", em)) == Approx(2.f));
        REQUIRE(*(p.valueFromString("0.50 s", em)) == Approx(-1.f));
    }

    SECTION("ABX Miliseconds")
    {
        auto p = pmd::ParamMetaData().asEnvelopeTime();

        REQUIRE(*(p.valueToString(0.0)) == "1.00 s");
        REQUIRE(*(p.valueToString(2.0)) == "4.00 s");
        REQUIRE(*(p.valueToString(-1.0)) == "500.0 ms");

        std::string em;
        REQUIRE(*(p.valueFromString("1.00 s", em)) == Approx(0.0f));
        REQUIRE(*(p.valueFromString("4.00 0s", em)) == Approx(2.f));
        REQUIRE(*(p.valueFromString("0.50 s", em)) == Approx(-1.f));
        REQUIRE(*(p.valueFromString("500.00 ms", em)) == Approx(-1.f));
    }

    SECTION("With Mlliseconds")
    {
        auto p = pmd::ParamMetaData()
                     .asFloat()
                     .withRange(0, 5)
                     .withLinearScaleFormatting("s")
                     .withMilisecondsBelowOneSecond();

        REQUIRE(*(p.valueToString(0.2)) == "200.0 ms"); // alternate decimal places
        REQUIRE(*(p.valueToString(1.2)) == "1.20 s");
        REQUIRE(*(p.valueToString(4.2)) == "4.20 s");

        std::string em;
        REQUIRE(*(p.valueFromString("0.20 s", em)) == Approx(0.2f));
        REQUIRE(*(p.valueFromString("200.00 ms", em)) == Approx(0.2f));
        REQUIRE(*(p.valueFromString("1.20 s", em)) == Approx(1.2f));
        REQUIRE(*(p.valueFromString("4.20 s", em)) == Approx(4.2f));
        REQUIRE(*(p.valueFromString("173", em)) == Approx(0.173f));
    }
}

TEST_CASE("25 Second Exp", "[param]")
{
    SECTION("To String")
    {
        auto p = pmd::ParamMetaData().as25SecondExpTime();
        REQUIRE(*(p.valueToString(0.8)) == "3.79 s");
        REQUIRE(*(p.valueToString(0.5)) == "221.6 ms");
    }

    SECTION("From String")
    {
        auto p = pmd::ParamMetaData().as25SecondExpTime();
        std::string em;
        // remember these are truncated displays hence the margin
        REQUIRE(*(p.valueFromString("3.79 s", em)) == Approx(0.8f).margin(0.01));
        REQUIRE(*(p.valueFromString("0.22162 s", em)) == Approx(0.5f).margin(0.01));
        REQUIRE(*(p.valueFromString("221.62 ms", em)) == Approx(0.5f).margin(0.01));
        REQUIRE(*(p.valueFromString("221.62", em)) == Approx(0.5f).margin(0.01));
    }

    SECTION("Modulation - large delta stays in seconds (regression: was showing ms)")
    {
        auto p = pmd::ParamMetaData().as25SecondExpTime();
        // 100% modulation from 0: delta is ~25 s, must NOT show "25.00 ms"
        auto md = p.modulationNaturalToString(0, 1.0, true, pmd::ParamMetaData::FeatureState());
        REQUIRE(md.has_value());
        REQUIRE(md->value == "25.00 s");
        REQUIRE(md->summary == "+/- 25.00 s");
    }

    SECTION("Modulation - mixed units: large up, small down")
    {
        // base=0.5 (~221.6ms), mod=0.3 → up=~3.57s, down=~-210ms
        auto p = pmd::ParamMetaData().as25SecondExpTime();
        auto md = p.modulationNaturalToString(0.5, 0.3, true, pmd::ParamMetaData::FeatureState());
        REQUIRE(md.has_value());
        REQUIRE(md->value == "3.57 s");
        REQUIRE(md->summary == "+/- 3.57 s");
        REQUIRE(md->valUp == "3.79 s");
        REQUIRE(md->valDown == "11.2 ms");
        REQUIRE(md->baseValue == "221.6 ms");
        REQUIRE(md->singleLineModulationSummary == "11.2 ms < 221.6 ms > 3.79 s");
    }

    SECTION("Modulation - small delta stays in ms")
    {
        // base=0.5 (~221.6ms), mod=0.05 → small delta, both in ms
        auto p = pmd::ParamMetaData().as25SecondExpTime();
        auto md = p.modulationNaturalToString(0.5, 0.05, true, pmd::ParamMetaData::FeatureState());
        REQUIRE(md.has_value());
        // Check units are ms for both
        REQUIRE(md->value.find("ms") != std::string::npos);
        REQUIRE(md->summary.find("ms") != std::string::npos);
    }

    SECTION("Modulation from string round-trip")
    {
        auto p = pmd::ParamMetaData().as25SecondExpTime();
        std::string em;
        // modulation that takes base=0 to ~25s should decode to ~1.0 natural units
        auto mv = p.modulationNaturalFromString("25.00 s", 0.f, em);
        REQUIRE(mv.has_value());
        REQUIRE(*mv == Approx(1.0f).margin(0.01f));

        // modulation that takes base=0.5 by ~3.57s should decode back
        auto md = p.modulationNaturalToString(0.5, 0.3, true);
        REQUIRE(md.has_value());
        auto mv2 = p.modulationNaturalFromString(md->value, 0.5f, em);
        REQUIRE(mv2.has_value());
        REQUIRE(*mv2 == Approx(0.3f).margin(0.01f));
    }

    SECTION("Temposync modulation shows percent, not ms/s")
    {
        auto p = pmd::ParamMetaData().as25SecondTemposyncableExpTime();
        auto fs = pmd::ParamMetaData::FeatureState().withTemposync(true);

        // depth is a percent of the 0..1 natural range
        auto md = p.modulationNaturalToString(0.5, 0.3, true, fs);
        REQUIRE(md.has_value());
        REQUIRE(md->value == "30.00 %");
        REQUIRE(md->summary == "+/- 30.00 %");
        REQUIRE(md->changeUp == "30.00 %");
        REQUIRE(md->changeDown == "-30.00 %");
        // base/up/down stay in beat-fraction notation
        REQUIRE(md->value.find("ms") == std::string::npos);
        REQUIRE(md->value.find('s') == std::string::npos);

        // unidirectional
        auto mdu = p.modulationNaturalToString(0.2, 0.1, false, fs);
        REQUIRE(mdu.has_value());
        REQUIRE(mdu->value == "10.00 %");
        REQUIRE(mdu->summary == "10.00 %");

        // from-string parses a percent back to natural depth
        std::string em;
        auto mv = p.modulationNaturalFromString("30", 0.5f, em, fs);
        REQUIRE(mv.has_value());
        REQUIRE(*mv == Approx(0.3f).margin(1e-5));

        // round-trip via the displayed value
        auto mv2 = p.modulationNaturalFromString(md->value, 0.5f, em, fs);
        REQUIRE(mv2.has_value());
        REQUIRE(*mv2 == Approx(0.3f).margin(1e-5));
    }
}

TEST_CASE("Temposync type In")
{
    std::vector<std::pair<std::string, std::string>> cases = {
        {"1/32", "1/32 note"},    {"1/16", "1/16 note"},     {"1/8", "1/8 note"},
        {"1/4", "1/4 note"},      {"1/2", "1/2 note"},       {"1", "whole note"},
        {"1W", "whole note"},     {"2", "2 whole notes"},    {"2W", "2 whole notes"},

        {"1/4 d", "1/4 dotted"},  {"1/4 .", "1/4 dotted"},   {"1/4.", "1/4 dotted"},
        {"1/4d", "1/4 dotted"},

        {"1/8 t", "1/8 triplet"}, {"1/16t", "1/16 triplet"},

        {"1/4 t", "1/4 triplet"}, {"1/4t", "1/4 triplet"},   {"1/2t", "1/2 triplet"},
        {"1T", "whole triplet"},
    };
    for (const auto &[in, out] : cases)
    {
        DYNAMIC_SECTION("Convert " << in << " to " << out)
        {
            auto p = pmd::ParamMetaData().asLfoRate();
            auto v = p.valueFromTemposyncNotation(in);
            REQUIRE(v.has_value());
            auto s = p.valueToString(*v, pmd::ParamMetaData::FeatureState().withTemposync(true));
            REQUIRE(s.has_value());
            INFO("Result is " << *s << " " << *v);
            REQUIRE(*s == out);
        }
    }
}

TEST_CASE("Type-ins accept either decimal separator")
{
    // std::stof follows LC_NUMERIC, so a comma-decimal type-in silently lost its
    // fraction on a dot-decimal host, and the reverse everywhere else. This needs
    // no locale juggling to demonstrate: under the C locale std::stof("0,5")
    // stops at the comma and yields 0, so these assertions fail on the old path
    // on any runner.
    auto p = pmd::ParamMetaData().asFloat().withRange(-1.f, 1.f).withLinearScaleFormatting("x");
    std::string em;

    // dereferencing the optional without asking would core dump on a nullopt
    // instead of failing, so check first and then compare
    auto reads = [&p, &em](const char *in, double expected) {
        auto v = p.valueFromString(in, em);
        REQUIRE(v.has_value());
        REQUIRE(*v == Approx(expected));
    };

    SECTION("either separator reads the same value")
    {
        reads("0.5", 0.5);
        reads("0,5", 0.5);
        reads("-0,25", -0.25);
        reads("-0.25", -0.25);
    }

    SECTION("unit suffixes still work with either separator")
    {
        reads("0,5 x", 0.5);
        reads("0.5 x", 0.5);
    }
}

TEST_CASE("Malformed type-in returns nullopt rather than throwing")
{
    // valueFromString hands back a std::optional, so input it cannot parse has to
    // come back as nullopt. Every float display scale wraps its std::stof for that
    // reason except LOGARITHMIC, which let std::invalid_argument escape to the
    // caller - and an empty field is the easy way to hit it.
    auto lg = pmd::ParamMetaData().asFloat().withRange(0.1f, 100.f).withLogarithmicFormating("Hz");
    auto ln = pmd::ParamMetaData().asFloat().withRange(0.f, 1.f).withLinearScaleFormatting("x");

    for (const auto &bad : {std::string("banana"), std::string(""), std::string("   ")})
    {
        DYNAMIC_SECTION("LOGARITHMIC rejects '" << bad << "'")
        {
            std::string em;
            std::optional<float> r;
            REQUIRE_NOTHROW(r = lg.valueFromString(bad, em));
            REQUIRE(!r.has_value());
        }

        // the sibling scale already behaved; keep it honest that we match it
        DYNAMIC_SECTION("LINEAR rejects '" << bad << "'")
        {
            std::string em;
            std::optional<float> r;
            REQUIRE_NOTHROW(r = ln.valueFromString(bad, em));
            REQUIRE(!r.has_value());
        }
    }

    SECTION("well formed input still parses")
    {
        std::string em;
        REQUIRE(lg.valueFromString("10", em).has_value());
    }
}

TEST_CASE("Malformed temposync notation returns nullopt rather than throwing")
{
    auto p = pmd::ParamMetaData().asLfoRate();

    // A digit anywhere in the numeric part is not a digit on both sides of the
    // slash, so a half-typed fraction reached std::stoi with an empty side, and a
    // long run of digits overflowed int. "1/" is simply what is on screen partway
    // through typing "1/4".
    for (const auto &bad : {std::string("1/"), std::string("/4"), std::string("999999999999"),
                            std::string("1/999999999999")})
    {
        DYNAMIC_SECTION("rejects '" << bad << "'")
        {
            std::optional<float> v;
            REQUIRE_NOTHROW(v = p.valueFromTemposyncNotation(bad));
            REQUIRE(!v.has_value());
        }
    }

    SECTION("the well formed neighbour still parses")
    {
        REQUIRE(p.valueFromTemposyncNotation("1/4").has_value());
    }
}

TEST_CASE("Temposync ZERO_ONE flavor dispatch")
{
    namespace ts = sst::basic_blocks::tables::temposync;
    using Z = ts::ZeroOne;

    auto p = pmd::ParamMetaData().asFloat().withRange(0.f, 1.f).temposyncable().withTemposyncFlavor(
        ts::Flavor::ZERO_ONE);
    auto fs = pmd::ParamMetaData::FeatureState().withTemposync(true);

    SECTION("snap + notation dispatch to the ZeroOne/Note path for every grid value")
    {
        for (int i = 0; i < Z::nEntries; ++i)
        {
            float v = Z::zeroOneFromIndex(i);
            REQUIRE(p.snapToTemposync(v) == Approx(Z::snap(v)));
            REQUIRE(p.temposyncNotation(v) == ts::toString(Z::fromFloat(v)));
        }
    }

    SECTION("valueToString renders the ZeroOne note (not the 2^x convention)")
    {
        float q = Z::zeroOneFromIndex(Z::indexFor(0 - Z::minExp, ts::Note::Straight));
        auto s = p.valueToString(q, fs);
        REQUIRE(s.has_value());
        REQUIRE(*s == "1/4 note");
    }

    SECTION("typed compact note decodes through ZeroOne")
    {
        auto v = p.valueFromTemposyncNotation("1/8 T");
        REQUIRE(v.has_value());
        auto n = Z::fromFloat(*v);
        REQUIRE(n.exponent == -1); // 1/8 == exponent -1 on the quarter==0 scale
        REQUIRE(n.modifier == ts::Note::Triplet);
    }

    SECTION("zero-stage flavor renders index 0 as a true zero")
    {
        auto pz = pmd::ParamMetaData()
                      .asFloat()
                      .withRange(0.f, 1.f)
                      .temposyncable()
                      .withTemposyncFlavor(ts::Flavor::ZERO_ONE)
                      .withTemposyncZeroStage();
        auto fz = pmd::ParamMetaData::FeatureState().withTemposync(true);
        REQUIRE(*pz.valueToString(0.f, fz) == "0 s");
        REQUIRE(*pz.valueToString(Z::zeroOneFromIndex(1), fz) == ts::toString(Z::entries[1]));
        // without the zero stage, index 0 is the smallest note
        REQUIRE(*p.valueToString(0.f, fs) == ts::toString(Z::entries[0]));
    }
}

TEST_CASE("Two to the X Formatting")
{
    SECTION("Basic AB")
    {
        auto p = pmd::ParamMetaData().withATwoToTheBFormatting(5, 3, "foo").withRange(0, 3);
        auto v = p.valueToString(3); // so 5 * 2 ^ 3 * 3 = 4 * 2^9 = 2560
        REQUIRE(v.has_value());
        REQUIRE(*v == "2560.00 foo");

        std::string em;
        auto vv = p.valueFromString(*v, em);
        REQUIRE(vv.has_value());
        REQUIRE(*vv == 3);
    }
    SECTION("Basic ABC")
    {
        auto p =
            pmd::ParamMetaData().withATwoToTheBPlusCFormatting(3, 2, -1, "foo").withRange(0, 3);
        auto v = p.valueToString(2); // so 3 * 2 ^ 2*2-1 = 3 * 2^3-1 = 3 * 2^3 == 24
        REQUIRE(v.has_value());
        REQUIRE(*v == "24.00 foo");

        std::string em;
        auto vv = p.valueFromString(*v, em);
        REQUIRE(vv.has_value());
        REQUIRE(*vv == 2);
    }

    SECTION("Basic ABCD")
    {
        auto p = pmd::ParamMetaData()
                     .withATwoToTheBPlusCPlusDFormatting(3, 2, -1, -14, "foo")
                     .withRange(0, 3);
        auto v = p.valueToString(2); // so 3 * 2 ^ 2*2-1  -14 = 3 * 2^3-1 -14 = 3 * 2^3 -14 == 10
        REQUIRE(v.has_value());
        REQUIRE(*v == "10.00 foo");

        std::string em;
        auto vv = p.valueFromString(*v, em);
        REQUIRE(vv.has_value());
        REQUIRE(*vv == 2);
    }

    SECTION("AeB")
    {
        auto p =
            pmd::ParamMetaData().withAExpBPlusCPlusDFormatting(3, 2, 0, 0, "foo").withRange(0, 3);
        auto v = p.valueToString(2); // so 3 e^4
        REQUIRE(v.has_value());
        REQUIRE(*v == "163.79 foo");

        std::string em;
        auto vv = p.valueFromString(*v, em);
        REQUIRE(vv.has_value());
        REQUIRE(*vv == Approx(2).margin(1e-4));
    }

    SECTION("AeBCD")
    {
        auto p = pmd::ParamMetaData()
                     .withAExpBPlusCPlusDFormatting(3, 2, -1, -17, "foo")
                     .withRange(0, 3);
        auto v = p.valueToString(2); // so 3 e^(4-1) - 17
        REQUIRE(v.has_value());
        REQUIRE(*v == "43.26 foo");

        std::string em;
        auto vv = p.valueFromString(*v, em);
        REQUIRE(vv.has_value());
        REQUIRE(*vv == Approx(2).margin(1e-4));
    }

    SECTION("OBXF Log")
    {

        auto logsc = [](float param, const float min, const float max, const float rolloff) {
            return ((expf(param * logf(rolloff + 1.f)) - 1.f) / (rolloff)) * (max - min) + min;
        };
        auto p = pmd::ParamMetaData().withOBXFLogScale(0.2, 17, 23, "foo").withRange(0, 3);
        auto v = p.valueToString(2.1);
        auto vc = logsc(2.1, 0.2, 17, 23);
        REQUIRE(vc == Approx(577.59894));
        REQUIRE(v.has_value());
        REQUIRE(*v == "577.60 foo");
    }
}

TEST_CASE("A Value To The B Display Scale", "[param]")
{
    using FS = pmd::ParamMetaData::FeatureState;
    std::string em;
    auto cubic =
        pmd::ParamMetaData().asFloat().withRange(-1, 1).withDefault(0).withAValueToTheBFormatting(
            10, 3, "%");

    SECTION("To string on both sides of zero")
    {
        REQUIRE(cubic.supportsStringConversion);
        REQUIRE(*cubic.valueToString(1) == "10.00 %");
        REQUIRE(*cubic.valueToString(0.5) == "1.25 %");
        REQUIRE(*cubic.valueToString(0) == "0.00 %");
        REQUIRE(*cubic.valueToString(-0.5) == "-1.25 %");
        REQUIRE(*cubic.valueToString(-1) == "-10.00 %");
    }

    SECTION("Precision and units follow the feature state")
    {
        REQUIRE(*cubic.valueToString(0.5, FS().withHighPrecision(true)) == "1.250000 %");
        REQUIRE(*cubic.valueToString(-0.5, FS().withNoUnits(true)) == "-1.25");
        REQUIRE(*cubic.withDecimalPlaces(3).valueToString(0.5) == "1.250 %");
    }

    SECTION("From string on both sides of zero")
    {
        for (auto [text, value] : {std::pair{"1.25 %", 0.5f},
                                   {"-1.25 %", -0.5f},
                                   {"1.25", 0.5f},
                                   {"0", 0.f},
                                   {"10 %", 1.f},
                                   {"-10 %", -1.f}})
        {
            INFO(text);
            auto v = cubic.valueFromString(text, em);
            REQUIRE(v.has_value());
            REQUIRE(*v == Approx(value).margin(1e-5));
        }
    }

    SECTION("From string refuses what it cannot reach or read")
    {
        for (auto text : {"10.1 %", "-10.1 %", "100", "hello", ""})
        {
            INFO("'" << text << "'");
            em.clear();
            REQUIRE(!cubic.valueFromString(text, em).has_value());
            REQUIRE(!em.empty());
        }
    }

    SECTION("Round trips over exponents, offsets and signs of A")
    {
        for (auto A : {10.f, -4.f})
            for (auto B : {0.5f, 1.f, 2.f, 2.5f, 3.f, 4.f})
                for (auto C : {0.f, -0.25f, 0.5f})
                    for (auto D : {0.f, 7.f})
                    {
                        auto p = pmd::ParamMetaData()
                                     .asFloat()
                                     .withRange(-1, 1)
                                     .withAValuePlusCToTheBPlusDFormatting(A, B, C, D, "u");
                        for (int i = -10; i <= 10; ++i)
                        {
                            auto v = i / 10.f;
                            INFO("A " << A << " B " << B << " C " << C << " D " << D << " v " << v);
                            auto u = (double)v + C;
                            auto want = A * (u < 0 ? -1 : 1) * std::pow(std::fabs(u), B) + D;
                            REQUIRE(p.valueToTheB(v) == Approx(want).margin(1e-6));

                            auto s = p.valueToString(v, FS().withHighPrecision(true));
                            REQUIRE(s.has_value());
                            auto r = p.valueFromString(*s, em);
                            REQUIRE(r.has_value());
                            // the text has six places, and the inverse is steep about zero
                            REQUIRE(p.valueToTheB(*r) == Approx(want).margin(2e-5));
                        }
                    }
    }

    SECTION("C and D shift the value and the display")
    {
        auto c = pmd::ParamMetaData().asFloat().withRange(0, 3).withAValuePlusCToTheBFormatting(
            2, 2, 1, "u");
        REQUIRE(*c.valueToString(2) == "18.00 u"); // 2 (2 + 1)^2
        REQUIRE(*c.valueFromString("18 u", em) == Approx(2));

        auto d =
            pmd::ParamMetaData().asFloat().withRange(0, 3).withAValuePlusCToTheBPlusDFormatting(
                2, 2, 1, -5, "u");
        REQUIRE(*d.valueToString(2) == "13.00 u");
        REQUIRE(*d.valueFromString("13 u", em) == Approx(2));
    }

    SECTION("An even power keeps its sign")
    {
        auto p =
            pmd::ParamMetaData().asFloat().withRange(-1, 1).withAValueToTheBFormatting(8, 2, "u");
        REQUIRE(*p.valueToString(-0.5) == "-2.00 u");
        REQUIRE(*p.valueFromString("-2 u", em) == Approx(-0.5));
    }

    SECTION("Alternate units switch on size, not sign")
    {
        auto p = pmd::ParamMetaData()
                     .asFloat()
                     .withRange(-2, 2)
                     .withAValueToTheBFormatting(1, 3, "s")
                     .withMilisecondsBelowOneSecond();
        auto up = p.valueToString(0.5), dn = p.valueToString(-0.5);
        REQUIRE(up->find("125.0") == 0);
        REQUIRE(up->find(" ms") != std::string::npos);
        REQUIRE(*dn == "-" + *up);
        REQUIRE(p.valueToString(-2)->find("ms") == std::string::npos);
        REQUIRE(*p.valueFromString(*up, em) == Approx(0.5));
        REQUIRE(*p.valueFromString(*dn, em) == Approx(-0.5));
        REQUIRE(*p.valueToString(0.5, FS().withNoUnits(true).withHighPrecision(true)) ==
                "0.125000");
    }

    SECTION("Extended values")
    {
        auto p = cubic.extendable().withExtendFactors(2.f);
        auto ext = FS().withExtended(true);
        REQUIRE(*p.valueToString(0.5, ext) == "10.00 %");
        REQUIRE(*p.valueFromString("10 %", em, ext) == Approx(0.5));

        // 10 (2 * 0.75)^3 - 10 (2 * 0.5)^3
        auto md = p.modulationNaturalToString(0.5, 0.25, true, ext);
        REQUIRE(md->value == "23.75 %");
        REQUIRE(*p.modulationNaturalFromString(md->value, 0.5, em, ext) ==
                Approx(0.25).margin(1e-3));
    }

    SECTION("Quantizes to round display values")
    {
        auto p = cubic.withQuantizedInterval(0.5f);
        REQUIRE(p.valueToTheB(p.quantize(0.5)) == Approx(1.5).margin(1e-4));
        REQUIRE(p.valueToTheB(p.quantize(-0.51)) == Approx(-1.5).margin(1e-4));
        REQUIRE(p.quantize(0.1) == Approx(0).margin(1e-6));
        REQUIRE(p.quantize(1) == 1);
        REQUIRE(p.quantize(-1) == -1);

        auto s = cubic.withQuantizedStepCount(20);
        REQUIRE(s.valueToTheB(s.quantize(0.6)) == Approx(2).margin(1e-4));

        for (int i = -20; i <= 20; ++i)
        {
            auto q = p.quantize(i / 20.f);
            INFO(i);
            REQUIRE(p.quantize(q) == Approx(q).margin(1e-6));
        }
    }

    SECTION("Modulation display, whose up and down differ")
    {
        // 10 * 0.6^3 = 2.16, 10 * 0.4^3 = 0.64
        auto md = cubic.modulationNaturalToString(0.5, 0.1, true);
        REQUIRE(md.has_value());
        REQUIRE(md->value == "0.91 %");
        REQUIRE(md->summary == "+/- 0.91 %");
        REQUIRE(md->changeUp == "0.91 %");
        REQUIRE(md->changeDown == "-0.61 %");
        REQUIRE(md->baseValue == "1.25 %");
        REQUIRE(md->valUp == "2.16 %");
        REQUIRE(md->valDown == "0.64 %");
        REQUIRE(md->singleLineModulationSummary == "0.64 % < 1.25 % > 2.16 %");

        auto uni = cubic.modulationNaturalToString(0.5, 0.1, false);
        REQUIRE(uni->summary == "0.91 %");
        REQUIRE(uni->changeDown.empty());
        REQUIRE(uni->valDown.empty());
    }

    SECTION("Modulation about a negative base and through zero")
    {
        auto md = cubic.modulationNaturalToString(-0.5, 0.1, true);
        REQUIRE(md->value == "0.61 %");
        REQUIRE(md->changeDown == "-0.91 %");
        REQUIRE(md->valUp == "-0.64 %");
        REQUIRE(md->valDown == "-2.16 %");

        auto across = cubic.modulationNaturalToString(0.1, 0.6, true);
        REQUIRE(across->valUp == "3.43 %");
        REQUIRE(across->valDown == "-1.25 %");

        auto inverted = cubic.modulationNaturalToString(0.5, -0.1, true);
        REQUIRE(inverted->summary == "-/+ 0.61 %");
    }

    SECTION("Modulation past the ends")
    {
        auto md = cubic.modulationNaturalToString(-0.8, 0.5, true);
        REQUIRE(md->valDown == "<-10.00 %");
        REQUIRE(md->changeDown == "<-4.88 %");

        auto un =
            cubic.modulationNaturalToString(0.5, 1.5, true, FS().withModulationClamped(false));
        REQUIRE(un->valUp == "80.00 %");
    }

    SECTION("Modulation from string round trips")
    {
        for (auto base : {-0.8f, -0.5f, 0.f, 0.3f, 1.f})
            for (auto depth : {-2.f, -1.2f, -0.4f, 0.4f, 1.2f, 2.f})
            {
                INFO("base " << base << " depth " << depth);
                auto md = cubic.modulationNaturalToString(base, depth, false,
                                                          FS().withModulationClamped(false));
                auto r = cubic.modulationNaturalFromString(md->value, base, em);
                REQUIRE(r.has_value());
                REQUIRE(cubic.valueToTheB(base + *r) ==
                        Approx(cubic.valueToTheB(base + depth)).margin(0.006));
            }
    }

    SECTION("Modulation from string with C and D")
    {
        auto p =
            pmd::ParamMetaData().asFloat().withRange(0, 3).withAValuePlusCToTheBPlusDFormatting(
                2, 2, 1, -5, "u");
        auto md = p.modulationNaturalToString(1, 1, false);
        REQUIRE(md->value == "10.00 u"); // 13 - 3
        REQUIRE(*p.modulationNaturalFromString(md->value, 1, em) == Approx(1));
    }

    SECTION("Modulation from string refuses what it cannot reach or read")
    {
        // the deepest from 0 is a throw of 2, so 80%
        REQUIRE(*cubic.modulationNaturalFromString("80 %", 0, em) == Approx(2));
        for (auto text : {"80.1 %", "-80.1 %", "hello"})
        {
            INFO(text);
            em.clear();
            REQUIRE(!cubic.modulationNaturalFromString(text, 0, em).has_value());
            REQUIRE(!em.empty());
        }
    }

    SECTION("Quanta only keeps the curve without the strings")
    {
        auto p = pmd::ParamMetaData().asFloat().withRange(-1, 1);
        p.quantaOnly = true;
        auto q = p.withAValueToTheBFormatting(10, 3, "%");
        REQUIRE(q.unit.empty());
        REQUIRE(q.valueToTheB(-0.5) == Approx(-1.25));
        REQUIRE(!q.valueToString(0.5).has_value());
    }
}

TEST_CASE("Modulation Natural To String", "[param]")
{
    SECTION("Linear - symmetric bipolar")
    {
        auto p = pmd::ParamMetaData().asPercent();
        // base=0.5, mod=0.2 bipolar
        auto md = p.modulationNaturalToString(0.5, 0.2, true);
        REQUIRE(md.has_value());
        REQUIRE(md->value == "20.00 %");
        REQUIRE(md->summary == "+/- 20.00 %");
        REQUIRE(md->changeUp == "20.00 %");
        REQUIRE(md->changeDown == "-20.00 %");
        REQUIRE(md->valUp == "70.00 %");
        REQUIRE(md->valDown == "30.00 %");
    }

    SECTION("Linear - unipolar")
    {
        auto p = pmd::ParamMetaData().asPercent();
        auto md = p.modulationNaturalToString(0.5, 0.2, false);
        REQUIRE(md.has_value());
        REQUIRE(md->summary == "20.00 %");
        REQUIRE(md->changeDown.empty());
        REQUIRE(md->valDown.empty());
    }

    SECTION("Linear from string round-trip")
    {
        auto p = pmd::ParamMetaData().asPercent();
        std::string em;
        auto mv = p.modulationNaturalFromString("20.0 %", 0.5f, em);
        REQUIRE(mv.has_value());
        REQUIRE(*mv == Approx(0.2f).margin(0.001f));

        auto mv2 = p.modulationNaturalFromString("10.0 %", 0.5f, em);
        REQUIRE(mv2.has_value());
        REQUIRE(*mv2 == Approx(0.1f).margin(0.001f));
    }

    SECTION("A_TWO_TO_THE_B (envelope time) modulation display")
    {
        // asEnvelopeTime: 2^val seconds, val in [-8,5]
        // val=0 -> 1s, val=-1 -> 0.5s, val=2 -> 4s
        auto p = pmd::ParamMetaData().asEnvelopeTime();

        // base=0 (1s), mod=1 bipolar -> up to 2s, down to 0.5s
        auto md = p.modulationNaturalToString(0, 1.0, true);
        REQUIRE(md.has_value());
        // du = 2 - 1 = 1 s
        REQUIRE(md->value == "1.00 s");
        REQUIRE(md->summary == "+/- 1.00 s");
        // with ms below a second the endpoints carry their own units
        REQUIRE(md->valUp == "2.00 s");
        REQUIRE(md->valDown == "500.0 ms");
        REQUIRE(md->changeUp == "1.00 s");
        REQUIRE(md->changeDown == "-500.0 ms");
    }

    SECTION("A_TWO_TO_THE_B from string round-trip (envelope time)")
    {
        auto p = pmd::ParamMetaData().asEnvelopeTime();
        std::string em;
        // typing "1.00" should decode to +1 natural unit (takes 1s base to 2s)
        auto mv = p.modulationNaturalFromString("1.00 s", 0.f, em);
        REQUIRE(mv.has_value());
        REQUIRE(*mv == Approx(1.0f).margin(0.01f));

        // round-trip: display -> parse -> same value
        auto md = p.modulationNaturalToString(0, 2.0, true);
        REQUIRE(md.has_value());
        auto mv2 = p.modulationNaturalFromString(md->value, 0.f, em);
        REQUIRE(mv2.has_value());
        REQUIRE(*mv2 == Approx(2.0f).margin(0.01f));
    }

    SECTION("A_TWO_TO_THE_B from string with C and D")
    {
        std::string em;
        for (auto A : {3.f, -3.f})
            for (auto C : {0.f, -1.f, 2.f})
                for (auto D : {0.f, 5.f, -14.f})
                {
                    auto p = pmd::ParamMetaData()
                                 .asFloat()
                                 .withRange(0, 3)
                                 .withATwoToTheBPlusCPlusDFormatting(A, 2, C, D, "u");
                    for (auto depth : {-1.f, -0.5f, 0.5f, 1.f})
                    {
                        INFO("A " << A << " C " << C << " D " << D << " depth " << depth);
                        auto md = p.modulationNaturalToString(1.5, depth, false);
                        auto mv = p.modulationNaturalFromString(md->value, 1.5, em);
                        REQUIRE(mv.has_value());
                        REQUIRE(*mv == Approx(depth).margin(0.01));
                    }
                }
    }

    SECTION("A_TWO_TO_THE_B from string is limited by depth, not by where it lands")
    {
        // 2^-8 s to 2^-2 s, so where a depth lands is further from zero than the range is wide
        auto p = pmd::ParamMetaData().asLog2SecondsRange(-8.f, -2.f, -4.f);
        std::string em;
        auto md = p.modulationNaturalToString(-4, -3, false);
        auto mv = p.modulationNaturalFromString(md->value, -4, em);
        REQUIRE(mv.has_value());
        REQUIRE(*mv == Approx(-3).margin(0.02));

        // the full range up from the bottom
        md = p.modulationNaturalToString(-8, 6, false);
        mv = p.modulationNaturalFromString(md->value, -8, em);
        REQUIRE(mv.has_value());
        REQUIRE(*mv == Approx(6).margin(0.01));

        // 2^-4 less 100 ms is below nothing, and 10 s is past the full depth
        for (auto text : {"-100 ms", "10 s", "hello"})
        {
            INFO(text);
            em.clear();
            REQUIRE(!p.modulationNaturalFromString(text, -4, em).has_value());
            REQUIRE(!em.empty());
        }
    }

    SECTION("CUBED_AS_DECIBEL modulation display")
    {
        auto p = pmd::ParamMetaData().asCubicDecibelAttenuation();
        // val=1 is 0dB, val=0 is -inf
        // up is 60 log10(0.6 / 0.5), down is 60 log10(0.4 / 0.5)
        auto md = p.modulationNaturalToString(0.5, 0.1, true);
        REQUIRE(md.has_value());
        REQUIRE(md->value == "4.75 dB");
        REQUIRE(md->summary == "+/- 4.75 dB");
        REQUIRE(md->changeDown == "-5.81 dB");
        REQUIRE(md->valUp == "-13.31 dB");
        REQUIRE(md->valDown == "-23.88 dB");
    }

    SECTION("CUBED_AS_DECIBEL from string round-trip")
    {
        auto p = pmd::ParamMetaData().asCubicDecibelAttenuation();
        std::string em;
        // 6dB up from base of 1.0 -> natural offset
        auto mv = p.modulationNaturalFromString("6.0", 1.0f, em);
        REQUIRE(mv.has_value());
        // base=1 (0dB), +6dB → amplitude doubles → val = cbrt(2) - 1 ≈ 0.26
        REQUIRE(*mv == Approx(std::cbrt(2.0) - 1.0).margin(0.01));
    }
}

TEST_CASE("Modulation Endpoints and Alternate Units", "[param]")
{
    SECTION("Linear endpoints stop at the range ends")
    {
        auto p = pmd::ParamMetaData().asPercent();
        auto md = p.modulationNaturalToString(0.8, 0.5, true);
        REQUIRE(md.has_value());
        REQUIRE(md->value == ">20.00 %");
        REQUIRE(md->changeUp == ">20.00 %");
        REQUIRE(md->changeDown == "-50.00 %");
        REQUIRE(md->valUp == ">100.00 %");
        REQUIRE(md->valDown == "30.00 %");

        auto unclamped = p.modulationNaturalToString(
            0.8, 0.5, true, pmd::ParamMetaData::FeatureState().withModulationClamped(false));
        REQUIRE(unclamped->value == "50.00 %");
        REQUIRE(unclamped->valUp == "130.00 %");
    }

    SECTION("Linear offset applies to values, not distances")
    {
        auto p = pmd::ParamMetaData().asFloat().withRange(0, 10).withLinearScaleFormatting("u", 2.f,
                                                                                           100.f);
        auto md = p.modulationNaturalToString(2, 1, true);
        REQUIRE(md->value == "2.00 u");
        REQUIRE(md->baseValue == "104.00 u");
        REQUIRE(md->valUp == "106.00 u");
        REQUIRE(md->valDown == "102.00 u");
    }

    SECTION("Harmonic endpoints are ordinals like the base")
    {
        auto p = pmd::ParamMetaData()
                     .asFloat()
                     .withRange(2, 24)
                     .withQuantizedStepCount(22)
                     .withHarmonicSeriesFormatting();
        auto md = p.modulationNaturalToString(8, 2, true);
        REQUIRE(md->baseValue == "8th harmonic");
        REQUIRE(md->valUp == "10th harmonic");
        REQUIRE(md->valDown == "6th harmonic");
    }

    SECTION("Two to the x picks units per endpoint")
    {
        auto p = pmd::ParamMetaData().asLog2SecondsRange(-8.f, 2.f, -6.f);
        auto md = p.modulationNaturalToString(-6, 0.6, true);
        REQUIRE(md.has_value());
        REQUIRE(md->baseValue == "15.6 ms");
        REQUIRE(md->value.find(" ms") != std::string::npos);
        REQUIRE(md->valUp.find(" ms") != std::string::npos);
        REQUIRE(md->valDown.find(" ms") != std::string::npos);
    }

    SECTION("Exp time depth uses the alternate decimal places and round trips")
    {
        auto p = pmd::ParamMetaData().as25SecondExpTime();
        auto md = p.modulationNaturalToString(0.1, 0.1, false);
        REQUIRE(md.has_value());
        REQUIRE(md->value == "8.1 ms");

        std::string em;
        auto mv = p.modulationNaturalFromString(md->value, 0.1, em);
        REQUIRE(mv.has_value());
        REQUIRE(*mv == Approx(0.1).margin(0.002));

        auto mvs = p.modulationNaturalFromString("1.46 s", 0.2, em);
        REQUIRE(mvs.has_value());
        REQUIRE(*mvs == Approx(0.5).margin(0.01));
    }

    SECTION("A clamped depth reads back as the clamped amount")
    {
        auto p = pmd::ParamMetaData().asEnvelopeTime();
        auto md = p.modulationNaturalToString(4.5, 2.0, false);
        REQUIRE(md.has_value());
        REQUIRE(md->value == ">9.37 s");

        std::string em;
        auto mv = p.modulationNaturalFromString(md->value, 4.5, em);
        REQUIRE(mv.has_value());
        REQUIRE(*mv == Approx(0.5).margin(0.001));

        auto mvd = p.modulationNaturalFromString(" <-9.37 s", 4.5, em);
        REQUIRE(mvd.has_value());
        REQUIRE(*mvd < 0.f);
    }

    SECTION("Linear endpoints use the alternate unit like the base")
    {
        auto p = pmd::ParamMetaData()
                     .asFloat()
                     .withRange(0, 2)
                     .withLinearScaleFormatting("s")
                     .withMilisecondsBelowOneSecond();
        auto md = p.modulationNaturalToString(0.5, 0.2, true);
        REQUIRE(md.has_value());
        INFO(md->singleLineModulationSummary);
        REQUIRE(md->baseValue.find(" ms") != std::string::npos);
        REQUIRE(md->value.find(" ms") != std::string::npos);
        REQUIRE(md->valUp.find(" ms") != std::string::npos);
        REQUIRE(md->valDown.find(" ms") != std::string::npos);

        std::string em;
        auto mv = p.modulationNaturalFromString(md->value, 0.5, em);
        REQUIRE(mv.has_value());
        REQUIRE(*mv == Approx(0.2).margin(0.001));
    }

    SECTION("Every scale marks a clamped depth and reads it back")
    {
        auto check = [](const pmd::ParamMetaData &p, float base, float depth,
                        const pmd::ParamMetaData::FeatureState &fs = {}) {
            INFO(p.name << " base " << base << " depth " << depth);
            auto md = p.modulationNaturalToString(base, depth, true, fs);
            REQUIRE(md.has_value());
            REQUIRE(md->value[0] == '>');
            REQUIRE(md->changeUp == md->value);
            REQUIRE(md->valUp[0] == '>');
            REQUIRE(md->changeDown[0] != '<');

            std::string em;
            auto mv = p.modulationNaturalFromString(md->value, base, em, fs);
            REQUIRE(mv.has_value());
            REQUIRE(*mv == Approx(p.maxVal - base).margin(0.01 * (p.maxVal - p.minVal)));
        };
        check(pmd::ParamMetaData().asPercent().withName("linear"), 0.8, 0.5);
        check(pmd::ParamMetaData().asEnvelopeTime().withName("2^x"), 4.5, 2.0);
        check(pmd::ParamMetaData()
                  .asFloat()
                  .withRange(-1, 1)
                  .withAValueToTheBFormatting(10, 3, "%")
                  .withName("v^3"),
              0.8, 0.5);
        check(pmd::ParamMetaData().as25SecondExpTime().withName("exp"), 0.8, 0.5);
        check(pmd::ParamMetaData().asCubicDecibelUpTo(12.f).withName("cubic db"), 1.0, 0.5);
        check(pmd::ParamMetaData().as25SecondTemposyncableExpTime().withName("temposync"), 0.8, 0.5,
              pmd::ParamMetaData::FeatureState().withTemposync(true));
    }
}

TEST_CASE("FeatureState withAbsolute", "[param]")
{
    SECTION("withAbsolute does not mutate source (regression)")
    {
        pmd::ParamMetaData::FeatureState fs;
        REQUIRE(!fs.isAbsolute);
        auto fs2 = fs.withAbsolute(true);
        // The original must be unchanged
        REQUIRE(!fs.isAbsolute);
        REQUIRE(fs2.isAbsolute);
    }
}

TEST_CASE("Endpoint text reads back as the endpoint", "[param]")
{
    // each of these displays an endpoint rounded just past the range
    auto check = [](const pmd::ParamMetaData &p) {
        for (auto e : {p.minVal, p.maxVal})
        {
            for (auto nu : {false, true})
            {
                auto fs = pmd::ParamMetaData::FeatureState().withNoUnits(nu);
                auto s = p.valueToString(e, fs);
                INFO(p.name << " endpoint " << e << " text '" << *s << "'");
                std::string em;
                auto v = p.valueFromString(*s, em, fs);
                REQUIRE(v.has_value());
                REQUIRE(*v == e);
            }
        }
    };
    check(pmd::ParamMetaData().asCubicDecibelUpTo(0.f).withRange(1.f, 3.f).withName(
        "cubic db above unity"));
    check(pmd::ParamMetaData()
              .asFloat()
              .withRange(0, 2.0 / 12.0)
              .withDecimalPlaces(4)
              .withATwoToTheBFormatting(1, 1, "x")
              .withName("2^x"));
    check(pmd::ParamMetaData()
              .asFloat()
              .withRange(-2.f / 3.f, 2.f / 3.f)
              .withDecimalPlaces(3)
              .withAValueToTheBFormatting(10, 3, "%")
              .withName("v^3"));
}

TEST_CASE("Logarithmic Display Scale", "[param]")
{
    SECTION("To String")
    {
        // 20*log10(val): svA=20, svB=10, svC=0
        auto p = pmd::ParamMetaData()
                     .asFloat()
                     .withRange(0.01f, 1000.f)
                     .withLogarithmicFormating("dB", 20.f, 10.f, 0.f);

        REQUIRE(*(p.valueToString(1.f)) == "0.00 dB");
        REQUIRE(*(p.valueToString(10.f)) == "20.00 dB");
        REQUIRE(*(p.valueToString(100.f)) == "40.00 dB");
        REQUIRE(*(p.valueToString(0.1f)) == "-20.00 dB");
        REQUIRE(*(p.valueToString(0.f)) == "-inf");
    }

    SECTION("From String")
    {
        auto p = pmd::ParamMetaData()
                     .asFloat()
                     .withRange(0.01f, 1000.f)
                     .withLogarithmicFormating("dB", 20.f, 10.f, 0.f);
        std::string em;

        REQUIRE(*(p.valueFromString("0.00 dB", em)) == Approx(1.f).margin(1e-4f));
        REQUIRE(*(p.valueFromString("20.00 dB", em)) == Approx(10.f).margin(1e-4f));
        REQUIRE(*(p.valueFromString("40.00 dB", em)) == Approx(100.f).margin(1e-4f));
        REQUIRE(*(p.valueFromString("-20.00 dB", em)) == Approx(0.1f).margin(1e-4f));
        REQUIRE(*(p.valueFromString("-inf", em)) == Approx(0.01f)); // clamps to minVal
    }
}

TEST_CASE("MIDI Note Display Scale", "[param]")
{
    SECTION("Note names to string")
    {
        auto p = pmd::ParamMetaData().asMIDINote();

        REQUIRE(*(p.valueToString(60)) == "C4");  // middle C
        REQUIRE(*(p.valueToString(69)) == "A4");  // concert A
        REQUIRE(*(p.valueToString(61)) == "C#4"); // C sharp
        REQUIRE(*(p.valueToString(0)) == "C-1");  // lowest MIDI
        REQUIRE(*(p.valueToString(21)) == "A0");  // piano bottom A
        REQUIRE(*(p.valueToString(127)) == "G9"); // highest MIDI
    }

    SECTION("Note names from string")
    {
        auto p = pmd::ParamMetaData().asMIDINote();
        std::string em;

        REQUIRE(*(p.valueFromString("C4", em)) == 60.f);
        REQUIRE(*(p.valueFromString("A4", em)) == 69.f);
        REQUIRE(*(p.valueFromString("C#4", em)) == 61.f);
        REQUIRE(*(p.valueFromString("A0", em)) == 21.f);
    }

    SECTION("Numbers and bare letters still parse")
    {
        auto p = pmd::ParamMetaData().asMIDINote();
        std::string em;

        REQUIRE(p.valueFromString("60", em).value_or(-1) == 60.f);
        REQUIRE(p.valueFromString(" Bb3", em).value_or(-1) == 58.f);
        REQUIRE(p.valueFromString("C-1", em).value_or(-1) == 0.f);
        REQUIRE(p.valueFromString("C", em).has_value());
    }

    SECTION("Garbage is refused rather than read as zero")
    {
        auto p = pmd::ParamMetaData().asMIDINote();
        std::string em;

        for (auto s : {"F#%2", "C#x", "abc", "Bogus", "%", ""})
        {
            INFO(s);
            REQUIRE(!p.valueFromString(s, em).has_value());
        }
    }
}

TEST_CASE("Linear int type-ins refuse non numbers", "[param]")
{
    auto p = pmd::ParamMetaData().asInt().withRange(0, 100).withLinearScaleFormatting("");
    std::string em;

    REQUIRE(p.valueFromString("42", em).value_or(-1) == 42.f);
    REQUIRE(!p.valueFromString("abc", em).has_value());
    REQUIRE(!p.valueFromString("", em).has_value());
}

TEST_CASE("Unordered Map Display", "[param]")
{
    SECTION("On/Off via asOnOffBool")
    {
        auto p = pmd::ParamMetaData().asOnOffBool();

        REQUIRE(*(p.valueToString(0)) == "Off");
        REQUIRE(*(p.valueToString(1)) == "On");
        // Fractional values round to nearest int
        REQUIRE(*(p.valueToString(0.3f)) == "Off");
        REQUIRE(*(p.valueToString(0.7f)) == "On");
    }

    SECTION("Custom map")
    {
        auto p = pmd::ParamMetaData().asInt().withRange(0, 2).withUnorderedMapFormatting(
            {{0, "Slow"}, {1, "Medium"}, {2, "Fast"}});

        REQUIRE(*(p.valueToString(0)) == "Slow");
        REQUIRE(*(p.valueToString(1)) == "Medium");
        REQUIRE(*(p.valueToString(2)) == "Fast");
        REQUIRE(!p.valueToString(3).has_value()); // out of map → nullopt
    }

    SECTION("Inverts from string, case-insensitively")
    {
        auto p = pmd::ParamMetaData().asInt().withRange(-1, 3).withUnorderedMapFormatting(
            {{-1, "Song Pos"}, {0, "Each Bar"}, {1, "2 Bars"}, {2, "4 Bars"}, {3, "On Start"}});

        std::string em;
        // strict inversion of the exact labels
        REQUIRE(p.valueFromString("Song Pos", em).value_or(1000) == -1);
        REQUIRE(p.valueFromString("2 Bars", em).value_or(1000) == 1);
        REQUIRE(p.valueFromString("On Start", em).value_or(1000) == 3);

        // case-insensitive typeins resolve to the same key
        REQUIRE(p.valueFromString("2 baRs", em).value_or(1000) == 1);
        REQUIRE(p.valueFromString("song pos", em).value_or(1000) == -1);
        REQUIRE(p.valueFromString("EACH BAR", em).value_or(1000) == 0);

        // unknown labels still fail
        REQUIRE(!p.valueFromString("8 Bars", em).has_value());
    }
}

TEST_CASE("Value To Alternate String", "[param]")
{
    SECTION("Exact note names for asAudibleFrequency")
    {
        auto p = pmd::ParamMetaData().asAudibleFrequency();

        // Integer semitone offsets from A4=0 get exact note names (no ~ prefix)
        REQUIRE(*(p.valueToAlternateString(0.f)) == "A4");   // 440 Hz
        REQUIRE(*(p.valueToAlternateString(12.f)) == "A5");  // 880 Hz
        REQUIRE(*(p.valueToAlternateString(-12.f)) == "A3"); // 220 Hz
        REQUIRE(*(p.valueToAlternateString(3.f)) == "C5");   // C5, 3 semitones above A4
    }

    SECTION("Non-integer semitone gets ~ prefix")
    {
        auto p = pmd::ParamMetaData().asAudibleFrequency();
        auto s = p.valueToAlternateString(0.5f);
        REQUIRE(s.has_value());
        REQUIRE(s->substr(0, 1) == "~");
    }

    SECTION("Non-qualifying param returns nullopt")
    {
        auto p = pmd::ParamMetaData().asPercent();
        REQUIRE(!p.valueToAlternateString(0.5f).has_value());
    }
}

TEST_CASE("BOOL Type Normalization", "[param]")
{
    SECTION("natural to normalized01")
    {
        auto p = pmd::ParamMetaData().asBool();
        REQUIRE(p.naturalToNormalized01(0.f) == 0.f);
        REQUIRE(p.naturalToNormalized01(1.f) == 1.f);
        REQUIRE(p.naturalToNormalized01(0.3f) == 0.f); // < 0.5 → false
        REQUIRE(p.naturalToNormalized01(0.7f) == 1.f); // > 0.5 → true
    }

    SECTION("normalized01 to natural")
    {
        auto p = pmd::ParamMetaData().asBool();
        REQUIRE(p.normalized01ToNatural(0.f) == 0.f);
        REQUIRE(p.normalized01ToNatural(1.f) == 1.f);
        REQUIRE(p.normalized01ToNatural(0.3f) == 0.f); // ≤ 0.5 → false
        REQUIRE(p.normalized01ToNatural(0.7f) == 1.f); // > 0.5 → true
    }
}

TEST_CASE("Below One Is Inverse Fraction Feature", "[param]")
{
    // This feature is used in production for the LFO rate multiplier
    SECTION("To string")
    {
        auto p = pmd::ParamMetaData()
                     .asFloat()
                     .withRange(-5, 5)
                     .withATwoToTheBFormatting(1, 1, "x")
                     .withDecimalPlaces(4)
                     .withDefault(0.0)
                     .withFeature(pmd::ParamMetaData::Features::BELOW_ONE_IS_INVERSE_FRACTION);

        REQUIRE(*(p.valueToString(0.f)) == "1.0000 x");    // 2^0 = 1x
        REQUIRE(*(p.valueToString(1.f)) == "2.0000 x");    // 2^1 = 2x
        REQUIRE(*(p.valueToString(-1.f)) == "1/2.0000 x"); // 2^-1 = 0.5 → shown as 1/2
        REQUIRE(*(p.valueToString(-2.f)) == "1/4.0000 x"); // 2^-2 = 0.25 → shown as 1/4
        REQUIRE(*(p.valueToString(2.f)) == "4.0000 x");    // 2^2 = 4x
    }

    SECTION("From string round-trip")
    {
        auto p = pmd::ParamMetaData()
                     .asFloat()
                     .withRange(-5, 5)
                     .withATwoToTheBFormatting(1, 1, "x")
                     .withDecimalPlaces(4)
                     .withDefault(0.0)
                     .withFeature(pmd::ParamMetaData::Features::BELOW_ONE_IS_INVERSE_FRACTION);
        std::string em;

        REQUIRE(*(p.valueFromString("2.0000 x", em)) == Approx(1.f).margin(1e-4f));
        REQUIRE(*(p.valueFromString("1/2.0000 x", em)) == Approx(-1.f).margin(1e-4f));
        REQUIRE(*(p.valueFromString("1/4.0000 x", em)) == Approx(-2.f).margin(1e-4f));
    }
}

TEST_CASE("isNoUnits FeatureState", "[param]")
{
    SECTION("LINEAR suppresses unit")
    {
        auto p = pmd::ParamMetaData().asPercent();
        auto with = p.valueToString(0.5f);
        auto without = p.valueToString(0.5f, pmd::ParamMetaData::FeatureState().withNoUnits(true));
        REQUIRE(*with == "50.00 %");
        REQUIRE(*without == "50.00");
    }

    SECTION("A_TWO_TO_THE_B suppresses unit")
    {
        auto p =
            pmd::ParamMetaData().asFloat().withRange(0, 4).withATwoToTheBFormatting(1, 1, "Hz");
        auto with = p.valueToString(2.f);
        auto without = p.valueToString(2.f, pmd::ParamMetaData::FeatureState().withNoUnits(true));
        REQUIRE(*with == "4.00 Hz");
        REQUIRE(*without == "4.00");
    }

    SECTION("CUBED_AS_DECIBEL -inf round trips with its unit")
    {
        auto p = pmd::ParamMetaData().asCubicDecibelAttenuation();
        auto s = p.valueToString(0.f);
        REQUIRE(s.has_value());
        std::string em;
        auto v = p.valueFromString(*s, em);
        REQUIRE(v.has_value());
        REQUIRE(*v == 0.f);
        REQUIRE(p.valueFromString("-inf", em) == 0.f);
    }

    SECTION("CUBED_AS_DECIBEL suppresses unit")
    {
        auto p = pmd::ParamMetaData().asCubicDecibelAttenuation();
        auto with = p.valueToString(1.f);
        auto without = p.valueToString(1.f, pmd::ParamMetaData::FeatureState().withNoUnits(true));
        REQUIRE(with->find("dB") != std::string::npos);
        REQUIRE(without->find("dB") == std::string::npos);
    }

    SECTION("SCALED_OFFSET_EXP suppresses unit in primary range")
    {
        auto p = pmd::ParamMetaData().as25SecondExpTime();
        // val=1 -> 25 s (primary unit range)
        auto with = p.valueToString(1.f);
        auto without = p.valueToString(1.f, pmd::ParamMetaData::FeatureState().withNoUnits(true));
        REQUIRE(with->find("s") != std::string::npos);
        REQUIRE(without->find("s") == std::string::npos);
        REQUIRE(without == "25.00");
    }

    SECTION("SCALED_OFFSET_EXP suppresses unit in alternate (ms) range")
    {
        auto p = pmd::ParamMetaData().as25SecondExpTime();
        // val=0 -> 0 s, which is below the 1 s cutoff -> displays in ms
        auto with = p.valueToString(0.f);
        auto without = p.valueToString(0.f, pmd::ParamMetaData::FeatureState().withNoUnits(true));
        REQUIRE(with->find("ms") != std::string::npos);
        REQUIRE(without->find("ms") == std::string::npos);
        REQUIRE(without == "0.0");
    }
}

TEST_CASE("Custom Min Max and Default")
{
    SECTION("Pan as test case")
    {
        auto p = pmd::ParamMetaData().asPan();
        REQUIRE(p.valueToString(-1).value_or("") == "L");
        REQUIRE(p.valueToString(1).value_or("") == "R");
        REQUIRE(p.valueToString(0).value_or("") == "C");
        REQUIRE(p.valueToString(0.00001).value_or("") == "C");

        std::string em;
        REQUIRE(p.valueFromString("L", em).value_or(1000) == -1);
        REQUIRE(p.valueFromString("R", em).value_or(1000) == 1);
        REQUIRE(p.valueFromString("C", em).value_or(1000) == 0);
    }

    SECTION("Pan C only covers what displays as zero")
    {
        auto p = pmd::ParamMetaData().asPan();
        REQUIRE(p.valueToString(0.004).value_or("") == "C");
        // these display as 1 % and used to read C
        REQUIRE(p.valueToString(0.008).value_or("") == "1 %");
        REQUIRE(p.valueToString(-0.008).value_or("") == "-1 %");
    }
    SECTION("Tolerance follows decimal places set after the label")
    {
        auto p =
            pmd::ParamMetaData().asPercentBipolar().withCustomDefaultDisplay("C").withDecimalPlaces(
                0);
        REQUIRE(p.valueToString(0.004).value_or("") == "C");
        REQUIRE(p.valueToString(0.006).value_or("") == "1 %");
    }
    SECTION("An explicit tolerance is kept")
    {
        auto p = pmd::ParamMetaData().asPercentBipolar().withCustomValueDisplay("Mid", 0.f, 0.05f);
        REQUIRE(p.valueToString(0.09).value_or("") == "Mid");
    }
}

TEST_CASE("Wheel notch step defaults", "[param]")
{
    REQUIRE(pmd::ParamMetaData().wheelNotchStep == 0.f);
    REQUIRE(pmd::ParamMetaData().asSemitoneRange().wheelNotchStep == 1.f);
    REQUIRE(pmd::ParamMetaData().asAudibleFrequency().wheelNotchStep == 1.f);
    REQUIRE(pmd::ParamMetaData().withRange(-24, 24).withSemitoneFormatting().wheelNotchStep == 1.f);
    REQUIRE(pmd::ParamMetaData().asMIDIPitch().wheelNotchStep == 1.f);
    REQUIRE(pmd::ParamMetaData().asLfoRate().wheelNotchStep == 1.f / 8.f);
    REQUIRE(pmd::ParamMetaData().asEnvelopeTime().wheelNotchStep == 0.f);
    REQUIRE(pmd::ParamMetaData().asPan().wheelNotchStep == 0.f);
    REQUIRE(pmd::ParamMetaData().asSemitoneRange().withWheelNotchStep(0.5f).wheelNotchStep == 0.5f);
}

TEST_CASE("Short Name", "[param]")
{
    SECTION("withName mirrors to empty shortName")
    {
        auto p = pmd::ParamMetaData().withName("Threshold");
        REQUIRE(p.name == "Threshold");
        REQUIRE(p.shortName == "Threshold");
    }

    SECTION("withShortName after withName overrides")
    {
        auto p = pmd::ParamMetaData().withName("Ring Modulation").withShortName("RingMod");
        REQUIRE(p.name == "Ring Modulation");
        REQUIRE(p.shortName == "RingMod");
    }

    SECTION("withName does not clobber existing shortName")
    {
        auto p = pmd::ParamMetaData().withShortName("X").withName("Y");
        REQUIRE(p.name == "Y");
        REQUIRE(p.shortName == "X");
    }

    SECTION("Default shortName is empty")
    {
        auto p = pmd::ParamMetaData();
        REQUIRE(p.shortName.empty());
    }
}

TEST_CASE("Quanta-mode metadata is allocation-free", "[param][quanta]")
{
    using pmd::ParamMetaData;

    // A battery that exercises the allocating cases: long names (past SSO), unit formatting, and a
    // map-formatted param — parameterized by the name and label content. Returns numeric state so
    // nothing is optimized away.
    auto buildChain = [](std::string_view nm, std::string_view lbl) {
        auto a =
            ParamMetaData().asFloat().withRange(-7.f, 7.f).withName(nm).withSemitoneFormatting();
        auto b = ParamMetaData().asInt().withRange(0, 2).withName(nm).withUnorderedMapFormatting(
            {{0, lbl}, {1, lbl}, {2, lbl}});
        return a.maxVal + b.minVal + a.naturalToNormalized01(1.5f) + b.normalized01ToNatural(0.5f);
    };

    // Count heap allocations across one invocation of fn.
    auto count = [](auto &&fn) {
        gAllocCount = 0;
        gAllocCounting = true;
        volatile float sink = fn();
        gAllocCounting = false;
        (void)sink;
        return gAllocCount.load();
    };

    const char *longNm = "A deliberately long parameter name well past any SSO limit";
    const char *longLbl = "A deliberately long enumerated label well past any SSO limit";

    SECTION("quanta ignores string/map content; the full build allocates it")
    {
        // A quanta build skips the string/map stores, so its allocation count depends only on the
        // chain's shape, not the content: long vs empty names/labels allocate identically. (We
        // compare a delta rather than assert zero because MSVC's iterator-debug builds allocate a
        // container proxy per std::vector/std::unordered_map member, unrelated to our stores.)
        uint64_t quantaLong{0}, quantaEmpty{0};
        {
            ParamMetaData::QuantaScope qs;
            quantaLong = count([&] { return buildChain(longNm, longLbl); });
            quantaEmpty = count([&] { return buildChain("", ""); });
        }
        REQUIRE(quantaLong == quantaEmpty);

        // The full build stores the long content, so it allocates strictly more than the quanta
        // one.
        auto fullLong = count([&] { return buildChain(longNm, longLbl); });
        REQUIRE(fullLong > quantaLong);
    }

    SECTION("quanta keeps range/type, drops strings")
    {
        auto full = ParamMetaData()
                        .asInt()
                        .withRange(0, 2)
                        .withName("Character")
                        .withUnorderedMapFormatting({{0, "Warm"}, {1, "Normal"}, {2, "Bright"}});
        ParamMetaData q;
        {
            ParamMetaData::QuantaScope qs;
            q = ParamMetaData()
                    .asInt()
                    .withRange(0, 2)
                    .withName("Character")
                    .withUnorderedMapFormatting({{0, "Warm"}, {1, "Normal"}, {2, "Bright"}});
        }

        REQUIRE(q.quantaOnly);
        REQUIRE_FALSE(full.quantaOnly);
        REQUIRE(q.minVal == full.minVal);
        REQUIRE(q.maxVal == full.maxVal);
        REQUIRE(q.type == full.type);
        REQUIRE(q.name.empty());
        REQUIRE(q.discreteValues.empty());
        REQUIRE_FALSE(full.discreteValues.empty());
        // Normalization matches despite the empty strings/map.
        REQUIRE(q.naturalToNormalized01(1.f) == full.naturalToNormalized01(1.f));
        REQUIRE(q.normalized01ToNatural(0.5f) == full.normalized01ToNatural(0.5f));

        // String conversion declines gracefully on a quanta build (no display metadata), while
        // the full build round-trips normally.
        std::string err;
        REQUIRE(full.valueToString(1.f).has_value());
        REQUIRE_FALSE(q.valueToString(1.f).has_value());

        auto pct = ParamMetaData().asPercent();
        ParamMetaData pctQ;
        {
            ParamMetaData::QuantaScope qs;
            pctQ = ParamMetaData().asPercent();
        }
        REQUIRE(pct.valueToString(0.5f).has_value());
        REQUIRE_FALSE(pctQ.valueToString(0.5f).has_value());
        REQUIRE(pct.valueFromString("50%", err).has_value());
        REQUIRE_FALSE(pctQ.valueFromString("50%", err).has_value());
    }
}