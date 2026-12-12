#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <algorithm>
#include <array>
#include <cmath>

// KABOKO DSP building blocks. Original design: a functionally-equivalent mixbus
// "glue / harmonic / limiter" chain. Values are design decisions, to be tuned by ear
// and by measurement. No code or data from any commercial plugin is used.

namespace kaboko
{
constexpr double kPi = 3.14159265358979323846;

// ---------------------------------------------------------------- biquads (RBJ)
struct BiquadCoeffs
{
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
};

inline BiquadCoeffs normalise (double b0, double b1, double b2, double a0, double a1, double a2)
{
    BiquadCoeffs c;
    c.b0 = b0 / a0; c.b1 = b1 / a0; c.b2 = b2 / a0;
    c.a1 = a1 / a0; c.a2 = a2 / a0;
    return c;
}

inline double clampFreq (double fs, double f) { return std::min (std::max (f, 5.0), fs * 0.45); }

inline BiquadCoeffs makeLowpass (double fs, double f, double q)
{
    const double w0 = 2.0 * kPi * clampFreq (fs, f) / fs, cs = std::cos (w0), sn = std::sin (w0);
    const double alpha = sn / (2.0 * q);
    return normalise ((1.0 - cs) * 0.5, 1.0 - cs, (1.0 - cs) * 0.5, 1.0 + alpha, -2.0 * cs, 1.0 - alpha);
}

inline BiquadCoeffs makeHighpass (double fs, double f, double q)
{
    const double w0 = 2.0 * kPi * clampFreq (fs, f) / fs, cs = std::cos (w0), sn = std::sin (w0);
    const double alpha = sn / (2.0 * q);
    return normalise ((1.0 + cs) * 0.5, -(1.0 + cs), (1.0 + cs) * 0.5, 1.0 + alpha, -2.0 * cs, 1.0 - alpha);
}

inline BiquadCoeffs makePeak (double fs, double f, double q, double gainDb)
{
    const double A = std::pow (10.0, gainDb / 40.0);
    const double w0 = 2.0 * kPi * clampFreq (fs, f) / fs, cs = std::cos (w0), sn = std::sin (w0);
    const double alpha = sn / (2.0 * q);
    return normalise (1.0 + alpha * A, -2.0 * cs, 1.0 - alpha * A, 1.0 + alpha / A, -2.0 * cs, 1.0 - alpha / A);
}

inline BiquadCoeffs makeLowShelf (double fs, double f, double q, double gainDb)
{
    const double A = std::pow (10.0, gainDb / 40.0);
    const double w0 = 2.0 * kPi * clampFreq (fs, f) / fs, cs = std::cos (w0), sn = std::sin (w0);
    const double alpha = sn / (2.0 * q), t = 2.0 * std::sqrt (A) * alpha;
    return normalise (A * ((A + 1.0) - (A - 1.0) * cs + t),
                      2.0 * A * ((A - 1.0) - (A + 1.0) * cs),
                      A * ((A + 1.0) - (A - 1.0) * cs - t),
                      (A + 1.0) + (A - 1.0) * cs + t,
                      -2.0 * ((A - 1.0) + (A + 1.0) * cs),
                      (A + 1.0) + (A - 1.0) * cs - t);
}

inline BiquadCoeffs makeHighShelf (double fs, double f, double q, double gainDb)
{
    const double A = std::pow (10.0, gainDb / 40.0);
    const double w0 = 2.0 * kPi * clampFreq (fs, f) / fs, cs = std::cos (w0), sn = std::sin (w0);
    const double alpha = sn / (2.0 * q), t = 2.0 * std::sqrt (A) * alpha;
    return normalise (A * ((A + 1.0) + (A - 1.0) * cs + t),
                      -2.0 * A * ((A - 1.0) + (A + 1.0) * cs),
                      A * ((A + 1.0) + (A - 1.0) * cs - t),
                      (A + 1.0) - (A - 1.0) * cs + t,
                      2.0 * ((A - 1.0) - (A + 1.0) * cs),
                      (A + 1.0) - (A - 1.0) * cs - t);
}

class Biquad
{
public:
    void set (const BiquadCoeffs& c) noexcept { c_ = c; }
    void reset() noexcept { z1 = z2 = 0.0; }
    inline double process (double x) noexcept
    {
        const double y = c_.b0 * x + z1;
        z1 = c_.b1 * x - c_.a1 * y + z2;
        z2 = c_.b2 * x - c_.a2 * y;
        return y;
    }

private:
    BiquadCoeffs c_;
    double z1 = 0.0, z2 = 0.0;
};

// ---------------------------------------------------------------- Linkwitz-Riley 4
struct LR4Split
{
    Biquad lp1, lp2, hp1, hp2;

    void prepare (double fs, double f)
    {
        const auto l = makeLowpass (fs, f, 0.70710678118);
        const auto h = makeHighpass (fs, f, 0.70710678118);
        lp1.set (l); lp2.set (l); hp1.set (h); hp2.set (h);
    }
    void reset() noexcept { lp1.reset(); lp2.reset(); hp1.reset(); hp2.reset(); }
    inline void process (double x, double& lo, double& hi) noexcept
    {
        lo = lp2.process (lp1.process (x));
        hi = hp2.process (hp1.process (x));
    }
    inline double processLow (double x) noexcept  { return lp2.process (lp1.process (x)); }
    inline double processHigh (double x) noexcept { return hp2.process (hp1.process (x)); }
};

// 3 bands, LR4 at f1 and f2, low band is all-passed at f2 so the sum is flat.
struct Crossover3
{
    LR4Split s1, s2, apc;

    void prepare (double fs, double f1, double f2)
    {
        s1.prepare (fs, f1); s2.prepare (fs, f2); apc.prepare (fs, f2);
    }
    void reset() noexcept { s1.reset(); s2.reset(); apc.reset(); }
    inline void process (double x, double& low, double& mid, double& high) noexcept
    {
        double lo, rest, m, h, a, b;
        s1.process (x, lo, rest);
        s2.process (rest, m, h);
        apc.process (lo, a, b);
        low = a + b; mid = m; high = h;
    }
};

// ---------------------------------------------------------------- parallel saturation
// Harmonics generated only from the sub (<100 Hz) and air (>10 kHz) bands.
// y = tanh(d (x + b)) - tanh(d b), normalised to unit small-signal gain.
// Only the NON-LINEAR part (y - x) is added back, scaled by 'wet'.
class Saturator
{
public:
    void prepare (double fs)
    {
        for (auto& c : ch)
        {
            c.low.prepare (fs, 100.0);
            c.high.prepare (fs, 10000.0);
            c.reset();
        }
        dcR = 1.0 - (2.0 * kPi * 5.0 / fs);
    }
    void reset() noexcept { for (auto& c : ch) c.reset(); }

    void process (float* const* data, int numCh, int n, float wet, float drive)
    {
        const double b = 0.1;
        const double d = drive;
        const double tb = std::tanh (d * b);
        const double norm = 1.0 / (d * (1.0 - tb * tb));
        for (int k = 0; k < numCh && k < 2; ++k)
        {
            auto& c = ch[(size_t) k];
            float* x = data[k];
            for (int i = 0; i < n; ++i)
            {
                const double in = x[i];
                const double lo = c.low.processLow (in);
                const double hi = c.high.processHigh (in);
                const double fl = (std::tanh (d * (lo + b)) - tb) * norm;
                const double fh = (std::tanh (d * (hi + b)) - tb) * norm;
                double w = (fl - lo) + (fh - hi);
                const double y = w - c.dcX + dcR * c.dcY;
                c.dcX = w; c.dcY = y;
                x[i] = (float) (in + y * wet);
            }
        }
    }

private:
    struct Chan
    {
        LR4Split low, high;
        double dcX = 0.0, dcY = 0.0;
        void reset() noexcept { low.reset(); high.reset(); dcX = dcY = 0.0; }
    };
    std::array<Chan, 2> ch;
    double dcR = 0.999;
};

// ---------------------------------------------------------------- multiband glue compressor
// Auto-threshold feed-forward compressor. The threshold follows the band's own
// long-term level, so the glue amount is level-independent. Target GR: 1.5 .. 3 dB.
class MultibandComp
{
public:
    void prepare (double fs)
    {
        sr = fs;
        for (auto& x : xo)  x.prepare (fs, 200.0, 2500.0);
        for (auto& x : xsc) x.prepare (fs, 200.0, 2500.0);
        const double att[3] = { 15.0, 8.0, 3.0 };
        const double rel[3] = { 160.0, 110.0, 70.0 };
        for (int b = 0; b < 3; ++b)
        {
            attC[b] = 1.0 - std::exp (-1.0 / (att[b] * 0.001 * fs));
            relC[b] = 1.0 - std::exp (-1.0 / (rel[b] * 0.001 * fs));
        }
        detA = 1.0 - std::exp (-1.0 / (0.0005 * fs));
        detR = 1.0 - std::exp (-1.0 / (0.04 * fs));
        refUp = 1.0 - std::exp (-1.0 / (0.4 * fs));
        refDown = 1.0 - std::exp (-1.0 / (2.5 * fs));
        reset();
    }

    void reset()
    {
        for (auto& x : xo)  x.reset();
        for (auto& x : xsc) x.reset();
        for (auto& c : st) for (auto& s : c) s = BandState();
        for (auto& c : env) for (auto& e : c) e = 0.0;
        for (auto& g : grAvg) g = 0.0f;
    }

    // amount a = 0..2
    void process (float* L, float* R, const float* scL, const float* scR,
                  int n, bool link, bool enabled, float a)
    {
        const double ratio = 1.0 + 1.25 * (double) a;     // 1 .. 3.5
        const double slope = 1.0 - 1.0 / ratio;
        const bool active = enabled && slope > 1.0e-4;
        const bool ext = (scL != nullptr);
        double sumGr[3] = { 0, 0, 0 };

        for (int i = 0; i < n; ++i)
        {
            double sig[2][3], det[2][3];
            xo[0].process (L[i], sig[0][0], sig[0][1], sig[0][2]);
            xo[1].process (R[i], sig[1][0], sig[1][1], sig[1][2]);
            if (ext)
            {
                xsc[0].process (scL[i], det[0][0], det[0][1], det[0][2]);
                xsc[1].process (scR != nullptr ? scR[i] : scL[i], det[1][0], det[1][1], det[1][2]);
            }
            else
                for (int c = 0; c < 2; ++c) for (int b = 0; b < 3; ++b) det[c][b] = sig[c][b];

            double out[2] = { 0.0, 0.0 };
            for (int b = 0; b < 3; ++b)
            {
                double lv[2];
                for (int c = 0; c < 2; ++c)
                {
                    const double v = std::abs (det[c][b]);
                    double& e = env[c][b];
                    e += (v > e ? detA : detR) * (v - e);
                    lv[c] = 20.0 * std::log10 (std::max (e, 1.0e-6));
                }
                if (link) lv[0] = lv[1] = std::max (lv[0], lv[1]);

                for (int c = 0; c < 2; ++c)
                {
                    BandState& s = st[c][b];
                    if (lv[c] > -60.0)
                        s.ref += (lv[c] > s.ref ? refUp : refDown) * (lv[c] - s.ref);

                    double g = 0.0;
                    if (active)
                    {
                        const double over = lv[c] - (s.ref - 1.5);
                        const double knee = 6.0;
                        if (2.0 * over < -knee)                    g = 0.0;
                        else if (2.0 * std::abs (over) <= knee)    g = slope * (over + knee * 0.5) * (over + knee * 0.5) / (2.0 * knee);
                        else                                       g = slope * over;
                        g = std::min (g, 8.0);
                    }
                    s.gr += (g > s.gr ? attC[b] : relC[b]) * (g - s.gr);
                    out[c] += sig[c][b] * std::exp (-s.gr * 0.11512925465);
                    sumGr[b] += s.gr * 0.5;
                }
            }
            L[i] = (float) out[0];
            R[i] = (float) out[1];
        }
        const double inv = n > 0 ? 1.0 / (double) n : 0.0;
        for (int b = 0; b < 3; ++b) grAvg[b] = (float) (sumGr[b] * inv);
    }

    float getGr (int band) const noexcept { return grAvg[(size_t) band]; }

private:
    struct BandState { double ref = -30.0, gr = 0.0; };
    std::array<Crossover3, 2> xo, xsc;
    BandState st[2][3];
    double env[2][3] = {};
    double attC[3] = {}, relC[3] = {};
    double detA = 0.0, detR = 0.0, refUp = 0.0, refDown = 0.0, sr = 44100.0;
    std::array<float, 3> grAvg { 0.f, 0.f, 0.f };
};

// ---------------------------------------------------------------- look-ahead limiter
// Sliding-minimum + boxcar smoothing (1.5 ms look-ahead), release follower whose time
// depends on the crest factor (10 ms for transient material .. 250 ms for dense material).
// Peak detection estimates inter-sample peaks with a 4-point cubic interpolation.
class Limiter
{
public:
    void prepare (double fs)
    {
        sr = fs;
        lh = std::max (8, (int) std::lround (0.0015 * fs));
        lh = std::min (lh, 400);
        peakDecay = std::exp (-1.0 / (0.1 * fs));
        msCoef = 1.0 - std::exp (-1.0 / (0.05 * fs));
        reset();
    }
    void reset()
    {
        histL.fill (0.f); histR.fill (0.f);
        gRing.fill (1.f); minRing.fill (1.f);
        w = 0; sum = (double) lh; gf = 1.0f; peakEnv = 0.0; ms = 0.0;
        minGainBlock = 1.0f;
    }
    int getLatency() const noexcept { return lh; }
    float getGainReductionDb() const noexcept { return -20.0f * std::log10 (std::max (minGainBlock, 1.0e-4f)); }

    void process (float* L, float* R, int n, float ceiling, bool active)
    {
        const double crest = peakEnv / (std::sqrt (ms) + 1.0e-6);
        const double c = std::min (1.0, std::max (0.0, (crest - 2.0) / 3.6));
        const double relMs = 250.0 * (1.0 - c) + 10.0 * c;
        const float relCoef = (float) (1.0 - std::exp (-1.0 / (relMs * 0.001 * sr)));
        float blockMin = 1.0f;

        for (int i = 0; i < n; ++i)
        {
            const float xl = L[i], xr = R[i];
            histL[(size_t) w] = xl;
            histR[(size_t) w] = xr;

            peakEnv = std::max ((double) std::max (std::abs (xl), std::abs (xr)), peakEnv * peakDecay);
            ms += msCoef * (0.5 * ((double) xl * xl + (double) xr * xr) - ms);

            const int i0 = (w - 3) & mask, i1 = (w - 2) & mask, i2 = (w - 1) & mask, i3 = w;
            float peak = std::max (std::abs (histL[(size_t) i2]), std::abs (histR[(size_t) i2]));
            for (float u : { 0.25f, 0.5f, 0.75f })
            {
                peak = std::max (peak, std::abs (cubic (histL[(size_t) i0], histL[(size_t) i1], histL[(size_t) i2], histL[(size_t) i3], u)));
                peak = std::max (peak, std::abs (cubic (histR[(size_t) i0], histR[(size_t) i1], histR[(size_t) i2], histR[(size_t) i3], u)));
            }
            const float graw = (active && peak > ceiling) ? ceiling / peak : 1.0f;
            gRing[(size_t) w] = graw;

            float m = 1.0f;
            for (int k = 0; k < lh; ++k)
                m = std::min (m, gRing[(size_t) ((w - k) & mask)]);
            minRing[(size_t) w] = m;
            sum += (double) m - (double) minRing[(size_t) ((w - lh) & mask)];
            const float smooth = (float) (sum / (double) lh);

            const float r = gf + (1.0f - gf) * relCoef;
            gf = std::min (smooth, r);
            blockMin = std::min (blockMin, gf);

            const float dl = histL[(size_t) ((w - lh) & mask)];
            const float dr = histR[(size_t) ((w - lh) & mask)];
            if (active)
            {
                L[i] = juce::jlimit (-ceiling, ceiling, dl * gf);
                R[i] = juce::jlimit (-ceiling, ceiling, dr * gf);
            }
            else
            {
                L[i] = dl * gf;
                R[i] = dr * gf;
            }
            w = (w + 1) & mask;
        }
        minGainBlock = blockMin;
    }

private:
    static inline float cubic (float p0, float p1, float p2, float p3, float u) noexcept
    {
        return 0.5f * ((2.0f * p1) + (-p0 + p2) * u + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * u * u
                       + (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * u * u * u);
    }

    static constexpr int ringSize = 1024;
    static constexpr int mask = ringSize - 1;
    std::array<float, ringSize> histL {}, histR {}, gRing {}, minRing {};
    int w = 0, lh = 66;
    double sum = 66.0, sr = 44100.0, peakDecay = 0.999, msCoef = 0.001, peakEnv = 0.0, ms = 0.0;
    float gf = 1.0f, minGainBlock = 1.0f;
};

} // namespace kaboko
