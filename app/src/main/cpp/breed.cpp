// breed.cpp
#include "breed.h"
#include <set>
#include <map>
#include <algorithm>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

namespace
{
    typedef std::vector<std::string> Lines;
    std::string Lower(std::string s) { for (char& c : s) c = (char)tolower((unsigned char)c); return s; }
    std::string F(double v) { char b[48]; snprintf(b, sizeof(b), "%.5f", v); return b; }

    bool Starts(const std::string& s, const char* p) { return s.compare(0, strlen(p), p) == 0; }
    bool Digits(const std::string& s) { if (s.empty()) return false; for (char c : s) if (!isdigit((unsigned char)c)) return false; return true; }

    // names that mean something to MilkDrop; anything else is the preset author's own variable
    const std::set<std::string>& Builtins()
    {
        static std::set<std::string> b;
        if (b.empty())
        {
            const char* n = "a a2 additive ang aspectx aspecty b b2 bass bass_att blur1_edge_darken blur1_max blur1_min blur2_max blur2_min blur3_max blur3_min "
                "border_a border_b border_g border_r brighten cx cy darken darken_center decay dx dy echo_alpha echo_orient echo_zoom fps frame g g2 gamma "
                "ib_a ib_b ib_g ib_r ib_size instance invert meshx meshy mid mid_att monitor mv_a mv_b mv_dx mv_dy mv_g mv_l mv_r mv_x mv_y num_inst "
                "ob_a ob_b ob_g ob_r ob_size pixelsx pixelsy progress r r2 rad rot sample samples sides solarize sx sy tex_ang tex_zoom textured thick time "
                "treb treb_att value1 value2 warp wave_a wave_additive wave_b wave_brighten wave_g wave_mode wave_mystery wave_r wave_thick wave_usedots "
                "wave_x wave_y wrap x y zoom zoomexp vol vol_att megabuf gmegabuf";
            std::string cur; for (const char* p = n;; p++) { if (*p == ' ' || !*p) { b.insert(cur); cur.clear(); if (!*p) break; } else cur += *p; }
            for (int i = 0; i < 100; i++) { char t[8]; snprintf(t, 8, "reg%02d", i); b.insert(t); }
        }
        return b;
    }
    int QIndex(const std::string& id) { if (id.size() >= 2 && id.size() <= 3 && id[0] == 'q' && Digits(id.substr(1))) { int n = atoi(id.c_str() + 1); if (n >= 1 && n <= 32) return n; } return 0; }

    // calls fn(identifier, isFunctionCall) for each identifier and replaces it with the result
    template <class Fn> std::string MapIds(const std::string& s, Fn fn)
    {
        std::string o; size_t i = 0;
        while (i < s.size())
        {
            unsigned char c = s[i];
            if (c == '/' && i + 1 < s.size() && s[i + 1] == '/') { o += s.substr(i); break; }
            if (isalpha(c) || c == '_')
            {
                size_t j = i; while (j < s.size() && (isalnum((unsigned char)s[j]) || s[j] == '_')) j++;
                size_t k = j; while (k < s.size() && isspace((unsigned char)s[k])) k++;
                bool member = i > 0 && s[i - 1] == '.';
                std::string id = s.substr(i, j - i);
                o += member ? id : fn(id, k < s.size() && s[k] == '(');
                i = j;
            }
            else if (isdigit(c)) { size_t j = i; while (j < s.size() && (isalnum((unsigned char)s[j]) || s[j] == '.')) j++; o += s.substr(i, j - i); i = j; }
            else o += s[i++];
        }
        return o;
    }

    void CollectQ(const Lines& l, std::set<int>& q, bool& packed)
    {
        for (auto& s : l) MapIds(s, [&](const std::string& id, bool) {
            std::string lo = Lower(id);
            if (int n = QIndex(lo)) q.insert(n);
            if (lo.size() == 3 && lo[0] == '_' && lo[1] == 'q' && lo[2] >= 'a' && lo[2] <= 'h') packed = true;
            return id; });
    }

    Lines RemapQ(const Lines& l, const std::map<int, int>& m)
    {
        Lines o; for (auto& s : l) o.push_back(MapIds(s, [&](const std::string& id, bool) {
            int n = QIndex(Lower(id)); auto it = m.find(n);
            return (n && it != m.end()) ? "q" + std::to_string(it->second) : id; }));
        return o;
    }
    Lines RenameVars(const Lines& l)      // father's private variables get their own names
    {
        Lines o; for (auto& s : l) o.push_back(MapIds(s, [&](const std::string& id, bool call) {
            std::string lo = Lower(id);
            return (call || QIndex(lo) || Builtins().count(lo)) ? id : "zb_" + id; }));
        return o;
    }

    size_t Size(const Lines& l) { size_t n = 0; for (auto& s : l) n += s.size() + 1; return n; }
    bool Blank(const Lines& l) { for (auto& s : l) for (char c : s) if (!isspace((unsigned char)c) && c != ';') return false; return true; }
    void Close(Lines& l) { if (!Blank(l)) l.push_back(";"); }      // presets may end without a semicolon
    void Append(Lines& a, const Lines& b) { a.insert(a.end(), b.begin(), b.end()); }

    double Rnd(std::mt19937& r) { return (r() & 0xFFFFFF) / (double)0x1000000; }
    double Gauss(std::mt19937& r) { double s = 0; for (int i = 0; i < 6; i++) s += Rnd(r); return (s - 3) / 0.7071; }

    struct Out { const char* var; const char* key; double def; };
    // continuous motion / colour outputs whose results are averaged between the parents
    const Out kMix[] = { { "zoom", "zoom", 1 }, { "zoomexp", "fZoomExponent", 1 }, { "rot", "rot", 0 }, { "warp", "warp", 1 }, { "cx", "cx", .5 }, { "cy", "cy", .5 },
        { "dx", "dx", 0 }, { "dy", "dy", 0 }, { "sx", "sx", 1 }, { "sy", "sy", 1 }, { "wave_r", "wave_r", 1 }, { "wave_g", "wave_g", 1 }, { "wave_b", "wave_b", 1 },
        { "wave_x", "wave_x", .5 }, { "wave_y", "wave_y", .5 }, { "wave_a", "fWaveAlpha", .8 }, { "wave_mystery", "fWaveParam", 0 }, { "decay", "fDecay", .98 },
        { "ob_size", "ob_size", .01 }, { "ob_r", "ob_r", 0 }, { "ob_g", "ob_g", 0 }, { "ob_b", "ob_b", 0 }, { "ob_a", "ob_a", 0 },
        { "ib_size", "ib_size", .01 }, { "ib_r", "ib_r", .25 }, { "ib_g", "ib_g", .25 }, { "ib_b", "ib_b", .25 }, { "ib_a", "ib_a", 0 } };
    const int kMixN = sizeof(kMix) / sizeof(kMix[0]);
    const int kPixN = 10;       // the first ten also exist per pixel

    bool Uses(const Lines& l, const char* var)
    {
        bool f = false; std::string v = var;
        for (auto& s : l) MapIds(s, [&](const std::string& id, bool) { if (Lower(id) == v) f = true; return id; });
        return f;
    }

    void MutateNumbers(Lines& l, float amount, std::mt19937& r)     // nudges a few decimal constants
    {
        for (auto& s : l)
        {
            if (Rnd(r) > amount * 0.35 || s.find("megabuf") != std::string::npos) continue;
            std::vector<std::pair<size_t, size_t>> hits;
            for (size_t i = 0; i < s.size();)
            {
                if (s[i] == '/' && i + 1 < s.size() && s[i + 1] == '/') break;
                bool startOk = i == 0 || !(isalnum((unsigned char)s[i - 1]) || s[i - 1] == '_' || s[i - 1] == '.');
                if (startOk && (isdigit((unsigned char)s[i]) || s[i] == '.'))
                {
                    size_t j = i; bool dot = false; while (j < s.size() && (isdigit((unsigned char)s[j]) || s[j] == '.')) { dot |= s[j] == '.'; j++; }
                    bool endOk = j >= s.size() || !(isalnum((unsigned char)s[j]) || s[j] == '_');
                    if (dot && endOk && j - i > 1) hits.push_back({ i, j - i });
                    i = j;
                }
                else i++;
            }
            if (hits.empty()) continue;
            auto h = hits[r() % hits.size()];
            double v = atof(s.substr(h.first, h.second).c_str()) * exp(Gauss(r) * 0.28 * amount);
            s = s.substr(0, h.first) + F(v) + s.substr(h.first + h.second);
        }
    }

    void MutateParams(Breed::Genome& g, float m, std::mt19937& r)
    {
        auto nudge = [&](const char* k, double def, double sd, double lo, double hi) {
            if (Rnd(r) < 0.55) g.Set(k, F((std::min)(hi, (std::max)(lo, g.Num(k, def) + Gauss(r) * sd * m)))); };
        nudge("zoom", 1, 0.015, 0.9, 1.12); nudge("rot", 0, 0.03, -0.5, 0.5); nudge("warp", 1, 0.35, 0, 4);
        nudge("fWarpScale", 1, 0.5, 0.05, 8); nudge("cx", .5, 0.06, 0, 1); nudge("cy", .5, 0.06, 0, 1);
        nudge("wave_r", 1, 0.3, 0, 1); nudge("wave_g", 1, 0.3, 0, 1); nudge("wave_b", 1, 0.3, 0, 1);
        nudge("fWaveScale", 1, 0.3, 0.05, 6); nudge("fWaveParam", 0, 0.25, -1, 1);
        if (Rnd(r) < 0.15 * m) g.Set("nWaveMode", std::to_string(r() % 8));
    }
}

namespace Breed
{
    bool Block::enabled() const { for (auto& p : params) if (p.first == "enabled") return atoi(p.second.c_str()) != 0; return false; }

    std::string Genome::Get(const std::string& k, const std::string& d) const { for (auto& p : params) if (p.first == k) return p.second; return d; }
    double Genome::Num(const std::string& k, double d) const { std::string s = Get(k, ""); return s.empty() ? d : atof(s.c_str()); }
    void Genome::Set(const std::string& k, const std::string& v) { for (auto& p : params) if (p.first == k) { p.second = v; return; } params.push_back({ k, v }); }

    bool Parse(const std::string& text, Genome& g)
    {
        std::map<std::string, std::string> kv; std::vector<std::string> order;
        size_t i = 0;
        while (i < text.size())
        {
            size_t e = text.find('\n', i); if (e == std::string::npos) e = text.size();
            std::string l = text.substr(i, e - i); i = e + 1;
            while (!l.empty() && (l.back() == '\r' || l.back() == 0)) l.pop_back();
            size_t q = l.find('='); if (q == std::string::npos || q == 0 || l[0] == '[') continue;
            std::string k = l.substr(0, q);
            if (kv.count(k)) continue;
            kv[k] = l.substr(q + 1); order.push_back(k);
        }
        if (order.size() < 10) return false;
        auto code = [&](const std::string& pre, Lines& out) { for (int n = 1;; n++) { auto it = kv.find(pre + std::to_string(n)); if (it == kv.end()) break; out.push_back(it->second); } };
        g.ver = kv.count("MILKDROP_PRESET_VERSION") ? atoi(kv["MILKDROP_PRESET_VERSION"].c_str()) : 100;
        auto num = [&](const char* k, int d) { return kv.count(k) ? atoi(kv[k].c_str()) : d; };
        if (g.ver < 200) g.psWarp = g.psComp = 0;
        else if (g.ver == 200) g.psWarp = g.psComp = num("PSVERSION", 2);
        else { g.psWarp = num("PSVERSION_WARP", 2); g.psComp = num("PSVERSION_COMP", 2); }
        code("per_frame_init_", g.init); code("per_frame_", g.frame); code("per_pixel_", g.pixel); code("warp_", g.warp); code("comp_", g.comp);
        for (int n = 0; n < 4; n++)
        {
            std::string w = "wave_" + std::to_string(n) + "_", s = "shape_" + std::to_string(n) + "_";
            code(w + "init", g.wave[n].init); code(w + "per_frame", g.wave[n].frame); code(w + "per_point", g.wave[n].point);
            code(s + "init", g.shape[n].init); code(s + "per_frame", g.shape[n].frame);
        }
        for (auto& k : order)
        {
            if (Starts(k, "MILKDROP_") || Starts(k, "PSVERSION") || Starts(k, "per_frame") || Starts(k, "per_pixel_")) continue;
            if ((Starts(k, "warp_") || Starts(k, "comp_")) && Digits(k.substr(5))) continue;
            if (Starts(k, "wavecode_") && k.size() > 11) { int n = k[9] - '0'; if (n >= 0 && n < 4 && k[10] == '_') g.wave[n].params.push_back({ k.substr(11), kv[k] }); continue; }
            if (Starts(k, "shapecode_") && k.size() > 12) { int n = k[10] - '0'; if (n >= 0 && n < 4 && k[11] == '_') g.shape[n].params.push_back({ k.substr(12), kv[k] }); continue; }
            if ((Starts(k, "wave_") && k.size() > 6 && isdigit((unsigned char)k[5]) && k[6] == '_') || (Starts(k, "shape_") && k.size() > 7 && isdigit((unsigned char)k[6]))) continue;
            g.params.push_back({ k, kv[k] });
        }
        return true;
    }

    std::string Write(const Genome& g)
    {
        std::string o = "MILKDROP_PRESET_VERSION=201\r\nPSVERSION=" + std::to_string((std::max)(g.psWarp, g.psComp)) + "\r\nPSVERSION_WARP=" + std::to_string(g.psWarp)
            + "\r\nPSVERSION_COMP=" + std::to_string(g.psComp) + "\r\n[preset00]\r\n";
        auto line = [&](const std::string& k, const std::string& v) { o += k + "=" + v + "\r\n"; };
        auto code = [&](const std::string& pre, const Lines& l) { for (size_t i = 0; i < l.size(); i++) line(pre + std::to_string(i + 1), l[i]); };
        for (auto& p : g.params) line(p.first, p.second);
        for (int n = 0; n < 4; n++)
        {
            std::string N = std::to_string(n);
            for (auto& p : g.wave[n].params) line("wavecode_" + N + "_" + p.first, p.second);
            code("wave_" + N + "_init", g.wave[n].init); code("wave_" + N + "_per_frame", g.wave[n].frame); code("wave_" + N + "_per_point", g.wave[n].point);
        }
        for (int n = 0; n < 4; n++)
        {
            std::string N = std::to_string(n);
            for (auto& p : g.shape[n].params) line("shapecode_" + N + "_" + p.first, p.second);
            code("shape_" + N + "_init", g.shape[n].init); code("shape_" + N + "_per_frame", g.shape[n].frame);
        }
        code("per_frame_init_", g.init); code("per_frame_", g.frame); code("per_pixel_", g.pixel); code("warp_", g.warp); code("comp_", g.comp);
        return o;
    }

    Genome Cross(const Genome& a, const Genome& bIn, float mut, std::mt19937& r, bool* blended)
    {
        Genome b = bIn, c = a;
        if (blended) *blended = false;

        // The q variables carry values from the equations to the shaders, so each parent needs its own set.
        std::set<int> qa, qb; bool pa = false, pb = false;
        auto all = [](const Genome& g, std::set<int>& q, bool& p) {
            for (auto* l : { &g.init, &g.frame, &g.pixel, &g.warp, &g.comp }) CollectQ(*l, q, p);
            for (int i = 0; i < 4; i++) for (auto* l : { &g.wave[i].init, &g.wave[i].frame, &g.wave[i].point, &g.shape[i].init, &g.shape[i].frame }) CollectQ(*l, q, p); };
        all(a, qa, pa); all(b, qb, pb);
        std::map<int, int> qm; bool fits = !pa && !pb && qa.size() + qb.size() <= 32;
        if (fits) { int free = 1; for (int q : qb) { while (qa.count(free)) free++; qm[q] = free++; } }

        Lines bi, bf, bp;
        if (fits)
        {
            bi = RenameVars(RemapQ(b.init, qm)); bf = RenameVars(RemapQ(b.frame, qm)); bp = RenameVars(RemapQ(b.pixel, qm));
            b.warp = RemapQ(b.warp, qm); b.comp = RemapQ(b.comp, qm);
            for (int i = 0; i < 4; i++) { for (auto* l : { &b.wave[i].init, &b.wave[i].frame, &b.wave[i].point, &b.shape[i].init, &b.shape[i].frame }) *l = RemapQ(*l, qm); }
            fits = Size(a.frame) + Size(bf) < 27000 && Size(a.pixel) + Size(bp) < 29000 && Size(a.init) + Size(bi) < 30000;
        }

        double k = 0.3 + 0.4 * Rnd(r), wob = 0.10 + 0.25 * Rnd(r), sp = 0.05 + 0.25 * Rnd(r), ph = Rnd(r) * 6.28;
        if (fits)
        {
            // --- once per frame: run mother, remember, reset, run father, then mix the two answers
            Lines f = a.frame; Close(f);
            std::string save, reset, mix;
            std::vector<int> used;
            for (int i = 0; i < kMixN; i++) if (Uses(a.frame, kMix[i].var) || Uses(bf, kMix[i].var) || i < kPixN) used.push_back(i);
            for (int i : used) { std::string v = kMix[i].var; save += "za_" + v + "=" + v + ";"; }
            f.push_back(save);
            for (int i : used) reset += std::string(kMix[i].var) + "=" + F(b.Num(kMix[i].key, kMix[i].def)) + ";";
            f.push_back(reset);
            static const char* discrete[] = { "wave_mode", "wave_usedots", "wave_thick", "wave_additive", "wave_brighten", "echo_orient", "echo_zoom", "echo_alpha", "gamma", "wrap",
                "invert", "brighten", "darken", "solarize", "darken_center", "mv_x", "mv_y", "mv_dx", "mv_dy", "mv_l", "mv_r", "mv_g", "mv_b", "mv_a" };
            std::string ds, dr;
            for (auto d : discrete) if (Uses(bf, d)) { ds += std::string("za_") + d + "=" + d + ";"; dr += std::string(d) + "=za_" + d + ";"; }
            if (!ds.empty()) f.push_back(ds);
            Append(f, bf); Close(f);
            if (!dr.empty()) f.push_back(dr);
            f.push_back("zz_w=min(1,max(0," + F(k) + "+" + F(wob) + "*sin(time*" + F(sp) + "+" + F(ph) + ")+0.06*(bass_att-1)));");
            for (int i : used) { std::string v = kMix[i].var; mix += v + "=za_" + v + "*(1-zz_w)+" + v + "*zz_w;"; }
            f.push_back(mix);
            c.frame = f;
            Lines in = a.init; Close(in); Append(in, bi); c.init = in;

            // --- per pixel: same idea, with the balance changing across the screen
            bool pA = !Blank(a.pixel), pB = !Blank(bp);
            Lines p;
            if (pA && pB)
            {
                std::string s0 = "zs_x=x;zs_y=y;zs_rad=rad;zs_ang=ang;", s1, r1, m1;
                for (int i = 0; i < kPixN; i++) { std::string v = kMix[i].var; s0 += "zi_" + v + "=" + v + ";"; s1 += "za_" + v + "=" + v + ";"; r1 += v + "=zi_" + v + ";"; m1 += v + "=za_" + v + "*(1-zw)+" + v + "*zw;"; }
                p.push_back(s0); Append(p, a.pixel); Close(p);
                p.push_back(s1); p.push_back("x=zs_x;y=zs_y;rad=zs_rad;ang=zs_ang;" + r1); Append(p, bp); Close(p);
                static const char* fields[] = { "sin(zs_ang*3+time*0.3)", "sin(zs_rad*7-time*0.7)", "sin(zs_x*6+time*0.4)*cos(zs_y*5-time*0.3)", "sin(zs_ang*2+zs_rad*6-time*0.5)" };
                p.push_back("zw=min(1,max(0," + F(k) + "+" + F(0.2 + 0.4 * Rnd(r)) + "*" + fields[r() % 4] + "));");
                p.push_back(m1);
            }
            else { p = pA ? a.pixel : bp; }
            c.pixel = p;
            if (blended) *blended = true;
        }
        else if (Rnd(r) < 0.35 && !b.warp.empty() == !a.warp.empty())
        {
            // too big to merge: take the whole motion from the father instead (his q's then belong to his own shaders)
            Genome t = b; t.name = a.name; std::swap(c, t);
        }

        // --- shaders: each one comes whole from one parent
        bool shadersFree = fits;
        if (shadersFree && Rnd(r) < 0.5) { c.warp = b.warp; c.psWarp = b.psWarp; }
        bool compB = shadersFree && Rnd(r) < 0.5;
        if (compB)
        {
            c.comp = b.comp; c.psComp = b.psComp;
            for (const char* key : { "fGammaAdj", "fVideoEchoZoom", "fVideoEchoAlpha", "nVideoEchoOrientation", "bBrighten", "bDarken", "bSolarize", "bInvert", "fShader",
                                     "b1n", "b2n", "b3n", "b1x", "b2x", "b3x", "b1ed" })
            { std::string v = b.Get(key, ""); if (!v.empty()) c.Set(key, v); }
        }
        // a preset without shader text gets MilkDrop's default one, so that is always valid

        // --- custom waves and shapes: slot by slot, preferring ones that are switched on
        if (shadersFree)
            for (int i = 0; i < 4; i++)
            {
                double w = b.wave[i].enabled() == c.wave[i].enabled() ? 0.5 : (b.wave[i].enabled() ? 0.7 : 0.25);
                if (Rnd(r) < w && !b.wave[i].params.empty()) c.wave[i] = b.wave[i];
                w = b.shape[i].enabled() == c.shape[i].enabled() ? 0.5 : (b.shape[i].enabled() ? 0.7 : 0.25);
                if (Rnd(r) < w && !b.shape[i].params.empty()) c.shape[i] = b.shape[i];
            }

        // --- mutation
        MutateParams(c, mut, r);
        MutateNumbers(c.frame, mut, r);
        MutateNumbers(c.pixel, mut, r);
        if (Rnd(r) < 0.5 * mut && Size(c.pixel) < 28000)
        {
            Close(c.pixel);
            static const char* g[] = { "zoom=zoom+%s*sin(rad*%s-time*%s);", "rot=rot+%s*sin(rad*%s+time*%s);", "dx=dx+%s*sin(y*%s+time*%s);", "dy=dy+%s*cos(x*%s-time*%s);" };
            double amp[] = { 0.03, 0.05, 0.006, 0.006 }; int n = r() % 4;
            char buf[200]; snprintf(buf, sizeof(buf), g[n], F(amp[n] * mut * (0.5 + Rnd(r))).c_str(), F(3 + 9 * Rnd(r)).c_str(), F(0.3 + 1.5 * Rnd(r)).c_str());
            c.pixel.push_back(buf);
        }
        c.ver = 201;
        c.Set("fRating", "3.000");
        return c;
    }

    void Features(const Genome& g, float* f)
    {
        int w = 0, s = 0; for (int i = 0; i < 4; i++) { w += g.wave[i].enabled(); s += g.shape[i].enabled(); }
        auto L = [](const Lines& l) { return (float)(log(1.0 + Size(l)) / 10.0); };
        auto sq = [](double v) { return (float)tanh(v); };
        std::string comp; for (auto& l : g.comp) comp += l;
        float v[kFeatures] = { sq((g.Num("zoom", 1) - 1) * 20), sq(g.Num("rot", 0) * 10), sq(g.Num("warp", 1) * 0.5), sq((g.Num("fDecay", .98) - 0.95) * 20), sq(g.Num("fGammaAdj", 2) * 0.4),
            (float)g.Num("fVideoEchoAlpha", 0), g.psWarp ? 1.f : 0.f, g.psComp ? 1.f : 0.f, w / 4.0f, s / 4.0f, L(g.frame), L(g.pixel), L(g.warp), L(g.comp),
            (float)g.Num("fWaveAlpha", .8) * 0.3f, (float)(g.Num("bInvert", 0) + g.Num("bSolarize", 0)), (float)g.Num("bDarkenCenter", 0), sq(g.Num("sx", 1) - g.Num("sy", 1)),
            comp.find("GetBlur") != std::string::npos ? 1.f : 0.f, sq(g.Num("fWarpScale", 1) * 0.3) };
        for (int i = 0; i < kFeatures; i++) f[i] = v[i] == v[i] ? v[i] : 0;
    }

    float Taste::Score(const float* f) const { float s = bias; for (int i = 0; i < kFeatures; i++) s += w[i] * f[i]; return 1.0f / (1.0f + expf(-s)); }
    void Taste::Learn(const float* f, bool liked)
    {
        float lr = 0.6f / (1.0f + seen * 0.03f);
        for (int k = 0; k < 4; k++)
        {
            float e = (liked ? 1.0f : 0.0f) - Score(f);
            for (int i = 0; i < kFeatures; i++) w[i] += lr * (e * f[i] - 0.01f * w[i]);
            bias += lr * e * 0.5f;
        }
        seen++;
    }
}
