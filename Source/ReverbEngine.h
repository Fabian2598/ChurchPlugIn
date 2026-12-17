/*
    Sanctum Church Reverb - DSP engine

    Signal flow (per stereo sample):

      input ─► pre-delay line ─┬─► early-reflection tap bank (image-source model of a
                               │   stone church: chapel / church / cathedral / basilica)
                               │
                               └─► 4-stage allpass diffuser ─► 16-line feedback delay
                                   network (Hadamard matrix) with per-line 3-band
                                   decay (low shelf / mid / high shelf) and gentle
                                   delay modulation  ─► late reverb

      early + late ─► width (M/S) ─► Lo-Cut / Hi-Cut ─► wet output
*/
#pragma once

#include <juce_dsp/juce_dsp.h>
#include <array>
#include <vector>
#include <cmath>
#include <algorithm>

namespace sanctum
{

static constexpr float kPi = 3.14159265358979f;

//==============================================================================
struct ReverbParams
{
    float preDelayMs = 30.0f;
    float size       = 0.7f;   // 0..1
    float decay      = 4.5f;   // seconds (RT60, mid band)
    float diffusion  = 0.8f;   // 0..1
    float modulation = 0.25f;  // 0..1
    float lowFreq    = 300.0f; // Hz
    float lowRatio   = 1.3f;   // x mid RT
    float highFreq   = 4000.0f;// Hz
    float highRatio  = 0.5f;   // x mid RT
    float loCut      = 60.0f;  // Hz
    float hiCut      = 10000.0f;
    float earlyDb    = -3.0f;
    float reverbDb   = 0.0f;
    float width      = 1.0f;   // 0..1.5
    int   space      = 2;      // 0 Chapel, 1 Church, 2 Cathedral, 3 Basilica
};

inline float spaceScale (int space)
{
    static constexpr float s[] = { 0.55f, 0.75f, 1.0f, 1.25f };
    return s[juce::jlimit (0, 3, space)];
}

inline float sizeToScale (float size01) { return 0.6f + 0.8f * juce::jlimit (0.0f, 1.0f, size01); }

inline float dbToGainOrOff (float db) { return db <= -59.5f ? 0.0f : std::pow (10.0f, db / 20.0f); }

//==============================================================================
//  Early reflections: image-source model of a rectangular stone nave.
//==============================================================================
struct ERTap { float delayMs, gainL, gainR, gain; };

inline std::vector<ERTap> computeEarlyTaps (int space, float size01)
{
    // Room dimensions in metres: width, length, height (stone, high ceilings)
    static constexpr float dims[4][3] = { { 9.0f, 18.0f,  8.0f },    // Chapel
                                          { 15.0f, 34.0f, 14.0f },   // Parish church
                                          { 26.0f, 78.0f, 30.0f },   // Cathedral
                                          { 36.0f, 110.0f, 36.0f } };// Basilica
    const int sp = juce::jlimit (0, 3, space);
    const float k = sizeToScale (size01);
    const float W = dims[sp][0] * k, L = dims[sp][1] * k, H = dims[sp][2] * k;

    const float sx = W * 0.5f,        sy = L * 0.25f, sz = 2.0f;   // source (altar / stage)
    const float lx = W * 0.5f + 1.3f, ly = L * 0.55f, lz = 1.6f;   // listener (pews)

    const float c = 343.0f;
    const float direct = std::sqrt ((sx - lx) * (sx - lx) + (sy - ly) * (sy - ly) + (sz - lz) * (sz - lz));
    const float beta = 0.84f; // stone reflection coefficient (amplitude)

    auto images = [] (float src, float dim, int m, int sign, float& pos, int& order)
    {
        if (sign > 0) { pos = 2.0f * (float) m * dim + src; order = std::abs (2 * m); }
        else          { pos = 2.0f * (float) m * dim - src; order = std::abs (2 * m - 1); }
    };

    std::vector<ERTap> taps;
    for (int mx = -2; mx <= 2; ++mx)
     for (int ax = -1; ax <= 1; ax += 2)
      for (int my = -2; my <= 2; ++my)
       for (int ay = -1; ay <= 1; ay += 2)
        for (int mz = -2; mz <= 2; ++mz)
         for (int az = -1; az <= 1; az += 2)
         {
             float x, y, z; int ox, oy, oz;
             images (sx, W, mx, ax, x, ox);
             images (sy, L, my, ay, y, oy);
             images (sz, H, mz, az, z, oz);
             const int order = ox + oy + oz;
             if (order == 0 || order > 3) continue;

             const float dx = x - lx, dy = y - ly, dz = z - lz;
             const float dist = std::sqrt (dx * dx + dy * dy + dz * dz);
             const float delayMs = (dist - direct) / c * 1000.0f;
             if (delayMs < 0.5f || delayMs > 260.0f) continue;

             float g = (direct / dist) * std::pow (beta, (float) order);
             // listener faces the altar (-y); lateral offset is x
             const float horiz = std::sqrt (dx * dx + dy * dy) + 1.0e-6f;
             const float sinAz = juce::jlimit (-1.0f, 1.0f, dx / horiz);
             taps.push_back ({ delayMs,
                               g * std::sqrt (0.5f * (1.0f - sinAz)),
                               g * std::sqrt (0.5f * (1.0f + sinAz)),
                               g });
         }

    std::sort (taps.begin(), taps.end(), [] (const ERTap& a, const ERTap& b) { return a.delayMs < b.delayMs; });

    // Normalise energy so the Early level knob behaves the same in every space
    float e = 0.0f;
    for (auto& t : taps) e += t.gainL * t.gainL + t.gainR * t.gainR;
    const float norm = e > 0.0f ? 1.0f / std::sqrt (0.5f * e) : 1.0f;
    for (auto& t : taps) { t.gainL *= norm * 0.7f; t.gainR *= norm * 0.7f; t.gain *= norm * 0.7f; }
    return taps;
}

//==============================================================================
//  First-order shelving filter (bilinear, monotonic magnitude between 1 and G)
//==============================================================================
struct Shelf1
{
    float b0 = 1, b1 = 0, a1 = 0, z = 0;

    void setLow (float fc, float G, float fs)
    {
        const float K = std::tan (kPi * juce::jlimit (10.0f, 0.45f * fs, fc) / fs);
        const float a0 = 1.0f + K;
        b0 = (1.0f + G * K) / a0;  b1 = (G * K - 1.0f) / a0;  a1 = (K - 1.0f) / a0;
    }
    void setHigh (float fc, float G, float fs)
    {
        const float K = std::tan (kPi * juce::jlimit (10.0f, 0.45f * fs, fc) / fs);
        const float a0 = 1.0f + K;
        b0 = (G + K) / a0;  b1 = (K - G) / a0;  a1 = (K - 1.0f) / a0;
    }
    inline float process (float x) noexcept
    {
        const float y = b0 * x + z;
        z = b1 * x - a1 * y;
        return y;
    }
    void reset() { z = 0; }
};

//==============================================================================
struct Allpass
{
    std::vector<float> buf; int len = 1, pos = 0;
    void prepare (int samples) { len = std::max (1, samples); buf.assign ((size_t) len, 0.0f); pos = 0; }
    inline float process (float x, float g) noexcept
    {
        const float d = buf[(size_t) pos];
        const float v = x + g * d;
        buf[(size_t) pos] = v;
        if (++pos >= len) pos = 0;
        return d - g * v;
    }
    void reset() { std::fill (buf.begin(), buf.end(), 0.0f); }
};

//==============================================================================
class ChurchReverb
{
public:
    static constexpr int N = 16;

    void prepare (double sampleRate, int maxBlock)
    {
        fs = (float) sampleRate;
        juce::ignoreUnused (maxBlock);

        // input line: pre-delay (250 ms) + longest early tap (~260 ms x 1.4)
        inSize = juce::nextPowerOfTwo ((int) (fs * 0.75f) + 8);
        inMask = inSize - 1;
        for (auto& b : inBuf) b.assign ((size_t) inSize, 0.0f);

        dlSize = juce::nextPowerOfTwo ((int) (fs * 0.22f) + 16);
        dlMask = dlSize - 1;
        for (auto& b : dl) b.assign ((size_t) dlSize, 0.0f);

        static constexpr float apMs[2][4] = { { 4.771f, 3.595f, 12.73f, 9.307f },
                                              { 4.533f, 3.811f, 12.17f, 9.851f } };
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < 4; ++i)
                diff[c][i].prepare ((int) (apMs[c][i] * 0.001f * fs));

        for (int i = 0; i < N; ++i)
        {
            const float rate = 0.21f + 0.071f * (float) i;          // 0.2 .. 1.3 Hz, all different
            const float w = 2.0f * kPi * rate / fs;
            rotC[i] = std::cos (w); rotS[i] = std::sin (w);
            const float ph = 2.0f * kPi * (float) i / (float) N * 2.618f;
            lfoC[i] = std::cos (ph); lfoS[i] = std::sin (ph);
        }

        for (auto& f : wetLo) { f.setType (juce::dsp::StateVariableTPTFilterType::highpass); }
        for (auto& f : wetHi) { f.setType (juce::dsp::StateVariableTPTFilterType::lowpass);  }
        juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) std::max (1, maxBlock), 1 };
        for (auto& f : wetLo) f.prepare (spec);
        for (auto& f : wetHi) f.prepare (spec);

        prepared = true;
        lastSpace = -1; lastSize = -1.0f;
        setParams (params, true);
        reset();
    }

    void reset()
    {
        for (auto& b : inBuf) std::fill (b.begin(), b.end(), 0.0f);
        for (auto& b : dl)    std::fill (b.begin(), b.end(), 0.0f);
        for (auto& c : diff) for (auto& a : c) a.reset();
        for (auto& s : lowSh) s.reset();
        for (auto& s : highSh) s.reset();
        for (auto& f : wetLo) f.reset();
        for (auto& f : wetHi) f.reset();
        erLpL = erLpR = 0.0f;
        inPos = dlPos = 0;
        for (int i = 0; i < N; ++i) curLen[i] = targetLen[i];
        curPre = targetPre;
        curEarly = targetEarly; curRev = targetRev; curWidth = targetWidth;
    }

    void setParams (const ReverbParams& p, bool force = false)
    {
        params = p;
        if (! prepared) return;

        const float scale = spaceScale (p.space) * sizeToScale (p.size);

        // 16 mutually incommensurate base delays (ms), spread 29..101 ms
        static constexpr float baseMs[N] = { 29.71f, 33.53f, 37.19f, 41.17f, 44.87f, 48.43f, 52.97f, 57.31f,
                                             61.21f, 65.69f, 70.33f, 75.11f, 80.27f, 86.17f, 93.11f, 100.9f };
        for (int i = 0; i < N; ++i)
        {
            targetLen[i] = baseMs[i] * 0.001f * fs * scale;
            if (force) curLen[i] = targetLen[i];
        }

        // 3-band decay per line
        // 1.05: compensates the slight extra loss of the interpolated, modulated delay reads
        const float rtMid  = std::max (0.1f, p.decay * 1.05f);
        const float rtLow  = std::max (0.1f, p.decay * 1.05f * p.lowRatio);
        const float rtHigh = std::max (0.05f, p.decay * 1.05f * p.highRatio);
        for (int i = 0; i < N; ++i)
        {
            const float d = targetLen[i];
            const float gM = std::pow (10.0f, -3.0f * d / (rtMid  * fs));
            const float gL = std::pow (10.0f, -3.0f * d / (rtLow  * fs));
            const float gH = std::pow (10.0f, -3.0f * d / (rtHigh * fs));
            gMid[i] = gM;
            lowSh[i].setLow  (p.lowFreq,  gL / gM, fs);
            highSh[i].setHigh (p.highFreq, gH / gM, fs);
        }

        apGain = 0.15f + 0.6f * juce::jlimit (0.0f, 1.0f, p.diffusion);
        modDepth = juce::jlimit (0.0f, 1.0f, p.modulation) * 0.0011f * fs;

        targetPre = juce::jlimit (0.0f, 250.0f, p.preDelayMs) * 0.001f * fs;
        if (force) curPre = targetPre;
        fdnOffset = 0.008f * fs * scale; // tail starts building just after the first reflections

        // keep the late level roughly constant as the decay gets longer
        lateComp = 0.42f / std::sqrt (std::max (0.6f, rtMid) / 2.0f + 0.5f);

        targetEarly = dbToGainOrOff (p.earlyDb);
        targetRev   = dbToGainOrOff (p.reverbDb);
        targetWidth = juce::jlimit (0.0f, 1.5f, p.width);

        for (auto& f : wetLo) f.setCutoffFrequency (juce::jlimit (20.0f, 0.45f * fs, p.loCut));
        for (auto& f : wetHi) f.setCutoffFrequency (juce::jlimit (200.0f, 0.45f * fs, p.hiCut));

        if (p.space != lastSpace || std::abs (p.size - lastSize) > 1.0e-4f)
        {
            lastSpace = p.space; lastSize = p.size;
            auto taps = computeEarlyTaps (p.space, p.size);
            erTaps.clear();
            for (auto& t : taps)
                erTaps.push_back ({ (int) std::lround (t.delayMs * 0.001f * fs), t.gainL, t.gainR });
        }
    }

    /** Renders the wet signal only. in/out may alias. */
    void process (const float* inL, const float* inR, float* outL, float* outR, int n) noexcept
    {
        const float lenSmooth = 1.0f - std::exp (-1.0f / (0.08f * fs));   // ~80 ms glide on size changes
        const float preSmooth = 1.0f - std::exp (-1.0f / (0.05f * fs));
        const float gainSmooth = 1.0f - std::exp (-1.0f / (0.02f * fs));
        const float erLpCoef = 1.0f - std::exp (-2.0f * kPi * 9000.0f / fs);

        // input injection / output pick-up sign patterns (orthogonal-ish, decorrelated L/R)
        static constexpr float inSgn[N]  = { 1,-1, 1, 1,-1, 1,-1,-1, 1, 1,-1, 1,-1,-1, 1,-1 };
        static constexpr float outL_[N]  = { 1, 0, 1, 0,-1, 0, 1, 0,-1, 0, 1, 0, 1, 0,-1, 0 };
        static constexpr float outR_[N]  = { 0, 1, 0,-1, 0, 1, 0, 1, 0,-1, 0, 1, 0,-1, 0, 1 };

        for (int s = 0; s < n; ++s)
        {
            const float xl = inL[s], xr = inR[s];
            inBuf[0][(size_t) inPos] = xl;
            inBuf[1][(size_t) inPos] = xr;

            curPre += (targetPre - curPre) * preSmooth;
            curEarly += (targetEarly - curEarly) * gainSmooth;
            curRev   += (targetRev   - curRev)   * gainSmooth;
            curWidth += (targetWidth - curWidth) * gainSmooth;

            // ---- early reflections -------------------------------------------------
            const int pre = (int) curPre;
            float erL = 0.0f, erR = 0.0f;
            for (const auto& t : erTaps)
            {
                const int idx = (inPos - pre - t.delay) & inMask;
                const float a = inBuf[0][(size_t) idx], b = inBuf[1][(size_t) idx];
                erL += t.gL * (0.75f * a + 0.25f * b);
                erR += t.gR * (0.75f * b + 0.25f * a);
            }
            erLpL += erLpCoef * (erL - erLpL);
            erLpR += erLpCoef * (erR - erLpR);

            // ---- feed the late field -----------------------------------------------
            const float fdnTap = curPre + fdnOffset;
            float tl = readLinear (inBuf[0], inMask, inPos, fdnTap);
            float tr = readLinear (inBuf[1], inMask, inPos, fdnTap);
            for (int i = 0; i < 4; ++i) { tl = diff[0][i].process (tl, apGain); tr = diff[1][i].process (tr, apGain); }

            // ---- FDN -------------------------------------------------------------
            float v[N];
            for (int i = 0; i < N; ++i)
            {
                // quadrature LFO
                const float c = lfoC[i] * rotC[i] - lfoS[i] * rotS[i];
                const float si = lfoS[i] * rotC[i] + lfoC[i] * rotS[i];
                lfoC[i] = c; lfoS[i] = si;

                curLen[i] += (targetLen[i] - curLen[i]) * lenSmooth;
                const float d = curLen[i] + modDepth * (1.0f + si) * (0.6f + 0.4f * (float) (i & 3) / 3.0f);
                float y = readHermite (dl[(size_t) i], dlMask, dlPos, d);
                y = gMid[i] * highSh[i].process (lowSh[i].process (y));
                v[i] = y;
            }

            float lateL = 0.0f, lateR = 0.0f;
            for (int i = 0; i < N; ++i) { lateL += v[i] * outL_[i]; lateR += v[i] * outR_[i]; }

            hadamard16 (v);
            for (int i = 0; i < N; ++i)
            {
                const float inj = ((i & 1) ? tr : tl) * inSgn[i] * 0.5f;
                dl[(size_t) i][(size_t) dlPos] = v[i] + inj;
            }

            // ---- mix early + late, width, wet EQ ----------------------------------
            float wl = curEarly * erLpL + curRev * lateComp * lateL;
            float wr = curEarly * erLpR + curRev * lateComp * lateR;
            const float mid = 0.5f * (wl + wr), side = 0.5f * (wl - wr) * curWidth;
            wl = mid + side; wr = mid - side;

            wl = wetHi[0].processSample (0, wetLo[0].processSample (0, wl));
            wr = wetHi[1].processSample (0, wetLo[1].processSample (0, wr));

            outL[s] = wl; outR[s] = wr;

            inPos = (inPos + 1) & inMask;
            dlPos = (dlPos + 1) & dlMask;
        }

        // keep LFO phasors on the unit circle
        for (int i = 0; i < N; ++i)
        {
            const float m = 1.0f / std::sqrt (lfoC[i] * lfoC[i] + lfoS[i] * lfoS[i]);
            lfoC[i] *= m; lfoS[i] *= m;
        }
    }

private:
    static inline float readLinear (const std::vector<float>& b, int mask, int pos, float delay) noexcept
    {
        const float rp = (float) pos - delay;
        const float fl = std::floor (rp);
        const float f = rp - fl;
        const int i0 = (int) fl & mask;
        const int i1 = (i0 + 1) & mask;
        return b[(size_t) i0] + f * (b[(size_t) i1] - b[(size_t) i0]);
    }

    static inline float readHermite (const std::vector<float>& b, int mask, int pos, float delay) noexcept
    {
        const float rp = (float) pos - delay;
        const float fl = std::floor (rp);
        const float t = rp - fl;
        const int i1 = (int) fl & mask;
        const float y0 = b[(size_t) ((i1 - 1) & mask)], y1 = b[(size_t) i1],
                    y2 = b[(size_t) ((i1 + 1) & mask)], y3 = b[(size_t) ((i1 + 2) & mask)];
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * t + c2) * t + c1) * t + y1;
    }

    static inline void hadamard16 (float* x) noexcept
    {
        for (int h = 1; h < N; h <<= 1)
            for (int i = 0; i < N; i += h << 1)
                for (int j = i; j < i + h; ++j)
                {
                    const float a = x[j], b = x[j + h];
                    x[j] = a + b; x[j + h] = a - b;
                }
        for (int i = 0; i < N; ++i) x[i] *= 0.25f; // 1/sqrt(16): orthonormal
    }

    struct Tap { int delay; float gL, gR; };

    ReverbParams params;
    bool prepared = false;
    float fs = 48000.0f;

    std::array<std::vector<float>, 2> inBuf; int inSize = 0, inMask = 0, inPos = 0;
    std::array<std::array<Allpass, 4>, 2> diff;
    std::array<std::vector<float>, N> dl; int dlSize = 0, dlMask = 0, dlPos = 0;

    std::array<float, N> targetLen {}, curLen {}, gMid {};
    std::array<Shelf1, N> lowSh, highSh;
    std::array<float, N> lfoC {}, lfoS {}, rotC {}, rotS {};

    std::vector<Tap> erTaps;
    int lastSpace = -1; float lastSize = -1.0f;
    float erLpL = 0, erLpR = 0;

    std::array<juce::dsp::StateVariableTPTFilter<float>, 2> wetLo, wetHi;

    float apGain = 0.6f, modDepth = 0.0f, fdnOffset = 0.0f, lateComp = 0.3f;
    float targetPre = 0, curPre = 0;
    float targetEarly = 1, curEarly = 1, targetRev = 1, curRev = 1, targetWidth = 1, curWidth = 1;
};

} // namespace sanctum
