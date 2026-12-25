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

#ifndef INCLUDE_SST_BASIC_BLOCKS_DSP_ELLIPTICBLEPOSCILLATORS_H
#define INCLUDE_SST_BASIC_BLOCKS_DSP_ELLIPTICBLEPOSCILLATORS_H

/*
 * A special note on licensing: This file can be re-used either
 * in a GPL3 or MIT licensing context. See the information in
 * README.md. If you commit changes to this file, you are also
 * willing to have it re-used in a GPL3 or MIT/BSD context.
 */

#include "elliptic-blep/elliptic-blep.h"
#include "SmoothingStrategies.h"
#include <unordered_map>
#include <algorithm>

namespace sst::basic_blocks::dsp
{

struct CoeffHolder
{
    using payload_t = signalsmith::blep::EllipticBlepPoles<float>;

    static payload_t &getPoleDataForSampleRate(double sampleRate)
    {
        static std::unordered_map<size_t, payload_t> data;

        auto lu = data.find((size_t)sampleRate);
        if (lu == data.end())
        {
            data[(size_t)sampleRate] = payload_t(false, sampleRate);
            lu = data.find((size_t)sampleRate);
        }
        return lu->second;
    }
};

inline void prepareEBOscillators(double sr)
{
    // always do 44100 since thats the default setup below even though other
    // SR will swap it out when we call setSampleRate. This keeps us no-arg
    // constructible
    CoeffHolder::getPoleDataForSampleRate(44100);
    CoeffHolder::getPoleDataForSampleRate(sr);
}

template <typename Impl, typename SmoothingStrategy = LagSmoothingStrategy> struct EBOscillatorBase
{
    EBOscillatorBase() : blep(CoeffHolder::getPoleDataForSampleRate(44100))
    {
        SmoothingStrategy::setValueInstant(sratio, 1.0);
        reset();
    }

    /**
     * Set the sample rate; set up the internal blep state.
     */
    void setSampleRate(double sampleRate)
    {
        this->sampleRate = sampleRate;
        this->sampleRateInv = 1.0 / sampleRate;
        blep = signalsmith::blep::EllipticBlep<float>(
            CoeffHolder::getPoleDataForSampleRate(sampleRate));
        onsetChargePending = true;
    }

    /**
     * Reset to initial state. Use when retriggering for instance.
     */
    void reset()
    {
        blep.reset();
        allpass.reset();
        phase = 0;
        sphase = 0;
        onsetChargePending = true;
        SmoothingStrategy::resetFirstRun(dphase);
        SmoothingStrategy::resetFirstRun(sratio);
    }

    void setInitialPhase(float ph, float initSRatio = 0)
    {
        if (initSRatio == 0)
        {
            initSRatio = SmoothingStrategy::getValue(sratio);
        }
        else
        {
            SmoothingStrategy::setValueInstant(sratio, initSRatio);
        }
        this->phase = ph;
        auto sp = this->phase * initSRatio;
        float ip;
        sp = std::modf(sp, &ip);
        this->sphase = sp;
    }

    /**
     * Set the oscillator frequency.
     *
     * @param freqInHz The frequency in hertz
     */
    void setFrequency(float freqInHz)
    {
        assert(sampleRate > 1000); // hit this? call setSampleRate!
        SmoothingStrategy::setTarget(dphase, freqInHz * sampleRateInv);
    }

    /**
     * Set the sync ratio. This sync ratio is a simple multiple of
     * frequency. So 2 means the sync clock runs at double the base
     * frequency and 4 means 4 times. Sync ratio is usually expressed
     * in semitones, but we leave that conversion to the external caller
     * who will have their own appropriate 2^x implementation and would
     * most likely call this with pow(2.0, sync_in_semitones / 12)
     *
     * @param syncRatio the sync ratio as a multiple of frequency
     */
    void setSyncRatio(float syncRatio) { SmoothingStrategy::setTarget(sratio, syncRatio); }

  protected:
    /*
     * At very high (above nyquist) frequencies we can end up occasionally
     * generating a correction more than one sample in the past. The blep
     * library doesn't handle that well. Since we only do this at transitions
     * like phase resets, we can afford to clamp. This means the anti-aliasing
     * of these ridiculously high frequency waves will be worse. But i mean
     * come on, right?!
     *
     * We choose 0.99 etc... since the library also hates 1 but I don't think
     * any of our algorithms here ever generate an exact 1.
     */
    inline float csip(float sip) { return std::clamp(sip, 0.f, 0.999999f); }
    template <int order, bool mirroredReset = false>
        requires(order == 1 || order == 2)
    void syncTurnaroundCorrection(float freq, float srval)
    {
        /*
         * Right what's this? Well, saw and square waves contain discontinuities,
         * whereas triangle and semisine waves are continuous but have instant slope
         * changes. This makes hard sync "fit" subjectively well with the former,
         * but for tri and semi, sweeping the sync ratio sounds kinda jittery.
         * We can get a much nicer result for those waves by resetting
         * to 1 - syncphase instead of 0. That's what mirroredReset is (only
         * semisine uses it in the end, triangle does its own restart).
         *
         * For a sine, finding a strategy that feels similarly congruent
         * is harder. Maybe later I'll (Andreya) will try a windowed sync
         * strategy, but for now we're just switching first and second order
         * corrections depending on where in the wave the reset happens.
         */
        if constexpr (mirroredReset)
        {
            // See comment in semisine impl
            float samplesInPast = (this->phase - 1) / (freq);
            float oldSlope = Impl::slopeAt(this->sphase);
            float newSlope = Impl::slopeAt(1 - this->sphase);
            float dSlope = newSlope - oldSlope;
            this->blep.add(dSlope, 2, this->csip(samplesInPast));
        }
        else
        {
            float samplesInPast = (this->phase - 1) / (freq);
            float syncSamplesInPast = samplesInPast * srval;
            float syncAtTurnaround = this->sphase - syncSamplesInPast * freq;
            float valueAtTurnaround = Impl::valueAt(syncAtTurnaround);
            float newValueAtTurnaround = Impl::valueAt(0);
            float changeAtTurnaround = newValueAtTurnaround - valueAtTurnaround;

            this->blep.add(changeAtTurnaround, order, this->csip(samplesInPast));
        }
    }

    signalsmith::blep::EllipticBlep<float> blep;
    signalsmith::blep::EllipticBlepAllpass<float> allpass;
    float phase = 0, sphase = 0;
    bool onsetChargePending{true};

    void updateCenterSyncPhase(float srval)
    {
        /*
         * We need a different sync strategy for semi and tri as per
         * the comment in SyncTurnAroundCorrection().
         * Incrementing like we do in other waves is a bit too stateful
         * and fragile under modulation. Computing the sync phasor relative
         * to the leader worked better. The way this works is that at 1:1
         * sync ratio, the sphase and phase hit 0.5 exactly at the same time.
         * That must stay true as you sweep sync ratio up. This function does that.
         */
        auto offset = -1.f / (2.f * srval) + .5f;
        auto scaledPhase = (this->phase - offset) * srval;
        this->sphase = std::fmod(std::fmod(scaledPhase, 1) + 1, 1);
    }

    typename SmoothingStrategy::smoothValue_t sratio, dphase;

    static std::unordered_map<size_t, bool> poled;
    double sampleRate{1}, sampleRateInv{1};
};

template <typename SmoothingStrategy = LagSmoothingStrategy>
struct EBSaw : EBOscillatorBase<EBSaw<SmoothingStrategy>, SmoothingStrategy>
{
    float step()
    {
        auto freq = SmoothingStrategy::getValue(this->dphase);
        auto srval = SmoothingStrategy::getValue(this->sratio);

        this->phase += freq;
        this->sphase += freq * srval;

        this->blep.step();

        if (this->phase >= 1)
        {
            this->template syncTurnaroundCorrection<1>(freq, srval);
            this->phase -= 1;
            this->sphase = this->phase * srval;
        }
        else if (this->sphase >= 1)
        {
            float samplesInPast = (this->sphase - 1) / (srval * freq);
            this->sphase = (this->sphase - 1);
            this->blep.add(-2, 1, this->csip(samplesInPast));
        }

        float result = valueAt(this->sphase); // naive sawtooth

        result += this->blep.get(); // add in BLEP residue

        result = this->allpass(result); // (optional) phase correction

        SmoothingStrategy::process(this->dphase);
        SmoothingStrategy::process(this->sratio);

        return result;
    }

    static float valueAt(float sphase) { return 2 * sphase - 1; }
};

namespace detail
{
/*
 * Where a triangle's corners sit and the slopes between them, for a width: the share of
 * each cycle spent rising. The falling zero crossing stays at phase 0 whatever the width,
 * so the bottom corner is at (1 - width) / 2 and the top one width later. Slopes are per
 * unit of phase.
 */
template <bool skews> struct EBTriShape
{
    float bottom, top, rise, fall;
    // the least phase between two corners; a sample which moves less crosses one at most
    float gap;

    static constexpr EBTriShape forWidth(float w)
    {
        if constexpr (skews)
        {
            return {(1 - w) * 0.5f, (1 + w) * 0.5f, 2 / w, -2 / (1 - w), w < 1 - w ? w : 1 - w};
        }
        else
        {
            return {0.f, .5f, 4.f, -4.f, .5f};
        }
    }
    constexpr float valueAt(float sphase) const
    {
        if constexpr (skews)
        {
            if (sphase >= bottom && sphase < top)
                return -1 + rise * (sphase - bottom);
            return 1 + fall * (sphase >= top ? sphase - top : sphase + 1 - top);
        }
        else
        {
            // Starts ascending, else the sync logic
            // (explained in SyncTurnaroundCorrection())
            // doesn't work
            if (sphase < 0.5)
                return 4 * sphase - 1;
            return -4 * sphase + 3;
        }
    }
    constexpr float slopeAt(float sphase) const
    {
        if constexpr (skews)
        {
            return sphase >= bottom && sphase < top ? rise : fall;
        }
        else
        {
            if (sphase < 0.5)
                return 4.f;
            return -4.f;
        }
    }
};

/*
 * The triangle and the triangle to saw share this. The triangle's shape is a compile time
 * constant; the triangle to saw rebuilds its own when its width moves.
 *
 * The slope corrections have to add up to the slope the naive shape actually has. The
 * blep's slow poles integrate whatever is left over, so a corner which goes unreported
 * (two in one sample, one either side of a sync restart) charges them a little each cycle
 * until the output runs away. So every corner the follower crosses is reported at its own
 * time, from the slope the blep was last told about, as is a sync restart's kink back to
 * the falling slope; a moving width is squared up after.
 */
template <typename Impl, typename SmoothingStrategy, bool skews>
struct EBTriCore : EBOscillatorBase<Impl, SmoothingStrategy>
{
    EBTriCore()
    {
        if constexpr (skews)
            SmoothingStrategy::setValueInstant(width, 0.5);
        reset();
    }
    void reset()
    {
        EBOscillatorBase<Impl, SmoothingStrategy>::reset();
        if constexpr (skews)
            SmoothingStrategy::resetFirstRun(width);
    }

    float step()
    {
        auto freq = SmoothingStrategy::getValue(this->dphase);
        auto srval = SmoothingStrategy::getValue(this->sratio);
        if constexpr (skews)
        {
            auto w = SmoothingStrategy::getValue(width);
            if (w != skewedWidth)
            {
                currentShape = EBTriShape<true>::forWidth(w);
                skewedWidth = w;
            }
        }
        const auto &sh = shape();
        auto dsphase = srval * freq;

        // a fresh blep has been told nothing, so start the slope it knows from here
        if (this->onsetChargePending)
        {
            toldSlope = sh.slopeAt(this->sphase);
            chargeOnset(dsphase, srval, sh);
        }

        auto from = this->sphase;
        this->phase += freq;
        if constexpr (skews)
        {
            this->sphase += dsphase;
        }
        else
        {
            this->updateCenterSyncPhase(srval);
        }

        this->blep.step();

        // this turns us around externally
        if (this->phase >= 1)
        {
            restart(from, freq, srval, dsphase, sh);
        }
        else
        {
            auto to = this->sphase;
            if (dsphase < sh.gap)
            {
                // at most one corner, and it is the next one after where the sample started
                if (from < sh.bottom)
                {
                    if (to >= sh.bottom)
                        kink(sh.rise, (to - sh.bottom) / dsphase, dsphase);
                }
                else if (from < sh.top)
                {
                    if (to >= sh.top)
                        kink(sh.fall, (to - sh.top) / dsphase, dsphase);
                }
                else if (to >= sh.bottom + 1)
                {
                    kink(sh.rise, (to - sh.bottom - 1) / dsphase, dsphase);
                }
            }
            else
            {
                corners(from, to, 0, dsphase, sh);
            }
            if constexpr (skews)
            {
                if (to >= 1)
                    this->sphase -= 1;
            }
        }

        // a moving width changes the slope between corners; tell the blep that too
        if constexpr (skews)
            if (auto now = sh.slopeAt(this->sphase); now != toldSlope)
                kink(now, 0, dsphase);

        float result{0};
        result = sh.valueAt(this->sphase); // naive triangle

        result += this->blep.get();     // add in BLEP residue
        result = this->allpass(result); // (optional) phase correction

        SmoothingStrategy::process(this->dphase);
        SmoothingStrategy::process(this->sratio);
        if constexpr (skews)
            SmoothingStrategy::process(width);

        return result;
    }

  protected:
    int count{0};
    const EBTriShape<skews> &shape() const { return currentShape; }

    void kink(float to, float samplesInPast, float dsphase)
    {
        this->blep.add((to - toldSlope) * dsphase, 2, this->csip(samplesInPast));
        toldSlope = to;
    }

    // every corner the follower crosses going from a to b, which ends this many samples
    // before now; in time order, so each kinks from the slope before it
    void corners(float a, float b, float endsInPast, float dsphase, const EBTriShape<skews> &sh)
    {
        if (!(dsphase > 0))
            return;
        const std::pair<float, float> cs[]{{sh.bottom, sh.rise},
                                           {sh.top, sh.fall},
                                           {sh.bottom + 1, sh.rise},
                                           {sh.top + 1, sh.fall}};
        for (auto [c, to] : cs)
        {
            if (c > b)
                break;
            if (c > a)
                kink(to, endsInPast + (b - c) / dsphase, dsphase);
        }
    }

    // the leader came round, so the follower resets (either to 0 or to 1 - sphase)
    void restart(float from, float freq, float srval, float dsphase, const EBTriShape<skews> &sh)
    {
        if constexpr (skews)
        {
            float samplesInPast = (this->phase - 1) / freq;
            float atRestart = this->sphase - samplesInPast * dsphase;
            corners(from, atRestart, samplesInPast, dsphase, sh);
            // the value jumps back to phase 0's, unless the follower got there too
            if (this->sphase < 1)
                this->blep.add(sh.valueAt(0) - sh.valueAt(atRestart), 1, this->csip(samplesInPast));
            // and the slope back to the falling one, which it may already be on
            kink(sh.fall, samplesInPast, dsphase);

            this->phase -= 1;
            this->sphase = this->phase * srval;
            corners(0, this->sphase, 0, dsphase, sh);
        }
        else
        {
            float samplesInPast = (this->phase - 1) / freq;
            float atRestart = this->sphase - samplesInPast * dsphase;
            corners(from, atRestart, samplesInPast, dsphase, sh);
            // In this case everything is a kink. No 1st order cuts.
            if (this->sphase < 1)
                kink(sh.slopeAt(1 - this->sphase), samplesInPast, dsphase);

            this->phase -= 1;

            auto offset = -1.f / (2.f * srval) + .5f;
            auto scaledFor0 = -offset * srval;
            auto sphaseAt0 = std::fmod(std::fmod(scaledFor0, 1) + 1, 1);

            this->updateCenterSyncPhase(srval);

            corners(sphaseAt0, this->sphase, 0, dsphase, sh);
        }
    }

    /*
     * Each corner's kinks are a train which, from cold, the blep's slow poles have to charge
     * on, and that rings up at the start of a note; the more so skewed, where the trains are
     * far apart and strong. Start the poles where a running oscillator would have left them.
     * Under sync the pattern repeats each leader cycle: the corners the follower crosses on
     * its way from 0 to the sync ratio, then the restart's kink back to the falling slope.
     */
    void chargeOnset(float dsphase, float srval, const EBTriShape<skews> &sh)
    {
        this->onsetChargePending = false;
        // past this many corners a cycle the charge costs more than the ring it saves
        if (!(dsphase > 0) || !(srval > 0) || srval > 32)
            return;

        auto freq = dsphase / srval, period = 1 / freq;
        auto corner = (sh.rise - sh.fall) * dsphase;
        // samples since the leader was last at this share of its cycle
        auto since = [&](float at) {
            return (this->phase - at + (this->phase < at ? 1 : 0)) / freq;
        };
        for (float k = 0; k < srval; ++k)
        {
            if (sh.bottom + k < srval)
                this->blep.addPeriodic(corner, 2, period, since((sh.bottom + k) / srval));
            if (sh.top + k < srval)
                this->blep.addPeriodic(-corner, 2, period, since((sh.top + k) / srval));
        }
        auto restartKink = sh.fall - sh.slopeAt(srval - std::floor(srval));
        if (restartKink != 0)
            this->blep.addPeriodic(restartKink * dsphase, 2, period, since(0));
    }

    // only the triangle to saw moves these
    typename SmoothingStrategy::smoothValue_t width;
    EBTriShape<skews> currentShape{};
    float skewedWidth{0.5f};
    // the slope the blep has been told the naive shape has
    float toldSlope{0};
};
} // namespace detail

/*
 * A triangle which leans over into a saw. The width is the share of each cycle spent
 * rising: 0.5 is the triangle, and towards 1 (or 0) a rising (or falling) saw.
 */
template <typename SmoothingStrategy = LagSmoothingStrategy>
struct EBTriToSaw : detail::EBTriCore<EBTriToSaw<SmoothingStrategy>, SmoothingStrategy, true>
{
    void setWidth(float w)
    {
        SmoothingStrategy::setTarget(this->width, std::clamp(w, 0.01f, 0.99f));
    }
    static float valueAt(float sphase, float w)
    {
        return detail::EBTriShape<true>::forWidth(w).valueAt(sphase);
    }
};
/*
 * A triangle without the skew, in which sync uses the mirrored phase strategy
 * guaranteeing a 2nd-order discontinuity at the reset.
 */
template <typename SmoothingStrategy = LagSmoothingStrategy>
struct EBTri : detail::EBTriCore<EBTri<SmoothingStrategy>, SmoothingStrategy, false>
{
};

template <typename SmoothingStrategy = LagSmoothingStrategy>
struct EBApproxSin : EBOscillatorBase<EBApproxSin<SmoothingStrategy>, SmoothingStrategy>
{
    float step()
    {
        auto freq = SmoothingStrategy::getValue(this->dphase);
        auto srval = SmoothingStrategy::getValue(this->sratio);

        this->phase += freq;
        this->sphase += freq * srval;

        this->blep.step();

        // this turns us around externally
        if (this->phase >= 1)
        {
            // If the ratio is an integer (including 0 semitones aka 1:1)
            // we're continuous everywhere, no correction needed.
            if (this->sphase < 1)
            {
                /*
                 * If the sync ratio is exactly halfway between integers, the wave
                 * will be continuous but its slope won't be, so we do a second order
                 * correction. Most of the time though, the sync reset will be
                 * discontinuous, needing of a first order one.
                 * The tolerance is set such that typing 7.02 semitones actually hits the
                 * 2nd order one. Perhaps we ought to actually subtly correct the ratio to be
                 * 1.5 and not 1.5000389?
                 */
                constexpr auto tolerance{.0005f};
                if (std::fabs((srval - .5f) - std::floor(srval)) < tolerance)
                {
                    this->template syncTurnaroundCorrection<2>(freq, srval);
                }
                else
                {
                    this->template syncTurnaroundCorrection<1>(freq, srval);
                }
            }
            this->phase -= 1;
            this->sphase = this->phase * srval;
        }
        else if (this->sphase >= 1)
        {
            this->sphase -= 1;
        }

        float result = valueAt(this->sphase); // naive synced approximate sine

        result += this->blep.get();     // add in BLEP residue
        result = this->allpass(result); // (optional) phase correction

        SmoothingStrategy::process(this->dphase);
        SmoothingStrategy::process(this->sratio);

        return result;
    }
    static float valueAt(float sphase)
    {
        float sign{1.f};
        if (sphase > 0.5)
        {
            sphase = sphase - 0.5;
            sign = -1.f;
        }
        auto ang = sphase * 360.0;
        auto res = sign * 4 * ang * (180 - ang) / (40500 - ang * (180 - ang));
        return res;
    }
};

template <typename SmoothingStrategy = LagSmoothingStrategy>
struct EBApproxSemiSin : EBOscillatorBase<EBApproxSemiSin<SmoothingStrategy>, SmoothingStrategy>
{
    float step()
    {
        auto freq = SmoothingStrategy::getValue(this->dphase);
        auto srval = SmoothingStrategy::getValue(this->sratio);

        auto dphase = srval * freq;
        // sync hands sphase back at the phase turnaround mid flight, so we only get
        // floor(srval) turnarounds a cycle however fast sphase itself is running
        auto turnsPerSample = std::floor(srval) * freq;

        if (this->onsetChargePending)
            chargeOnset(dphase, turnsPerSample);

        this->phase += freq;
        this->updateCenterSyncPhase(srval);

        this->blep.step();

        // take the mean back out of the turnaround train, so the blep's slow poles never
        // see a DC term to charge on however fast the pitch is moving
        this->blep.add(-(float)(M_PI * M_PI * dphase * turnsPerSample), 2);

        if (this->sphase >= 1)
        {
            // so at this point we are moving from pi/2 sin(pi x) the derivative
            // of which is pi^2/2 cos(pi x) so the deriv goes from -pi^2/2 to pi^2/2 or
            // a change of pi^2

            float samplesInPast = (this->sphase - 1) / (srval * freq);
            auto dDeriv = M_PI * M_PI * srval * freq;
            this->blep.add(dDeriv, 2, this->csip(samplesInPast));
        }

        // this turns us around externally
        if (this->phase >= 1)
        {
            if (this->sphase < 1)
            {
                this->template syncTurnaroundCorrection<2, true>(freq, srval);
            }
            this->phase -= 1;
            this->updateCenterSyncPhase(srval);
        }

        float result = valueAt(this->sphase); // naive synced semisine

        result += this->blep.get();     // add in BLEP residue
        result = this->allpass(result); // (optional) phase correction

        SmoothingStrategy::process(this->dphase);
        SmoothingStrategy::process(this->sratio);

        return result;
    }
    /*
     * Unlike the other shapes every turnaround kicks the derivative the same way, so from
     * cold the blep's slow poles have to charge on a train they only ever see one side of.
     * Left alone that rings up as f^2 over the first hundred milliseconds of a note,
     * inaudible down low and deafening up at C9. Start them where they would have settled,
     * counting the mean removal step() feeds them for the rest of the note.
     */
    void chargeOnset(double dphase, double turnsPerSample)
    {
        this->onsetChargePending = false;

        if (dphase <= 0 || turnsPerSample <= 0)
            return;

        this->blep.addPeriodic(M_PI * M_PI * dphase, 2, 1.0 / turnsPerSample,
                               this->sphase / dphase);
        this->blep.addConstant(-(float)(M_PI * M_PI * dphase * turnsPerSample), 2);
    }

    static float valueAt(float sphase)
    {
        sphase *= 0.5;
        auto ang = sphase * 360.0;
        auto res = 4 * ang * (180 - ang) / (40500 - ang * (180 - ang));

        return M_PI * res * 0.5 - 1.0;
    }
    static float slopeAt(float sphase)
    {
        return M_PI * valueAt(sphase > .5f ? sphase - .5f : sphase + .5f);
    }
};

template <typename SmoothingStrategy = LagSmoothingStrategy>
struct EBPulse : EBOscillatorBase<EBPulse<SmoothingStrategy>, SmoothingStrategy>
{
    EBPulse()
    {
        SmoothingStrategy::setValueInstant(width, 0.5);
        reset();
    }
    void reset()
    {
        level = 1.0;
        EBOscillatorBase<EBPulse<SmoothingStrategy>, SmoothingStrategy>::reset();
        SmoothingStrategy::resetFirstRun(width);
    }

    void setWidth(float w) { SmoothingStrategy::setTarget(width, std::clamp(w, 0.01f, 0.99f)); }

    float step()
    {
        auto freq = SmoothingStrategy::getValue(this->dphase);
        auto srval = SmoothingStrategy::getValue(this->sratio);
        auto wval = SmoothingStrategy::getValue(this->width);

        this->phase += freq;
        this->sphase += freq * srval;

        this->blep.step();

        const float dsphase = freq * srval;
        if (this->phase >= 1)
        {
            // edges before the restart, then the restart's own
            float samplesInPast = (this->phase - 1) / freq;
            edges(this->sphase - samplesInPast * dsphase, samplesInPast, dsphase, wval);
            if (level < 0)
                edge(1, samplesInPast);

            this->phase -= 1;
            this->sphase = this->phase * srval;
        }
        this->sphase = edges(this->sphase, 0, dsphase, wval);

        float result = level;

        result += this->blep.get();     // add in BLEP residue
        result = this->allpass(result); // (optional) phase correction

        // Remove DC offset: pulse wave integral is width * 1 + (1-width) * (-1) = 2*width - 1
        result -= (2.0f * wval - 1.0f);

        SmoothingStrategy::process(this->dphase);
        SmoothingStrategy::process(this->sratio);
        SmoothingStrategy::process(this->width);

        return result;
    }

  protected:
    void edge(float to, float samplesInPast)
    {
        this->blep.add(to - level, 1, this->csip(samplesInPast));
        level = to;
    }

    // every edge the follower crosses getting to sphase, which it reached this many samples
    // ago, in time order; returns sphase wrapped
    float edges(float sphase, float endsInPast, float dsphase, float w)
    {
        if (level > 0 && sphase > w)
            edge(-1, endsInPast + (sphase - w) / dsphase);
        if (sphase > 1)
        {
            sphase -= 1;
            edge(1, endsInPast + sphase / dsphase);
            if (sphase > w)
                edge(-1, endsInPast + (sphase - w) / dsphase);
        }
        return sphase;
    }

    // SmoothingStrategy::smoothValue_t width;
    typename SmoothingStrategy::smoothValue_t width;
    float level{1};
};
} // namespace sst::basic_blocks::dsp
#endif // ELLIPTICBLEPOSCILLATORS_H
