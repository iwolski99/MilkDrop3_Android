// beat.cpp - onset detection (spectral flux) + tempo (autocorrelation) + phase-locked beat
// clock + downbeat estimation + drop detection.
#include "beat.h"
#include <math.h>
#include <string.h>
#include <mutex>
#include <vector>
#include <complex>
#include <atomic>
#include <algorithm>
#ifdef BEAT_DEBUG
#include <stdio.h>
#endif

namespace
{
    const int   kN = 1024;               // FFT size
    const int   kHop = 512;              // ~11.6 ms at 44.1 kHz
    const float kRate = 44100.0f;
    const float kFrameRate = kRate / kHop; // onset frames per second (~86)
    const int   kHist = 600;             // ~7 s of onset history for tempo

    std::mutex g_mx;
    Beat::Info g_info;
    std::atomic<bool> g_resetReq{false};

    // analysis state (audio thread only)
    float g_in[kN];
    int   g_fill = 0;
    float g_win[kN];
    float g_prevMag[kN / 2];
    std::complex<float> g_tw[kN / 2];
    int   g_rev[kN];
    bool  g_init = false;

    float g_hist[kHist];       // onset novelty history (ring)
    int   g_histPos = 0;
    long long g_frame = 0;     // onset frame counter

    float g_avgFlux = 0.01f, g_avgKick = 0.01f, g_avgSnare = 0.01f, g_avgHat = 0.01f;
    float g_kickEnv = 0, g_snareEnv = 0, g_hatEnv = 0;
    float g_prevKick = 0, g_prevSnare = 0;
    long long g_lastKick = -100, g_lastSnare = -100, g_lastOnset = -100;

    float g_period = 0;        // beat period in onset frames (0 = unknown)
    float g_conf = 0;
    double g_nextBeat = -1;    // onset-frame index of the next predicted beat
    int   g_beatIdx = 0;       // running beat counter
    float g_slotKick[4] = { 0, 0, 0, 0 };
    float g_slotSnare[4] = { 0, 0, 0, 0 };
    long long g_lastBeatFrame = 0;
    int   g_lastSlot = 0;
    int   g_downSlot = 0;
    int   g_stableCount = 0;
    float g_candidate = 0;

    float g_eShort = 0, g_eLong = 0, g_eMinQuiet = 1e9f;
    int   g_quietFrames = 0;
    long long g_lastDrop = -100000;
    long long g_songStart = 0;

    void InitTables()
    {
        for (int i = 0; i < kN; i++) g_win[i] = 0.5f - 0.5f * cosf(2.0f * 3.14159265f * i / (kN - 1));
        for (int i = 0; i < kN / 2; i++) g_tw[i] = std::polar(1.0f, -2.0f * 3.14159265f * i / kN);
        int bits = 0; while ((1 << bits) < kN) bits++;
        for (int i = 0; i < kN; i++)
        {
            int r = 0;
            for (int b = 0; b < bits; b++) if (i & (1 << b)) r |= 1 << (bits - 1 - b);
            g_rev[i] = r;
        }
        g_init = true;
    }

    void FFT(std::complex<float>* a)
    {
        for (int i = 0; i < kN; i++) if (i < g_rev[i]) std::swap(a[i], a[g_rev[i]]);
        for (int len = 2; len <= kN; len <<= 1)
        {
            int step = kN / len;
            for (int i = 0; i < kN; i += len)
                for (int j = 0; j < len / 2; j++)
                {
                    std::complex<float> u = a[i + j], v = a[i + j + len / 2] * g_tw[j * step];
                    a[i + j] = u + v;
                    a[i + j + len / 2] = u - v;
                }
        }
    }

    float HistAt(int back) // back = 0 is newest
    {
        int i = g_histPos - 1 - back;
        while (i < 0) i += kHist;
        return g_hist[i % kHist];
    }

    void EstimateTempo()
    {
        // autocorrelation of the onset envelope over lags for 70..180 BPM,
        // reinforced by double/half lags, weighted toward ~120 BPM.
        const int n = kHist - 200;
        float mean = 0;
        for (int i = 0; i < kHist; i++) mean += g_hist[i];
        mean /= kHist;
        int lagMin = (int)(kFrameRate * 60.0f / 180.0f), lagMax = (int)(kFrameRate * 60.0f / 70.0f);
        static float acf[256];
        float best = 0, sum = 0; int bestLag = 0; int count = 0;
        for (int lag = lagMin / 2; lag <= lagMax * 2 && lag < 256; lag++)
        {
            float s = 0;
            for (int i = 0; i < n; i++) s += (HistAt(i) - mean) * (HistAt(i + lag) - mean);
            acf[lag] = s;
        }
        for (int lag = lagMin; lag <= lagMax; lag++)
        {
            float s = acf[lag] + 0.5f * (2 * lag < 256 ? acf[2 * lag] : 0) + 0.25f * acf[lag / 2];
            float bpm = kFrameRate * 60.0f / lag;
            float w = expf(-0.5f * powf(log2f(bpm / 120.0f) / 0.9f, 2.0f));
            s *= w;
            sum += fabsf(s); count++;
            if (s > best) { best = s; bestLag = lag; }
        }
        if (bestLag == 0 || best <= 0) { g_conf *= 0.9f; return; }
        // parabolic refinement
        float y0 = acf[bestLag - 1], y1 = acf[bestLag], y2 = acf[bestLag + 1];
        float d = (y0 - 2 * y1 + y2);
        float frac = (fabsf(d) > 1e-9f) ? 0.5f * (y0 - y2) / d : 0.0f;
        if (frac < -0.5f) frac = -0.5f; if (frac > 0.5f) frac = 0.5f;
        float period = bestLag + frac;
        float conf = (count > 0 && sum > 0) ? best / (sum / count) : 0;
        conf = (conf - 1.0f) / 3.0f;
        conf = conf < 0 ? 0 : (conf > 1 ? 1 : conf);

        // hysteresis: only switch tempo when the new one is stable
        if (g_period <= 0) { g_period = period; g_stableCount = 0; }
        else if (fabsf(period - g_period) / g_period < 0.04f) { g_period = g_period * 0.8f + period * 0.2f; g_stableCount = 0; }
        else
        {
            if (fabsf(period - g_candidate) / period < 0.04f) g_stableCount++;
            else { g_candidate = period; g_stableCount = 1; }
            if (g_stableCount >= 3) { g_period = period; g_stableCount = 0; }
        }
        g_conf = g_conf * 0.7f + conf * 0.3f;
    }

    void OnOnsetFrame(float flux, float kick, float snare, float hat, float lowEnergy, float energy)
    {
        long long f = g_frame++;
        g_hist[g_histPos] = flux;
        g_histPos = (g_histPos + 1) % kHist;

        // normalized band activity
        g_avgFlux  = g_avgFlux * 0.995f + flux * 0.005f;
        g_avgKick  = g_avgKick * 0.995f + kick * 0.005f;
        g_avgSnare = g_avgSnare * 0.995f + snare * 0.005f;
        g_avgHat   = g_avgHat * 0.995f + hat * 0.005f;
        float nk = kick / (g_avgKick + 1e-4f), ns = snare / (g_avgSnare + 1e-4f), nh = hat / (g_avgHat + 1e-4f);
        g_kickEnv = (nk > g_kickEnv) ? nk : g_kickEnv * 0.88f;
        g_snareEnv = (ns > g_snareEnv) ? ns : g_snareEnv * 0.85f;
        g_hatEnv = (nh > g_hatEnv) ? nh : g_hatEnv * 0.8f;

        bool kickHit = false, snareHit = false;
        if (nk > 2.2f && nk > g_prevKick && f - g_lastKick > (long long)(kFrameRate * 0.18f)) { kickHit = true; g_lastKick = f; }
        if (ns > 2.4f && ns > g_prevSnare && f - g_lastSnare > (long long)(kFrameRate * 0.12f)) { snareHit = true; g_lastSnare = f; }
        g_prevKick = nk; g_prevSnare = ns;
        if (kickHit && g_period > 0)
        {
            float ph = (float)(f - g_lastBeatFrame) / g_period;      // 0 = at the last beat
            int slot = (ph < 0.5f) ? g_lastSlot : ((g_lastSlot + 1) & 3);
            g_slotKick[slot] += nk;
        }
        if (snareHit && g_period > 0)
        {
            float ph = (float)(f - g_lastBeatFrame) / g_period;
            int slot = (ph < 0.5f) ? g_lastSlot : ((g_lastSlot + 1) & 3);
            g_slotSnare[slot] += ns;
        }

        // tempo every ~0.5 s once we have history
        if (f > kHist && (f % 43) == 0) EstimateTempo();

        // beat clock: phase-locked to onsets near the prediction
        bool beat = false;
        float fnorm = flux / (g_avgFlux + 1e-4f);
        bool onset = fnorm > 1.8f && f - g_lastOnset > 6;
        if (onset) g_lastOnset = f;
        if (g_period > 0 && g_conf > 0.05f)
        {
            if (g_nextBeat < 0) { if (onset) g_nextBeat = (double)f; }
            else
            {
                if (onset)
                {
                    double err = (double)f - g_nextBeat;            // >0: onset after prediction
                    double nearest = err - g_period * floor(err / g_period + 0.5);
                    if (fabs(nearest) < g_period * 0.22) g_nextBeat += nearest * 0.2;
                }
                if ((double)f >= g_nextBeat)
                {
                    beat = true;
                    g_nextBeat += g_period;
                    if ((double)f >= g_nextBeat) g_nextBeat = (double)f + g_period; // fell behind (after a seek)
                }
            }
        }
        else g_nextBeat = -1;

        int beatInBar = -1;
        bool bar = false;
        if (beat)
        {
            int slot = g_beatIdx & 3;
            for (int i = 0; i < 4; i++) { g_slotKick[i] *= 0.97f; g_slotSnare[i] *= 0.97f; }
            g_lastBeatFrame = f;
            g_lastSlot = slot;
            // downbeat = strong kick and no snare (snares usually land on 2 and 4)
            float score[4], top = -1e9f; int best = 0;
            for (int i = 0; i < 4; i++)
            {
                score[i] = g_slotKick[i] - 0.8f * g_slotSnare[i];
                if (score[i] > top) { top = score[i]; best = i; }
            }
            float margin = 0.15f * (fabsf(score[g_downSlot]) + 1.0f);
            if (best != g_downSlot && score[best] > score[g_downSlot] + margin) g_downSlot = best;
            beatInBar = (slot - g_downSlot + 4) & 3;
            if (beatInBar == 0) bar = true;
            g_beatIdx++;
        }

        // drops: low-end energy jumps well above its recent average after a quieter part
        float as = expf(-1.0f / (kFrameRate * 0.35f)), al = expf(-1.0f / (kFrameRate * 8.0f));
        g_eShort = g_eShort * as + lowEnergy * (1 - as);
        g_eLong = g_eLong * al + lowEnergy * (1 - al);
        if (f - g_songStart < (long long)(kFrameRate * 4.0f)) g_eLong = (std::max)(g_eLong, g_eShort);  // warm-up
        bool quiet = g_eShort < g_eLong * 0.55f;
#ifdef BEAT_DEBUG
        if (f % 86 == 0) printf("  t=%.1f low=%.3f short=%.3f long=%.3f quietFrames=%d\n", f / kFrameRate, lowEnergy, g_eShort, g_eLong, g_quietFrames);
#endif
        if (quiet) { g_quietFrames++; if (g_eShort < g_eMinQuiet) g_eMinQuiet = g_eShort; }
        bool armed = g_quietFrames > (int)(kFrameRate * 1.5f);
        bool drop = false;
        if (f - g_lastDrop > (long long)(kFrameRate * 14.0f) && f - g_songStart > (long long)(kFrameRate * 8.0f))
        {
            if ((armed && g_eShort > g_eLong * 1.4f && g_eShort > g_eMinQuiet * 2.5f) ||
                (g_eShort > g_eLong * 2.3f && g_eLong > 1e-4f))
            {
                drop = true; g_lastDrop = f;
            }
        }
        if (!quiet && g_eShort > g_eLong * 0.9f) { g_quietFrames = 0; g_eMinQuiet = 1e9f; }

        std::lock_guard<std::mutex> lk(g_mx);
        g_info.bpm = (g_period > 0 && g_conf > 0.05f) ? 60.0f * kFrameRate / g_period : 0.0f;
        g_info.confidence = g_conf;
        g_info.beatPeriod = g_period > 0 ? g_period / kFrameRate : 0.5f;
        g_info.timeToNextBeat = (g_nextBeat >= 0) ? (float)((g_nextBeat - f) / kFrameRate) : 0.0f;
        if (beat) { g_info.beatSeq++; g_info.beatInBar = beatInBar; }
        if (bar) g_info.barSeq++;
        if (kickHit) g_info.kickSeq++;
        if (snareHit) g_info.snareSeq++;
        if (drop) g_info.dropSeq++;
        g_info.kick = g_kickEnv; g_info.snare = g_snareEnv; g_info.hat = g_hatEnv;
        g_info.energy = energy;
        g_info.breakdown = armed;
    }
}

namespace Beat
{
    void Reset() { g_resetReq = true; }   // applied on the audio thread

    void Process(const float* stereo, unsigned frames)
    {
        if (!g_init) InitTables();
        if (g_resetReq.exchange(false))
        {
            // keep the tempo (songs in a mix are often similar) but resync the phase
            g_nextBeat = -1;
            g_fill = 0;
            g_quietFrames = 0; g_eMinQuiet = 1e9f;
            g_songStart = g_frame;  // no 'drop' right at the start of a song
        }
        for (unsigned i = 0; i < frames; i++)
        {
            g_in[g_fill++] = 0.5f * (stereo[i * 2] + stereo[i * 2 + 1]);
            if (g_fill < kN) continue;

            static std::complex<float> buf[kN];
            for (int k = 0; k < kN; k++) buf[k] = std::complex<float>(g_in[k] * g_win[k], 0.0f);
            FFT(buf);

            float flux = 0, kick = 0, snare = 0, hat = 0, low = 0, all = 0;
            for (int k = 1; k < kN / 2; k++)
            {
                float mag = std::abs(buf[k]);
                float m = logf(1.0f + 60.0f * mag);
                float d = m - g_prevMag[k];
                g_prevMag[k] = m;
                float pos = d > 0 ? d : 0;
                flux += pos;
                if (k <= 3) { kick += pos; low += mag * mag; }        // ~40-130 Hz
                else if (k >= 35 && k <= 140) snare += pos;    // ~1.5-6 kHz
                else if (k > 140 && k <= 370) hat += pos;      // ~6-16 kHz
                all += m;
            }
            float energy = all / (kN / 2) / 4.0f;
            OnOnsetFrame(flux, kick, snare, hat, low, energy > 1 ? 1 : energy);

            memmove(g_in, g_in + kHop, sizeof(float) * (kN - kHop));
            g_fill = kN - kHop;
        }
    }

    Info Get()
    {
        std::lock_guard<std::mutex> lk(g_mx);
        return g_info;
    }
}
