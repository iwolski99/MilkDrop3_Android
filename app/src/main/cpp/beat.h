// beat.h - real-time beat / bar / drop tracker. Runs on the audio thread on the exact
// samples being played; the render thread reads a snapshot.
#pragma once

namespace Beat
{
    struct Info
    {
        float    bpm = 0;            // 0 = no stable tempo yet
        float    confidence = 0;     // 0..1
        int      beatInBar = 0;      // 0..3 (0 = downbeat)
        float    timeToNextBeat = 0; // seconds
        float    beatPeriod = 0.5f;  // seconds
        unsigned beatSeq = 0;        // increments on every beat
        unsigned barSeq = 0;         // increments on every downbeat
        unsigned kickSeq = 0;        // kick drum hits
        unsigned snareSeq = 0;       // snare / clap hits
        unsigned dropSeq = 0;        // big energy rise after a quieter section
        float    kick = 0, snare = 0, hat = 0;  // current band activity 0..~2
        float    energy = 0;         // short-term loudness 0..1
        bool     breakdown = false;  // in a quiet section (a drop may follow)
    };

    void Reset();                                   // call on track change / seek
    void Process(const float* stereo, unsigned frames); // audio thread, 44.1 kHz interleaved
    Info Get();                                     // any thread
}
