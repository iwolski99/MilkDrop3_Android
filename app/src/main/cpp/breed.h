// breed.h - crosses two MilkDrop presets into a new one, and learns which results you like.
#pragma once
#include <string>
#include <vector>
#include <random>

namespace Breed
{
    struct Block { std::vector<std::pair<std::string, std::string>> params; std::vector<std::string> init, frame, point; bool enabled() const; };
    struct Genome
    {
        std::string name;
        int ver = 100, psWarp = 0, psComp = 0;
        std::vector<std::pair<std::string, std::string>> params;
        std::vector<std::string> init, frame, pixel, warp, comp;
        Block wave[4], shape[4];
        std::string Get(const std::string& key, const std::string& def) const;
        double Num(const std::string& key, double def) const;
        void Set(const std::string& key, const std::string& val);
    };

    bool Parse(const std::string& text, Genome& g);
    std::string Write(const Genome& g);

    // mutation 0..1. 'blended' reports whether the two parents' equations were really merged.
    Genome Cross(const Genome& a, const Genome& b, float mutation, std::mt19937& rng, bool* blended = nullptr);

    const int kFeatures = 20;
    void Features(const Genome& g, float* f);

    struct Taste                       // small online model: predicts how likely you are to keep a preset
    {
        float w[kFeatures] = { 0 }, bias = 0;
        int seen = 0;
        float Score(const float* f) const;
        void Learn(const float* f, bool liked);
    };
}
