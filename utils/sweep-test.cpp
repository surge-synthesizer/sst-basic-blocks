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

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <string>

#include "sst/basic-blocks/dsp/EllipticBlepOscillators.h"

struct RIFFWavWriter
{
    static constexpr size_t fnameLen{8192};
    char fname[fnameLen];
    FILE *outf{nullptr};
    size_t elementsWritten{0};
    size_t fileSizeLocation{0};
    size_t dataSizeLocation{0};
    size_t dataLen{0};

    uint16_t nChannels{2};

    std::string errMsg{};

    RIFFWavWriter() {}

    RIFFWavWriter(const char *f, uint16_t chan) : nChannels(chan)
    {
        strncpy(fname, f, fnameLen);
        fname[fnameLen - 1] = '\0';
    }
    ~RIFFWavWriter()
    {
        if (!closeFile())
        {
            // Unhandleable error here. Throwing is bad. Reporting is useless.
        }
    }

    void writeRIFFHeader()
    {
        pushc4('R', 'I', 'F', 'F');
        fileSizeLocation = elementsWritten;
        pushi32(0);
        pushc4('W', 'A', 'V', 'E');
    }

    void writeFMTChunk(int32_t samplerate)
    {
        pushc4('f', 'm', 't', ' ');
        pushi32(16);
        pushi16(3);         // IEEE float
        pushi16(nChannels); // channels
        pushi32(samplerate);
        pushi32(samplerate * nChannels * 4); // channels * bytes * samplerate
        pushi16(nChannels * 4);              // align on pair of 4 byte samples
        pushi16(8 * 4);                      // bits per sample
    }

    void writeINSTChunk(char keyroot, char keylow, char keyhigh, char vellow, char velhigh)
    {
        pushc4('i', 'n', 's', 't');
        pushi32(8);
        pushi8(keyroot);
        pushi8(0);
        pushi8(127);
        pushi8(keylow);
        pushi8(keyhigh);
        pushi8(vellow);
        pushi8(velhigh);
        pushi8(0);
    }

    void startDataChunk()
    {
        pushc4('d', 'a', 't', 'a');
        dataSizeLocation = elementsWritten;
        pushi32(0);
    }

    void pushSamples(float d[2])
    {
        if (outf)
        {
            elementsWritten += fwrite(d, 1, nChannels * sizeof(float), outf);
            dataLen += nChannels * sizeof(float);
        }
    }

    void pushInterleavedBlock(float *d, size_t nSamples)
    {
        if (outf)
        {
            elementsWritten += fwrite(d, 1, nSamples * sizeof(float), outf);
            dataLen += nSamples * sizeof(float);
        }
    }

    void pushc4(char a, char b, char c, char d)
    {
        char f[4]{a, b, c, d};
        pushc4(f);
    }
    void pushc4(char f[4])
    {
        if (outf)
            elementsWritten += fwrite(f, sizeof(char), 4, outf);
    }

    void pushi32(int32_t i)
    {
        if (outf)
            elementsWritten += std::fwrite(&i, sizeof(char), sizeof(uint32_t), outf);
    }

    void pushi16(int16_t i)
    {
        if (outf)
            elementsWritten += fwrite(&i, sizeof(char), sizeof(uint16_t), outf);
    }

    void pushi8(char i)
    {
        if (outf)
            elementsWritten += std::fwrite(&i, 1, 1, outf);
    }
    [[nodiscard]] bool openFile()
    {
        elementsWritten = 0;
        dataLen = 0;
        dataSizeLocation = 0;
        fileSizeLocation = 0;

        outf = fopen(fname, "wb");
        if (!outf)
        {
            errMsg = "Unable to open '" + std::string(fname) + "' for writing";
            return false;
        }
        return true;
    }

    bool isOpen() { return outf != nullptr; }
    [[nodiscard]] bool closeFile()
    {
        if (outf)
        {
            int res;
            res = std::fseek(outf, fileSizeLocation, SEEK_SET);
            if (res)
            {
                std::cout << "SEEK ZERO ERROR" << std::endl;
                return false;
            }
            int32_t chunklen = elementsWritten - 8; // minus riff and size
            fwrite(&chunklen, sizeof(uint32_t), 1, outf);

            res = std::fseek(outf, dataSizeLocation, SEEK_SET);
            if (res)
            {
                return false;
                std::cout << "SEEK ONE ERROR" << std::endl;
            }
            fwrite(&dataLen, sizeof(uint32_t), 1, outf);
            std::fclose(outf);
            outf = nullptr;
        }
        return true;
    }

    [[nodiscard]] size_t getSampleCount() const { return dataLen / (nChannels * sizeof(float)); }
};

static constexpr int blockSize{8};
namespace sdsp = sst::basic_blocks::dsp;
using ss = sdsp::BlockInterpSmoothingStrategy<blockSize>;

// the same phase and sync logic as the EB oscillators, with no blep
template <typename Shape> struct Naive
{
    Shape shape;
    double sampleRate{1};
    double phase{0}, sphase{0};
    ss::smoothValue_t dphase, sratio;

    explicit Naive(Shape s) : shape(s) {}

    void setSampleRate(double sr) { sampleRate = sr; }
    void setFrequency(float f) { ss::setTarget(dphase, f / sampleRate); }
    void setSyncRatio(float r) { ss::setTarget(sratio, r); }

    float step()
    {
        auto freq = ss::getValue(dphase);
        auto srval = ss::getValue(sratio);
        phase += freq;
        sphase += freq * srval;
        if (phase >= 1)
        {
            phase -= 1;
            sphase = phase * srval;
        }
        else if (sphase >= 1)
        {
            sphase -= 1;
        }
        ss::process(dphase);
        ss::process(sratio);
        return shape((float)sphase);
    }
};

template <typename T> bool writeSweep(T &inst, const std::string &path, int sampleRate, float sync)
{
    static constexpr double startHz{100};
    // with the fundamental at half of nyquist only the first harmonic is left
    const double topHz = startHz + (sampleRate - startHz) * 0.25;

    inst.setSampleRate(sampleRate);

    RIFFWavWriter writer(path.c_str(), 1);
    if (!writer.openFile())
    {
        std::cerr << writer.errMsg << std::endl;
        return false;
    }
    writer.writeRIFFHeader();
    writer.writeFMTChunk(sampleRate);
    writer.startDataChunk();

    for (int i = 0; i < sampleRate * 2; ++i)
    {
        if (i % blockSize == 0)
        {
            double fi = (double)i / sampleRate;
            if (fi > 1)
                fi = 2 - fi;
            inst.setFrequency(startHz + fi * (topHz - startHz));
            inst.setSyncRatio(sync);
        }
        float s = inst.step();
        writer.pushInterleavedBlock(&s, 1);
    }
    return writer.closeFile();
}

int main(int argc, char **argv)
{
    if (argc < 2 || argc > 3)
    {
        std::cerr << "usage: " << argv[0] << " output-directory [sample-rate]" << std::endl;
        return 1;
    }
    const std::filesystem::path outDir{argv[1]};
    const int sampleRate = argc > 2 ? std::atoi(argv[2]) : 48000;
    if (sampleRate < 8000)
    {
        std::cerr << "sample rate must be a number, at least 8000" << std::endl;
        return 1;
    }
    std::error_code ec;
    std::filesystem::create_directories(outDir, ec);
    if (ec)
    {
        std::cerr << "cannot create " << argv[1] << ": " << ec.message() << std::endl;
        return 1;
    }

    bool ok{true};
    auto pair = [&](const std::string &name, auto osc, auto shape, float sync = 1.f) {
        Naive naive(shape);
        ok = writeSweep(osc, (outDir / (name + ".wav")).string(), sampleRate, sync) && ok;
        ok = writeSweep(naive, (outDir / (name + "-naive.wav")).string(), sampleRate, sync) && ok;
    };

    auto pulse = [](float w) {
        sdsp::EBPulse<ss> osc;
        osc.setWidth(w);
        return osc;
    };
    auto pulseShape = [](float w) {
        return [w](float p) { return (p > w ? -1.f : 1.f) - (2 * w - 1); };
    };
    auto triToSaw = [](float w) {
        sdsp::EBTriToSaw<ss> osc;
        osc.setWidth(w);
        return osc;
    };
    auto triToSawShape = [](float w) {
        return [w](float p) { return sdsp::EBTriToSaw<ss>::valueAt(p, w); };
    };

    using Saw = sdsp::EBSaw<ss>;
    using Tri = sdsp::EBTri<ss>;
    using Sin = sdsp::EBApproxSin<ss>;
    using SemiSin = sdsp::EBApproxSemiSin<ss>;

    pair("sweepSaw", Saw(), &Saw::valueAt);
    pair("sweepTri", Tri(), &Tri::valueAt);
    pair("sweepPulse", pulse(0.5f), pulseShape(0.5f));
    pair("sweepPulseWidth10", pulse(0.1f), pulseShape(0.1f));
    pair("sweepPulseWidth90", pulse(0.9f), pulseShape(0.9f));
    pair("sweepSin", Sin(), &Sin::valueAt);
    pair("sweepSemiSin", SemiSin(), &SemiSin::valueAt);
    pair("sweepTriToSawWidth75", triToSaw(0.75f), triToSawShape(0.75f));
    pair("sweepTriToSawWidth95", triToSaw(0.95f), triToSawShape(0.95f));

    static constexpr float sync{2.7f};
    pair("syncSaw", Saw(), &Saw::valueAt, sync);
    pair("syncTri", Tri(), &Tri::valueAt, sync);
    pair("syncPulse", pulse(0.5f), pulseShape(0.5f), sync);
    pair("syncSin", Sin(), &Sin::valueAt, sync);

    return ok ? 0 : 1;
}
