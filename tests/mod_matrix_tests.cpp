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

#include "sst/basic-blocks/mod-matrix/ModMatrix.h"
#include <cassert>
#include "catch2.hpp"

using namespace sst::basic_blocks::mod_matrix;

struct BldConfig
{
    using SourceIdentifier = int;
    using TargetIdentifier = int;
    using CurveIdentifier = int;

    using RoutingExtraPayload = int;

    static constexpr bool IsFixedMatrix{false};
    static constexpr bool ProvidesNonZeroTargetBases{true};
};
TEST_CASE("Construct", "[mod-matrix]") { ModMatrix<BldConfig> m; }

struct Config
{
    struct SourceIdentifier
    {
        enum SI
        {
            FOO,
            BAR,
            HOOTIE
        } src{FOO};
        int index0{0};
        int index1{0};

        bool operator==(const SourceIdentifier &other) const
        {
            return src == other.src && index0 == other.index0 && index1 == other.index1;
        }
    };

    struct TargetIdentifier
    {
        int baz{0};
        uint32_t nm{};
        int16_t depthPosition{-1};

        bool operator==(const TargetIdentifier &other) const
        {
            return baz == other.baz && nm == other.nm && depthPosition == other.depthPosition;
        }
    };

    using CurveIdentifier = int;

    static bool isTargetModMatrixDepth(const TargetIdentifier &t) { return t.depthPosition >= 0; }
    static bool supportsLag(const SourceIdentifier &s) { return true; }
    static size_t getTargetModMatrixElement(const TargetIdentifier &t)
    {
        assert(isTargetModMatrixDepth(t));
        return (size_t)t.depthPosition;
    }

    using RoutingExtraPayload = int;

    static constexpr bool IsFixedMatrix{true};
    static constexpr size_t FixedMatrixSize{16};
    static constexpr bool ProvidesNonZeroTargetBases{true};
};

struct ConfigWithRanges : public Config
{
    static constexpr bool providesTargetRanges{true};
};

template <> struct std::hash<Config::SourceIdentifier>
{
    std::size_t operator()(const Config::SourceIdentifier &s) const noexcept
    {
        auto h1 = std::hash<int>{}((int)s.src);
        auto h2 = std::hash<int>{}((int)s.index0);
        auto h3 = std::hash<int>{}((int)s.index1);
        return h1 ^ (h2 << 1) ^ (h3 << 2);
    }
};

template <> struct std::hash<Config::TargetIdentifier>
{
    std::size_t operator()(const Config::TargetIdentifier &s) const noexcept
    {
        auto h1 = std::hash<int>{}((int)s.baz);
        auto h2 = std::hash<uint32_t>{}((int)s.nm);

        return h1 ^ (h2 << 1);
    }
};

TEST_CASE("Default Values Check Works", "[mod-matrix]")
{
    FixedMatrix<Config> m;
    FixedMatrix<Config>::RoutingTable rt;
    for (const auto &r : rt.routes)
    {
        assert(r.hasDefaultValues());
    }

    auto barS = Config::SourceIdentifier{Config::SourceIdentifier::SI::BAR, 2, 3};
    auto fooS = Config::SourceIdentifier{Config::SourceIdentifier::SI::FOO};

    auto tg3T = Config::TargetIdentifier{3};
    auto tg3PT = Config::TargetIdentifier{3, 'facd'};

    float barSVal{1.1}, fooSVal{2.3};
    m.bindSourceValue(barS, barSVal);
    m.bindSourceValue(fooS, fooSVal);

    float t3V{0.2}, t3PV{0.3};
    m.bindTargetBaseValue(tg3T, t3V);
    m.bindTargetBaseValue(tg3PT, t3PV);

    rt.updateRoutingAt(3, barS, tg3T, 0.5);
    rt.updateRoutingAt(1, fooS, tg3PT, -0.5);

    int idx{0};
    for (const auto &r : rt.routes)
    {
        if (idx == 3 || idx == 1)
        {
            assert(!r.hasDefaultValues());
        }
        else
        {
            assert(r.hasDefaultValues());
        }
        idx++;
    }
}

TEST_CASE("Configure and Bind", "[mod-matrix]")
{
    FixedMatrix<Config> m;
    FixedMatrix<Config>::RoutingTable rt;

    auto barS = Config::SourceIdentifier{Config::SourceIdentifier::SI::BAR, 2, 3};
    auto fooS = Config::SourceIdentifier{Config::SourceIdentifier::SI::FOO};

    auto tg3T = Config::TargetIdentifier{3};
    auto tg3PT = Config::TargetIdentifier{3, 'facd'};

    float barSVal{1.1}, fooSVal{2.3};
    m.bindSourceValue(barS, barSVal);
    m.bindSourceValue(fooS, fooSVal);

    float t3V{0.2}, t3PV{0.3};
    m.bindTargetBaseValue(tg3T, t3V);
    m.bindTargetBaseValue(tg3PT, t3PV);

    m.prepare(rt, 48000, 16);

    m.process();

    INFO("Absent modulation the base values should just shine through")
    REQUIRE(m.getTargetValue(tg3T) == t3V);
    REQUIRE(m.getTargetValue(tg3PT) == t3PV);

    t3V = 0.5;
    t3PV = -0.1;

    m.process();

    REQUIRE(m.getTargetValue(tg3T) == t3V);
    REQUIRE(m.getTargetValue(tg3PT) == t3PV);
}

TEST_CASE("Configure Bind and Route", "[mod-matrix]")
{
    FixedMatrix<Config> m;
    FixedMatrix<Config>::RoutingTable rt;

    auto barS = Config::SourceIdentifier{Config::SourceIdentifier::SI::BAR, 2, 3};
    auto fooS = Config::SourceIdentifier{Config::SourceIdentifier::SI::FOO};

    auto tg3T = Config::TargetIdentifier{3};
    auto tg3PT = Config::TargetIdentifier{3, 'facd'};

    float barSVal{1.1}, fooSVal{2.3};
    m.bindSourceValue(barS, barSVal);
    m.bindSourceValue(fooS, fooSVal);

    float t3V{0.2}, t3PV{0.3};
    m.bindTargetBaseValue(tg3T, t3V);
    m.bindTargetBaseValue(tg3PT, t3PV);

    rt.updateRoutingAt(0, barS, tg3T, 0.5);
    rt.updateRoutingAt(1, fooS, tg3PT, -0.5);

    m.prepare(rt, 48000, 16);

    m.process();

    INFO("Absent modulation the base values should just shine through")
    REQUIRE(m.getTargetValue(tg3T) == Approx(t3V + 0.5 * barSVal).margin(1e-5));
    REQUIRE(m.getTargetValue(tg3PT) == Approx(t3PV - 0.5 * fooSVal).margin(1e-5));

    t3V = 0.5;
    t3PV = -0.1;

    m.process();

    REQUIRE(m.getTargetValue(tg3T) == Approx(t3V + 0.5 * barSVal).margin(1e-5));
    REQUIRE(m.getTargetValue(tg3PT) == Approx(t3PV - 0.5 * fooSVal).margin(1e-5));
}

TEST_CASE("Configure Bind and Route Pointer Get API", "[mod-matrix]")
{
    FixedMatrix<Config> m;
    FixedMatrix<Config>::RoutingTable rt;

    auto barS = Config::SourceIdentifier{Config::SourceIdentifier::SI::BAR, 2, 3};
    auto fooS = Config::SourceIdentifier{Config::SourceIdentifier::SI::FOO};

    auto tg3T = Config::TargetIdentifier{3};
    auto tg3PT = Config::TargetIdentifier{3, 'facd'};

    float barSVal{1.1}, fooSVal{2.3};
    m.bindSourceValue(barS, barSVal);
    m.bindSourceValue(fooS, fooSVal);

    float t3V{0.2}, t3PV{0.3};
    m.bindTargetBaseValue(tg3T, t3V);
    m.bindTargetBaseValue(tg3PT, t3PV);

    rt.updateRoutingAt(0, barS, tg3T, 0.5);
    rt.updateRoutingAt(1, fooS, tg3PT, -0.5);

    m.prepare(rt, 48000, 16);

    m.process();

    auto t3P = m.getTargetValuePointer(tg3T);
    auto t3PP = m.getTargetValuePointer(tg3PT);

    INFO("Absent modulation the base values should just shine through")
    REQUIRE(t3P);
    REQUIRE(t3PP);
    REQUIRE(*t3P == Approx(t3V + 0.5 * barSVal).margin(1e-5));
    REQUIRE(*t3PP == Approx(t3PV - 0.5 * fooSVal).margin(1e-5));

    t3V = 0.5;
    t3PV = -0.1;

    m.process();

    REQUIRE(*t3P == Approx(t3V + 0.5 * barSVal).margin(1e-5));
    REQUIRE(*t3PP == Approx(t3PV - 0.5 * fooSVal).margin(1e-5));
}

TEST_CASE("Modulate Depth", "[mod-matrix]")
{
    FixedMatrix<Config> m;
    FixedMatrix<Config>::RoutingTable rt;

    auto barS = Config::SourceIdentifier{Config::SourceIdentifier::SI::BAR, 2, 3};
    auto depS = Config::SourceIdentifier{Config::SourceIdentifier::SI::BAR, 17, 3};

    auto tgDepth = Config::TargetIdentifier{1, 'fowq', 1};
    auto tg3T = Config::TargetIdentifier{3};

    float barSVal{1.1}, depVal{0.f};
    m.bindSourceValue(barS, barSVal);
    m.bindSourceValue(depS, depVal);

    float t3V{0.2};
    m.bindTargetBaseValue(tg3T, t3V);

    rt.updateRoutingAt(0, depS, tgDepth, 0.2);
    rt.updateRoutingAt(1, barS, tg3T, 0.5);

    m.prepare(rt, 48000, 16);

    m.process();

    auto t3P = m.getTargetValuePointer(tg3T);
    REQUIRE(*(m.routingValuePointers[1].depth) == depVal * 0.2 + 0.5);

    REQUIRE(t3P);
    REQUIRE(*t3P == Approx(t3V + (0.5 + 0.2 * depVal) * barSVal).margin(1e-5));

    t3V = 0.5;
    depVal = 0.12;

    m.process();
    REQUIRE(*t3P == Approx(t3V + (0.5 + 0.2 * depVal) * barSVal).margin(1e-5));
}

TEST_CASE("Routing Activation", "[mod-matrix]")
{
    FixedMatrix<Config> m;
    FixedMatrix<Config>::RoutingTable rt;

    auto barS = Config::SourceIdentifier{Config::SourceIdentifier::SI::BAR, 2, 3};
    auto fooS = Config::SourceIdentifier{Config::SourceIdentifier::SI::FOO};

    auto tg3T = Config::TargetIdentifier{3};
    auto tg3PT = Config::TargetIdentifier{3, 'facd'};

    float barSVal{1.1}, fooSVal{2.3};
    m.bindSourceValue(barS, barSVal);
    m.bindSourceValue(fooS, fooSVal);

    float t3V{0.2}, t3PV{0.3};
    m.bindTargetBaseValue(tg3T, t3V);
    m.bindTargetBaseValue(tg3PT, t3PV);

    rt.updateRoutingAt(0, barS, tg3T, 0.5);
    rt.updateRoutingAt(1, fooS, tg3PT, -0.5);

    m.prepare(rt, 48000, 16);

    m.process();

    auto t3P = m.getTargetValuePointer(tg3T);
    auto t3PP = m.getTargetValuePointer(tg3PT);

    INFO("Absent modulation the base values should just shine through")
    REQUIRE(t3P);
    REQUIRE(t3PP);
    REQUIRE(*t3P == Approx(t3V + 0.5 * barSVal).margin(1e-5));
    REQUIRE(*t3PP == Approx(t3PV - 0.5 * fooSVal).margin(1e-5));

    rt.routes[0].active = false;
    m.process();

    REQUIRE(*t3P == Approx(t3V).margin(1e-5));
    REQUIRE(*t3PP == Approx(t3PV - 0.5 * fooSVal).margin(1e-5));
}

TEST_CASE("Process Stops After The Last Route", "[mod-matrix]")
{
    FixedMatrix<Config> m;
    FixedMatrix<Config>::RoutingTable rt;

    auto barS = Config::SourceIdentifier{Config::SourceIdentifier::SI::BAR, 2, 3};
    auto fooS = Config::SourceIdentifier{Config::SourceIdentifier::SI::FOO};
    auto unboundS = Config::SourceIdentifier{Config::SourceIdentifier::SI::HOOTIE};
    float barSVal{1.1}, fooSVal{2.3};
    m.bindSourceValue(barS, barSVal);
    m.bindSourceValue(fooS, fooSVal);

    std::array<float, Config::FixedMatrixSize> base{};
    auto target = [](size_t i) { return Config::TargetIdentifier{(int)i + 1}; };
    for (size_t i = 0; i < base.size(); ++i)
    {
        base[i] = 0.1f * i;
        m.bindTargetBaseValue(target(i), base[i]);
    }

    REQUIRE(m.routesInUse == 0);
    m.process();

    INFO("Gaps and a source nobody bound don't hide the routes after them");
    rt.updateRoutingAt(2, barS, target(2), 0.5);
    rt.updateRoutingAt(5, unboundS, target(5), 0.5);
    rt.updateRoutingAt(15, fooS, target(15), -0.5);
    m.prepare(rt, 48000, 16);
    REQUIRE(m.routesInUse == 3);
    m.process();
    REQUIRE(m.getTargetValue(target(2)) == Approx(base[2] + 0.5 * barSVal).margin(1e-5));
    REQUIRE(m.getTargetValue(target(5)) == Approx(base[5]).margin(1e-5));
    REQUIRE(m.getTargetValue(target(15)) == Approx(base[15] - 0.5 * fooSVal).margin(1e-5));

    INFO("A full table runs every route");
    for (size_t i = 0; i < base.size(); ++i)
        rt.updateRoutingAt(i, barS, target(i), 0.25);
    m.prepare(rt, 48000, 16);
    REQUIRE(m.routesInUse == Config::FixedMatrixSize);
    m.process();
    for (size_t i = 0; i < base.size(); ++i)
        REQUIRE(m.getTargetValue(target(i)) == Approx(base[i] + 0.25 * barSVal).margin(1e-5));

    INFO("Clearing the table leaves only the base values");
    rt = {};
    m.prepare(rt, 48000, 16);
    REQUIRE(m.routesInUse == 0);
    m.process();
    for (size_t i = 0; i < base.size(); ++i)
        REQUIRE(m.getTargetValue(target(i)) == base[i]);
}

struct ZeroBaseConfig : public Config
{
    static constexpr bool ProvidesNonZeroTargetBases{false};
};

TEST_CASE("Zero Based Targets Sum And Start Again Each Process", "[mod-matrix]")
{
    FixedMatrix<ZeroBaseConfig> m;
    FixedMatrix<ZeroBaseConfig>::RoutingTable rt;

    auto barS = Config::SourceIdentifier{Config::SourceIdentifier::SI::BAR, 2, 3};
    auto fooS = Config::SourceIdentifier{Config::SourceIdentifier::SI::FOO};
    float barSVal{1.1}, fooSVal{2.3};
    m.bindSourceValue(barS, barSVal);
    m.bindSourceValue(fooS, fooSVal);

    auto tg = Config::TargetIdentifier{3};
    rt.updateRoutingAt(1, barS, tg, 0.5);
    rt.updateRoutingAt(4, fooS, tg, 0.25);
    m.prepare(rt, 48000, 16);

    for (int i = 0; i < 3; ++i)
    {
        m.process();
        REQUIRE(m.getTargetValue(tg) == Approx(0.5 * barSVal + 0.25 * fooSVal).margin(1e-5));
        barSVal += 0.3f;
    }
}

TEST_CASE("Routing Via", "[mod-matrix]")
{
    FixedMatrix<Config> m;
    FixedMatrix<Config>::RoutingTable rt;

    auto barS = Config::SourceIdentifier{Config::SourceIdentifier::SI::BAR, 2, 3};
    auto fooS = Config::SourceIdentifier{Config::SourceIdentifier::SI::FOO};

    auto tg3T = Config::TargetIdentifier{3};

    float barSVal{1.1}, fooSVal{2.3};
    m.bindSourceValue(barS, barSVal);
    m.bindSourceValue(fooS, fooSVal);

    float t3V{0.2}, t3PV{0.3};
    m.bindTargetBaseValue(tg3T, t3V);

    // bind with a 'via'
    rt.updateRoutingAt(0, barS, fooS, {}, tg3T, 0.5);

    m.prepare(rt, 48000, 16);

    m.process();

    auto t3P = m.getTargetValuePointer(tg3T);

    INFO("Absent modulation the base values should just shine through")
    REQUIRE(t3P);
    REQUIRE(*t3P == Approx(t3V + 0.5 * barSVal * fooSVal).margin(1e-5));

    fooSVal = 0.48;
    m.process();
    REQUIRE(*t3P == Approx(t3V + 0.5 * barSVal * fooSVal).margin(1e-5));

    barSVal = 0.298;
    m.process();
    REQUIRE(*t3P == Approx(t3V + 0.5 * barSVal * fooSVal).margin(1e-5));
}

TEST_CASE("Multiplicative vs Additive", "[mod-matrix]")
{
    FixedMatrix<ConfigWithRanges> m;
    FixedMatrix<ConfigWithRanges>::RoutingTable rt;

    auto srcS = Config::SourceIdentifier{Config::SourceIdentifier::SI::BAR, 2, 3};

    auto tg3T = Config::TargetIdentifier{3};

    float srcSVal{0.2};
    m.bindSourceValue(srcS, srcSVal);

    float t3V{0.2};
    m.bindTargetBaseValue(tg3T, t3V);

    rt.updateRoutingAt(0, srcS, tg3T, 0.3);

    m.prepare(rt, 48000, 16);
    m.routingValuePointers[0].minVal = 0.f;
    m.routingValuePointers[0].maxVal = 1.f;

    m.process();
    auto t3P = m.getTargetValuePointer(tg3T);
    REQUIRE(t3P);
    REQUIRE(*t3P == Approx(t3V + 0.3 * srcSVal).margin(1e-5));

    rt.routes[0].applicationMode = ApplicationMode::MULTIPLICATIVE;
    m.prepare(rt, 48000, 16);
    m.process();
    REQUIRE(t3P);
    REQUIRE(*t3P == Approx(t3V * (0.3 * srcSVal + (1 - 0.3))).margin(1e-5));
}

TEST_CASE("Source Lags", "[mod-matrix]")
{
    FixedMatrix<Config> m;
    FixedMatrix<Config>::RoutingTable rt;

    auto srcS = Config::SourceIdentifier{Config::SourceIdentifier::SI::BAR, 2, 3};
    auto viaS = Config::SourceIdentifier{Config::SourceIdentifier::SI::FOO};

    auto tg3T = Config::TargetIdentifier{3};

    float srcSVal{0.0}, viaSVal{1.0};
    m.bindSourceValue(srcS, srcSVal);
    m.bindSourceValue(viaS, viaSVal);

    float t3V{0.2};
    m.bindTargetBaseValue(tg3T, t3V);

    // bind with a 'via'
    int lagms{250};
    double sr{48000}, bs{16};
    rt.updateRoutingAt(0, srcS, viaS, {}, tg3T, 0.5);
    rt.setSourceLagAt(0, lagms);

    m.prepare(rt, sr, bs);
    m.process();

    auto t3P = m.getTargetValuePointer(tg3T);

    INFO("At outset we should snap values and not lag them")
    REQUIRE(t3P);
    REQUIRE(*t3P == Approx(t3V + 0.5 * srcSVal * viaSVal).margin(1e-5));

    for (int i = 0; i < 10; ++i)
    {
        INFO("Constant values shouldn't lag so should stay constant " << i);
        m.process();
        REQUIRE(*t3P == Approx(t3V + 0.5 * srcSVal * viaSVal).margin(1e-5));
    }

    {
        INFO("Lag means source changes arent immediate");
        auto priorVal{*t3P};
        auto priorEndpoint{t3V + 0.5 * srcSVal * viaSVal};
        srcSVal = 1.0;
        m.process();
        auto newVal{*t3P};
        auto newEndpoint{t3V + 0.5 * srcSVal * viaSVal};

        REQUIRE(newVal > priorEndpoint);
        REQUIRE(newVal < newEndpoint);
        REQUIRE(std::fabs(newVal - priorEndpoint) < std::fabs(newVal - newEndpoint));

        auto requiredIts = (lagms / 1000.0) * sr / bs;
        for (int i = 0; i < requiredIts; ++i)
        {
            m.process();
        }
        REQUIRE(std::fabs(*t3P - newEndpoint) < 5e-3);
    }
    {
        INFO("Setting source lag back to zero and re-preparing should make it instant");
        rt.setSourceLagAt(0, 0);
        m.prepare(rt, sr, bs);
        for (int i = 0; i < 10; ++i)
        {
            srcSVal = (rand() % 1000) / 1000.f;
            m.process();
            REQUIRE(*t3P == Approx(t3V + 0.5 * srcSVal * viaSVal).margin(1e-5));
        }
    }
    {
        srcSVal = 0.5;
        viaSVal = 0.0;
        INFO("Test again with via lag");
        rt.setSourceViaLagAt(0, lagms);
        m.prepare(rt, sr, bs);
        m.process();

        INFO("At outset two we should snap values and not lag them")
        REQUIRE(*t3P == Approx(t3V + 0.5 * srcSVal * viaSVal).margin(1e-5));

        INFO("Lag means source changes arent immediate");
        auto priorVal{*t3P};
        auto priorEndpoint{t3V + 0.5 * srcSVal * viaSVal};
        viaSVal = 1.0;
        m.process();
        auto newVal{*t3P};
        auto newEndpoint{t3V + 0.5 * srcSVal * viaSVal};

        REQUIRE(newVal > priorEndpoint);
        REQUIRE(newVal < newEndpoint);
        REQUIRE(std::fabs(newVal - priorEndpoint) < std::fabs(newVal - newEndpoint));

        auto requiredIts = (lagms / 1000.0) * sr / bs;
        for (int i = 0; i < requiredIts; ++i)
        {
            m.process();
        }
        REQUIRE(std::fabs(*t3P - newEndpoint) < 5e-3);
    }
}

struct CurveConfig
{
    using SourceIdentifier = int;
    using TargetIdentifier = int;
    using CurveIdentifier = int;

    using RoutingExtraPayload = int;

    static constexpr bool IsFixedMatrix{true};
    static constexpr size_t FixedMatrixSize{16};
    static constexpr bool ProvidesNonZeroTargetBases{true};

    static std::function<float(float)> getCurveOperator(CurveIdentifier id)
    {
        switch (id)
        {
        case 2:
            return [](auto x) { return std::sin(x); };
        case 1:
            return [](auto x) { return x * x * x; };
        }
        return [](auto x) { return x; };
    }
};

TEST_CASE("WithCurves", "[mod-matrix]")
{
    FixedMatrix<CurveConfig> m;
    FixedMatrix<CurveConfig>::RoutingTable rt;

    auto barS = CurveConfig::SourceIdentifier{7};

    auto tg3T = CurveConfig::TargetIdentifier{3};

    float barSVal{1.1};
    m.bindSourceValue(barS, barSVal);

    float t3V{0.2}, t3PV{0.3};
    m.bindTargetBaseValue(tg3T, t3V);

    // bind with a 'via'
    rt.updateRoutingAt(0, barS, tg3T, 0.5);
    rt.routes[0].curve = 0;

    m.prepare(rt, 48000, 16);
    m.process();

    auto t3P = m.getTargetValuePointer(tg3T);

    REQUIRE(t3P);
    REQUIRE(*t3P == Approx(t3V + 0.5 * barSVal).margin(1e-5));

    rt.routes[0].curve = 1;
    m.prepare(rt, 48000, 16);
    m.process();

    REQUIRE(t3P);
    REQUIRE(*t3P == Approx(t3V + 0.5 * barSVal * barSVal * barSVal).margin(1e-5));

    rt.routes[0].curve = 2;
    m.prepare(rt, 48000, 16);
    m.process();

    REQUIRE(t3P);
    REQUIRE(*t3P == Approx(t3V + 0.5 * std::sin(barSVal)).margin(1e-5));
}
