// engine.h - the picture: MilkDrop presets (projectM) + the effect chain from the PC version.
// Platform neutral (OpenGL ES 3). Everything except PushAudio/SetParam/requests runs on the GL thread.
#pragma once
#include <string>
#include <vector>

namespace Engine
{
    bool LoadPresetPack(const unsigned char* data, size_t size);   // before Init
    void SetMask(const std::vector<unsigned char>& allowed);       // 1 = may come up automatically
    int  PresetCount();
    std::string PresetName(int i);

    void ContextCreated();                 // new GL context: old objects are gone
    void Resize(int w, int h);
    void Frame(double now, long long playedFrames, unsigned defaultFbo);   // playedFrames < 0: use everything that arrived

    // audio (any thread)
    void AudioStart(int sampleRate);       // new stream, track or seek
    void AudioPush(const float* stereo, int frames);
    void AudioActive(bool playing);

    // control (any thread)
    void SetParam(const std::string& key, float v);
    void Next(); void Prev(); void Show(int preset);

    struct Status { int preset; float bpm; float fps; int w, h; float avg; int mirror, look; int drops; std::string error; };
    Status GetStatus();
    void Shutdown();
}
