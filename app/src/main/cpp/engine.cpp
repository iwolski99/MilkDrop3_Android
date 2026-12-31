// engine.cpp
#include "engine.h"
#include "shaders.h"
#include "beat.h"
#include "neo_shaders.h"
#include "breed.h"
#include <GLES3/gl3.h>
#include <EGL/egl.h>
#include <projectM-4/projectM.h>
#include <atomic>
#include <map>
#include <mutex>
#include <random>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <climits>
#include <complex>
#include <deque>
#include <memory>
#include <thread>
#include <algorithm>

namespace
{
    // ------------------------------------------------------------------ settings (same names and defaults as on the PC)
    struct Settings
    {
        std::mutex mx;
        std::map<std::string, float> v = {
            { "bloom", .40f }, { "threshold", .70f }, { "brightLimit", .45f }, { "chroma", .35f }, { "vignette", .30f }, { "saturation", 1.10f }, { "exposure", 1.f }, { "grain", 0.f },
            { "beatReact", 1.f }, { "tripMode", 0.f }, { "tripAmount", .35f }, { "tripSpeed", 1.f }, { "punch", .50f }, { "shake", .25f }, { "liquid", .20f }, { "echo", .25f }, { "echoZoom", .35f },
            { "glitch", .35f }, { "mirror", 0.f }, { "mirrorSpin", .15f }, { "look", 0.f }, { "lookAmount", .8f }, { "lookOnDrops", 0.f }, { "rays", .30f }, { "raysLength", .60f }, { "flare", .30f },
            { "dof", .25f }, { "motionBlur", .20f }, { "holo", .15f }, { "post", 1.f },
            { "sync", 1.f }, { "syncBars", 8.f }, { "syncBlend", 3.f }, { "cutOnDrops", 1.f }, { "presetSeconds", 20.f }, { "lock", 0.f },
            { "quality", 0.f }, { "fps", 60.f }, { "seed", 0.f },
            // version 2. With "v2" at 0 none of this runs and the picture is made exactly as before
            { "v2", 0.f }, { "neoMix", .35f }, { "neoSpeed", 1.f }, { "neoReact", 1.f }, { "neoReflect", .35f }, { "neoHue", 0.f }, { "neoHueSpeed", .25f }, { "neoEnabled", 32767.f }, { "neoQuality", 0.f },
            { "mode3d", 0.f }, { "amount3d", 1.f }, { "speed3d", 1.f }, { "relief", .6f }, { "vj", 0.f }, { "evolveAuto", 0.f }, { "mutation", .45f } };
    } S;
    std::map<std::string, float> P;                       // this frame's copy
    float p(const char* k) { auto i = P.find(k); return i == P.end() ? 0.f : i->second; }

    // ------------------------------------------------------------------ presets
    struct Preset { std::string name, text; };
    std::deque<Preset> g_presets; std::mutex g_pmx;       // grows on the GL thread when presets are bred; names are read from others
    int g_base = 0;                                       // presets that came with the app; the rest were bred here
    std::vector<unsigned char> g_mask;                    // guarded by S.mx
    std::vector<int> g_hist; int g_histPos = -1;
    int g_cur = -1;
    const int kNone = INT_MIN;
    std::atomic<int> g_reqStep{0}, g_reqShow{kNone}, g_reqBreed{0};
    std::mt19937 g_rng{ 5489u };
    float Rand01() { return (g_rng() & 0xFFFFFF) / (float)0x1000000; }

    // ------------------------------------------------------------------ audio ring, always 44.1 kHz stereo
    const int kRing = 44100 * 8;
    std::vector<float> g_ring(kRing * 2);
    std::mutex g_amx;
    long long g_wr = 0, g_rd = 0; int g_rate = 44100; double g_frac = 0; float g_pl = 0, g_pr = 0; int g_gen = 0;
    std::atomic<bool> g_active{false};

    // ------------------------------------------------------------------ GL helpers
    struct RT { GLuint tex = 0, fbo = 0; int w = 0, h = 0; bool fresh = true; };
    enum Fmt { F_SCENE, F_HDR, F_STAT, F_LDR, F_F32, F_RG32 };
    bool g_hdrOk = true, g_halfOk = true, g_10Ok = true, g_f32Ok = true, g_rgOk = true, g_floatLinear = false;

    bool Alloc(RT& r, int w, int h, Fmt f)
    {
        w = std::max(1, w); h = std::max(1, h);
        if (r.tex && r.w == w && r.h == h) return true;
        if (r.tex) { glDeleteTextures(1, &r.tex); glDeleteFramebuffers(1, &r.fbo); }
        glGenTextures(1, &r.tex); glGenFramebuffers(1, &r.fbo);
        r.w = w; r.h = h; r.fresh = true;
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, r.tex);
        for (int pass = 0; pass < 2; pass++)
        {
            bool& ok = f == F_HDR ? g_hdrOk : f == F_STAT ? g_halfOk : f == F_F32 ? g_f32Ok : f == F_RG32 ? g_rgOk : g_10Ok;
            if (pass == 0 && (!ok || f == F_LDR)) continue;
            if (pass == 1) glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
            else if (f == F_HDR) glTexImage2D(GL_TEXTURE_2D, 0, GL_R11F_G11F_B10F, w, h, 0, GL_RGB, GL_HALF_FLOAT, nullptr);
            else if (f == F_STAT) glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, w, h, 0, GL_RGBA, GL_HALF_FLOAT, nullptr);
            else if (f == F_F32) glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, w, h, 0, GL_RGBA, GL_FLOAT, nullptr);
            else if (f == F_RG32) glTexImage2D(GL_TEXTURE_2D, 0, g_floatLinear ? GL_RG32F : GL_RG16F, w, h, 0, GL_RG, g_floatLinear ? GL_FLOAT : GL_HALF_FLOAT, nullptr);
            else glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB10_A2, w, h, 0, GL_RGBA, GL_UNSIGNED_INT_2_10_10_10_REV, nullptr);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_MIRRORED_REPEAT); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_MIRRORED_REPEAT);
            glBindFramebuffer(GL_FRAMEBUFFER, r.fbo);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, r.tex, 0);
            if (glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE) { glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT); return true; }
            if (pass == 0) ok = false;
        }
        return false;
    }

    struct Prog { GLuint id = 0; GLint u[8]; };
    Prog pCopy, pBlur, pBright, pStat, pRays, pStreak, pEcho, pOut, pFinal, pTrip[3];
    std::string g_err;
    GLuint g_vao = 0;

    GLuint Compile(GLenum t, const std::string& src)
    {
        GLuint s = glCreateShader(t); const char* c = src.c_str(); glShaderSource(s, 1, &c, nullptr); glCompileShader(s);
        GLint ok = 0; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) { char b[1024]; glGetShaderInfoLog(s, sizeof b, nullptr, b); g_err += b; glDeleteShader(s); return 0; }
        return s;
    }
    void Make(Prog& g, const char* name, const std::string& fs)
    {
        g = Prog();
        GLuint v = Compile(GL_VERTEX_SHADER, kVS), f = Compile(GL_FRAGMENT_SHADER, std::string(kHead) + fs);
        if (!v || !f) { g_err += std::string(" in ") + name; return; }
        g.id = glCreateProgram(); glAttachShader(g.id, v); glAttachShader(g.id, f); glLinkProgram(g.id); glDeleteShader(v); glDeleteShader(f);
        GLint ok = 0; glGetProgramiv(g.id, GL_LINK_STATUS, &ok);
        if (!ok) { char b[1024]; glGetProgramInfoLog(g.id, sizeof b, nullptr, b); g_err += std::string(b) + " in " + name; glDeleteProgram(g.id); g.id = 0; return; }
        glUseProgram(g.id);
        for (int i = 0; i < 8; i++)
        {
            char n[4] = { 's', (char)('0' + i), 0, 0 }; GLint l = glGetUniformLocation(g.id, n); if (l >= 0) glUniform1i(l, i);
            n[0] = 'p'; g.u[i] = glGetUniformLocation(g.id, n);
        }
    }
    void Use(Prog& g) { glUseProgram(g.id); }
    void U(Prog& g, int i, float a, float b = 0, float c = 0, float d = 0) { if (g.u[i] >= 0) glUniform4f(g.u[i], a, b, c, d); }
    void Tex(int i, GLuint t) { glActiveTexture(GL_TEXTURE0 + i); glBindTexture(GL_TEXTURE_2D, t); }
    void Draw(const RT& r)
    {
        glBindFramebuffer(GL_FRAMEBUFFER, r.fbo); glViewport(0, 0, r.w, r.h);
        const GLenum a = GL_COLOR_ATTACHMENT0; glInvalidateFramebuffer(GL_FRAMEBUFFER, 1, &a);      // phones: do not load the old picture
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }
    void Copy(const RT& a, RT& b) { Use(pCopy); Tex(0, a.tex); Draw(b); }
    void Blur(RT& a, RT& tmp, float r)
    {
        Use(pBlur);
        U(pBlur, 0, r / a.w, 0); Tex(0, a.tex); Draw(tmp);
        U(pBlur, 0, 0, r / a.h); Tex(0, tmp.tex); Draw(a);
    }

    // ------------------------------------------------------------------ state
    projectm_handle g_pm = nullptr;
    int g_sw = 0, g_sh = 0, g_w = 0, g_h = 0;            // screen, render size
    RT scene, half_, q1, q2, e1, e2, ray1, ray2, st1, st2, dof1, dof2, out_, echo[2], mini, miniO, stat[2], statO[2], trip;
    int g_echo = 0, g_stat = 0, g_statO = 0; bool g_echoFresh = true;
    GLuint g_pbo = 0; GLsync g_fence = nullptr;
    float g_presetAvg = 0.3f;

    double g_last = -1, g_now = 0, g_presetSince = 0; float g_dt = 1.f / 60;
    float g_bass = 1, g_mid = 1, g_treb = 1, g_level = 0, g_beat = 0;
    struct { float kick = 0, snare = 0, drop = 0, bassEnv = 0, ang = 0; int mirror = 0, look = 0; } Q;
    Beat::Info g_bi; unsigned g_sBeat = 0, g_sBar = 0, g_sKick = 0, g_sSnare = 0, g_sDrop = 0; int g_bars = 0, g_drops = 0;
    int g_blackTries = 0; bool g_manual = false;
    int g_genSeen = 0;

    // quality governor
    float g_scale = 1; double g_scaleSince = 0; float g_slow = 0; int g_frames = 0; double g_winStart = 0; float g_fps = 0; float g_failScale = 9; double g_failAt = -1e9;
    std::mutex g_smx; Engine::Status g_st{};

    void OnPresetFail(const char* file, const char* msg, void*) { std::lock_guard<std::mutex> l(g_smx); g_st.error = msg ? msg : "preset failed"; }

#include "neo.inl"

    bool V2() { return p("v2") > .5f; }
    int g_section = 1; float g_vjLevel = 1;                 // 0 calm, 1 groove, 2 build, 3 drop, 4 breakdown
    bool Vj() { return V2() && p("vj") > .5f; }
    int CurId() { return V2() && neo::g_cur ? -neo::g_cur : g_cur; }

    void Remember(int i) { g_hist.resize(g_histPos + 1); g_hist.push_back(i); if (g_hist.size() > 200) g_hist.erase(g_hist.begin()); g_histPos = (int)g_hist.size() - 1; }
    void LoadPreset(int i, float blend, bool remember)
    {
        if (i < 0) { if (V2() && i >= -neo::kScenes) { neo::Go(-i, blend); g_presetSince = g_now; g_bars = 0; if (remember) Remember(i); } return; }       // a Neo scene
        if (!g_pm || i >= (int)g_presets.size()) return;
        if (V2()) neo::Go(0, blend);
        projectm_set_soft_cut_duration(g_pm, std::max(0.05f, blend));
        projectm_load_preset_data(g_pm, g_presets[i].text.c_str(), blend > 0.05f);
        g_cur = i; g_presetSince = g_now; g_bars = 0;
        if (remember) Remember(i);
    }
    int PickRandom()
    {
        std::vector<int> c; int n = g_base;
        { std::lock_guard<std::mutex> l(S.mx); for (int i = 0; i < n; i++) if ((i >= (int)g_mask.size() || g_mask[i]) && i != g_cur) c.push_back(i); }
        if (c.empty()) return g_cur >= 0 ? g_cur : 0;
        for (int t = 0; t < 12; t++)                              // avoid what was on recently
        {
            int k = c[g_rng() % c.size()]; bool recent = false;
            for (int j = std::max(0, (int)g_hist.size() - 30); j < (int)g_hist.size(); j++) recent |= g_hist[j] == k;
            if (!recent) return k;
        }
        return c[g_rng() % c.size()];
    }
    // ------------------------------------------------------------------ breeding (GL thread)
    std::string g_dir; Breed::Taste g_taste; std::vector<int> g_liked; int g_born = 0, g_votes = 0; std::string g_mother, g_father;
    std::string ShortName(const std::string& n0)
    {
        std::string n = n0; size_t c = n.find(" x "); if (n.compare(0, 5, "Bred ") == 0 && c != std::string::npos) { size_t s = n.find(' ', 5); if (s != std::string::npos && s < c) n = n.substr(s + 1, c - s - 1); }
        size_t d = n.find(" - "); if (d != std::string::npos && d + 3 < n.size()) n = n.substr(d + 3);
        std::string o; for (unsigned char ch : n) if (isalnum(ch) || ch == ' ' || ch == '-') o += (char)ch; if (o.size() > 24) o.resize(24); while (!o.empty() && (o.back() == ' ' || o.back() == '-')) o.pop_back(); return o.empty() ? "preset" : o;
    }
    int RandomLiked() { return g_liked.empty() ? -1 : g_liked[g_rng() % g_liked.size()]; }
    int MakeChild(int mother)
    {
        if (mother < 0 && g_rng() % 100 < 55) mother = RandomLiked(); if (mother < 0) mother = PickRandom();
        Breed::Genome a; if (!Breed::Parse(g_presets[mother].text, a)) return -1;
        int tries = g_taste.seen >= 4 ? 6 : 1, dad = -1; float best = -1; Breed::Genome win;         // the child that best fits what was liked so far wins
        for (int t = 0; t < tries; t++)
        {
            int f = -1; for (int k = 0; k < 6 && (f < 0 || f == mother); k++) { f = g_rng() % 100 < 35 ? RandomLiked() : -1; if (f < 0) f = PickRandom(); }
            Breed::Genome b; if (f < 0 || !Breed::Parse(g_presets[f].text, b)) continue; bool m = false; Breed::Genome c = Breed::Cross(a, b, p("mutation"), g_rng, &m);
            float ft[Breed::kFeatures]; Breed::Features(c, ft); float s = g_taste.Score(ft) + .15f * Rand01(); if (s > best) { best = s; win = c; dad = f; }
        }
        if (dad < 0) return -1;
        char num[16]; snprintf(num, sizeof num, "%04d", ++g_born); g_mother = g_presets[mother].name; g_father = g_presets[dad].name;
        Preset c{ std::string("Bred ") + num + " " + ShortName(g_mother) + " x " + ShortName(g_father), Breed::Write(win) };
        std::lock_guard<std::mutex> l(g_pmx); g_presets.push_back(c); return (int)g_presets.size() - 1;
    }
    void SaveBred()
    {
        if (g_dir.empty()) return; auto put = [](FILE* f, unsigned v) { fwrite(&v, 4, 1, f); };
        if (FILE* f = fopen((g_dir + "/liked.tmp").c_str(), "wb")) { put(f, (unsigned)g_liked.size()); for (int i : g_liked) for (const std::string* s : { &g_presets[i].name, &g_presets[i].text }) { put(f, (unsigned)s->size()); fwrite(s->data(), 1, s->size(), f); }
            bool ok = !ferror(f); fclose(f); if (ok) rename((g_dir + "/liked.tmp").c_str(), (g_dir + "/liked.bin").c_str()); }
        if (FILE* f = fopen((g_dir + "/taste.txt").c_str(), "w")) { fprintf(f, "%d %d %.6g", g_born, g_votes, g_taste.bias); for (float w : g_taste.w) fprintf(f, " %.6g", w); fclose(f); }
    }
    void SavePerf() { if (g_dir.empty()) return; if (FILE* f = fopen((g_dir + "/speed.txt").c_str(), "w")) { for (auto& q : neo::g_perf) fprintf(f, "%d %d ", q.level, q.cap); fclose(f); } neo::g_perfDirty = false; }
    void Vote(bool like) { Breed::Genome g; if (g_cur < 0 || !Breed::Parse(g_presets[g_cur].text, g)) return; float f[Breed::kFeatures]; Breed::Features(g, f); g_taste.Learn(f, like); g_taste.seen = ++g_votes; }

    // ------------------------------------------------------------------ what comes next
    int PickNeo()
    {
        #define NB(i) (1u << ((i) - 1))
        static const unsigned kSection[5] = { NB(7) | NB(9) | NB(5) | NB(2) | NB(11), 0x7FFF, NB(5) | NB(3) | NB(8) | NB(6) | NB(13) | NB(14), NB(1) | NB(3) | NB(4) | NB(6) | NB(10) | NB(12) | NB(13) | NB(15), NB(7) | NB(2) | NB(9) | NB(4) | NB(11) };
        unsigned mask = (unsigned)p("neoEnabled"); std::vector<int> v;
        for (int pass = 0; pass < 2 && v.empty(); pass++) for (int i = 1; i <= neo::kScenes; i++) if ((mask & NB(i)) && (pass || !Vj() || (kSection[g_section] & NB(i))) && i != neo::g_cur && neo::Ready(i) && neo::g_perf[i].level < 4) v.push_back(i);
        return v.empty() ? 0 : v[g_rng() % v.size()];
    }
    void Pick3d()
    {
        std::vector<int> v; for (int i = 1; i <= neo::kModes; i++) if (i != neo::g_over3d && neo::g_perf[15 + i].level < 4) v.push_back(i);
        int m = v.empty() ? -1 : v[g_rng() % v.size()]; neo::g_over3d = (int)p("mode3d") > neo::kModes || (Vj() && Rand01() < .35f) ? m : -1;
    }
    void RandomPreset(float blend)
    {
        g_manual = false;
        if (V2())
        {
            float n = p("neoMix"); if (Vj()) n = std::max(n, g_section == 3 ? .65f : .4f);
            if (Rand01() < n) if (int id = PickNeo()) { LoadPreset(-id, blend, true); return; }
            int c = -1; if (p("evolveAuto") > .5f) c = MakeChild(g_cur); else if (!g_liked.empty() && Rand01() < .12f) c = RandomLiked();
            if (c >= 0) { LoadPreset(c, blend, true); return; }
        }
        LoadPreset(PickRandom(), blend, true);
    }
    int Bars() { static const int b[5] = { 16, 8, 4, 4, 16 }; return Vj() ? b[g_section] : (int)p("syncBars"); }
    void UpdateVj(bool tracker, bool drop)
    {
        static float fast = 0, slope = 0, peak = .2f; static double start = 0, since = 0; static int pending = -1; float e = g_bi.energy, before = fast, dt = g_dt;
        fast += (e - fast) * (1 - expf(-dt / .9f)); slope += ((fast - before) / dt - slope) * (1 - expf(-dt / 2)); peak = std::max(fast, peak * expf(-dt / 90));
        int s = g_section, want; double held = g_now - start; float bl = g_bi.beatPeriod > 0 ? g_bi.beatPeriod : .5f;
        if (!tracker) want = 1; else if (drop) want = 3; else if (s == 3 && held < bl * 32) want = 3; else if (g_bi.breakdown) want = slope > .012f ? 2 : 4; else if (fast < peak * .45f) want = 0; else want = 1;
        if (want != s) { if (want != pending) { pending = want; since = g_now; } if (want == 3 || g_now - since > 1.6) { g_section = want; start = g_now; pending = -1; if (Vj() && want != 3) Pick3d(); } } else pending = -1;
        static const float lv[5] = { .35f, .85f, 1, 1.45f, .40f }; float t = 1; if (Vj()) { t = lv[g_section]; if (g_section == 2) t = std::min(1.35f, .6f + (float)(g_now - start) * .06f); }
        if (Vj() || g_vjLevel != 1) { g_vjLevel += (t - g_vjLevel) * (1 - expf(-dt * (t > g_vjLevel ? 6.f : .8f))); if (!Vj() && fabsf(g_vjLevel - 1) < .01f) g_vjLevel = 1; }
    }

    // ------------------------------------------------------------------ feed everything that has been *heard* since the last frame
    void PumpAudio(long long played)
    {
        static std::vector<float> buf; buf.clear();
        {
            std::lock_guard<std::mutex> l(g_amx);
            if (g_genSeen != g_gen) { g_genSeen = g_gen; Beat::Reset(); }
            long long to = played < 0 ? g_wr : std::min(g_wr, (long long)(played * 44100.0 / g_rate));
            if (g_wr - g_rd > kRing) g_rd = g_wr - kRing;
            if (to - g_rd > 44100 / 2) g_rd = to - 4410;          // fell far behind (app was in the background)
            for (; g_rd < to; g_rd++) { int k = (int)(g_rd % kRing) * 2; buf.push_back(g_ring[k]); buf.push_back(g_ring[k + 1]); }
        }
        int n = (int)buf.size() / 2;
        static float lp1 = 0, lp2 = 0, a1 = 0.01f, a2 = 0.01f, a3 = 0.01f; float e1s = 0, e2s = 0, e3s = 0, pk = 0;
        for (int i = 0; i < n; i++)
        {
            float m = 0.5f * (buf[i * 2] + buf[i * 2 + 1]);
            lp1 += (m - lp1) * 0.0212f; lp2 += (m - lp2) * 0.30f;                 // ~150 Hz, ~2.4 kHz
            float lo = lp1, mi = lp2 - lp1, hi = m - lp2; e1s += lo * lo; e2s += mi * mi; e3s += hi * hi; pk = std::max(pk, fabsf(m));
        }
        if (n > 0)
        {
            Beat::Process(buf.data(), n);
            int mx = (int)projectm_pcm_get_max_samples();
            for (int o = std::max(0, n - mx); o < n; o += mx) projectm_pcm_add_float(g_pm, &buf[o * 2], std::min(mx, n - o), PROJECTM_STEREO);
            float k = 1 - expf(-n / 44100.f / 4.f), r1 = sqrtf(e1s / n), r2 = sqrtf(e2s / n), r3 = sqrtf(e3s / n), f = 1 - expf(-n / 44100.f / 0.03f);
            a1 += (r1 - a1) * k; a2 += (r2 - a2) * k; a3 += (r3 - a3) * k;
            g_bass += (std::min(3.f, r1 / (a1 + 1e-3f)) - g_bass) * f; g_mid += (std::min(3.f, r2 / (a2 + 1e-3f)) - g_mid) * f; g_treb += (std::min(3.f, r3 / (a3 + 1e-3f)) - g_treb) * f;
            g_level = std::max(pk, g_level * expf(-g_dt * 2));
        }
        else
        {
            float f = 1 - expf(-g_dt * 3); g_bass += (1 - g_bass) * f; g_mid += (1 - g_mid) * f; g_treb += (1 - g_treb) * f; g_level *= expf(-g_dt * 2);
            static const float z[64] = {}; projectm_pcm_add_float(g_pm, z, 32, PROJECTM_STEREO);
        }
    }

    void DetectBeat()                                         // until the tracker has locked on
    {
        static float avg = 1; static double lastB = 0; float a = expf(-g_dt / 0.6f); avg = avg * a + g_bass * (1 - a);
        if (g_level > 0.05f && g_bass > avg * 1.32f && g_bass > 0.85f && g_now - lastB > 0.27) { lastB = g_now; g_beat = std::min(1.f, 0.55f + g_bass / std::max(avg, 0.1f) - 1); Q.kick = 1; Q.ang = Rand01() * 6.2831853f; }
    }

    void UpdateBeat()
    {
        Beat::Info b = Beat::Get(); g_bi = b;
        bool tracker = g_active && b.bpm > 0 && b.confidence > 0.12f && g_level > 0.02f, dropNow = tracker && b.dropSeq != g_sDrop;
        if (V2()) UpdateVj(tracker, dropNow); else { g_vjLevel = 1; g_section = 1; }
        g_beat *= expf(-g_dt * 5.5f);
        if (tracker)
        {
            if (b.beatSeq != g_sBeat) g_beat = std::max(g_beat, b.beatInBar == 0 ? 1.f : .75f);
            if (b.kickSeq != g_sKick) { Q.kick = 1; Q.ang = Rand01() * 6.2831853f; }
            if (b.snareSeq != g_sSnare) Q.snare = 1;
            if (b.dropSeq != g_sDrop)
            {
                Q.drop = 1; g_drops++; if (V2()) Pick3d();
                if ((int)p("mirror") == 6) { int m; do { m = (int)(Rand01() * 6) % 6; } while (m == Q.mirror); Q.mirror = m; }
                if (p("lookOnDrops") > .5f) { int l; do { l = 1 + (int)(Rand01() * 7) % 7; } while (l == Q.look); Q.look = l; }
            }
        }
        else DetectBeat();
        Q.kick *= expf(-g_dt * 7); Q.snare *= expf(-g_dt * 9); Q.drop *= expf(-g_dt * 1.4f);
        float t = std::min(1.f, std::max(0.f, (g_bass - .6f) * .7f)); Q.bassEnv += (t - Q.bassEnv) * (1 - expf(-g_dt * (t > Q.bassEnv ? 12.f : 3.f)));

        // ---- when to change the preset
        bool locked = p("lock") > .5f || g_reqShow != kNone; float beatLen = b.beatPeriod > 0 ? b.beatPeriod : .5f;
        if (!locked && p("sync") > .5f && tracker)
        {
            static const float kBlend[] = { 0, 1, 2, 4, 8 };
            if (b.dropSeq != g_sDrop && p("cutOnDrops") > .5f) RandomPreset(0);
            else if (b.barSeq != g_sBar && ++g_bars >= Bars()) RandomPreset(kBlend[std::max(0, std::min(4, (int)p("syncBlend")))] * beatLen);
        }
        else if (!locked && g_now - g_presetSince > std::max(4.f, p("presetSeconds"))) RandomPreset(2.0f);
        g_sBeat = b.beatSeq; g_sBar = b.barSeq; g_sKick = b.kickSeq; g_sSnare = b.snareSeq; g_sDrop = b.dropSeq;

        int step = g_reqStep.exchange(0), show = g_reqShow.exchange(kNone), br = g_reqBreed.exchange(0);
        if (show != kNone) { g_manual = true; if (show == -100) { if (V2()) neo::Go(0, .6f); } else LoadPreset(show, 0.6f, true); }
        if (br && V2())
        {
            if (br == 2 && neo::g_cur) { }                       // nothing to vote on: a Neo scene covers the preset
            else if (br == 2 && g_cur >= 0) { Vote(true); if (g_cur >= g_base && std::find(g_liked.begin(), g_liked.end(), g_cur) == g_liked.end()) g_liked.push_back(g_cur); SaveBred(); }
            else if (br == 4) { g_liked.erase(std::remove(g_liked.begin(), g_liked.end(), g_cur), g_liked.end()); SaveBred(); }
            else { if (br == 3) Vote(false); int c = MakeChild(br == 3 ? -1 : g_cur); if (c >= 0) { g_manual = false; LoadPreset(c, 1.2f, true); } SaveBred(); }
        }
        for (; step > 0; step--) { if (g_histPos + 1 < (int)g_hist.size()) LoadPreset(g_hist[++g_histPos], .5f, false); else RandomPreset(.5f); g_manual = false; }
        for (; step < 0; step++) if (g_histPos > 0) { LoadPreset(g_hist[--g_histPos], .5f, false); g_manual = true; }
    }

    GLuint Measure(const RT& src, RT& m, RT* s, int& cur)
    {
        if (!Alloc(m, 56, 32, F_LDR) || !Alloc(s[0], 1, 1, F_STAT) || !Alloc(s[1], 1, 1, F_STAT)) return 0;
        Copy(src, m); bool first = s[cur].fresh; int nx = 1 - cur;
        Use(pStat); U(pStat, 0, 1 - expf(-g_dt * 2.5f), first ? 1.f : 0.f, 1 - expf(-g_dt * 16.f));
        Tex(0, m.tex); Tex(1, s[cur].tex); Draw(s[nx]); s[cur].fresh = false; s[nx].fresh = false; cur = nx; return s[cur].tex;
    }

    // average brightness of the preset, read back without making the GPU wait
    void ReadBack()
    {
        if (g_fence)
        {
            GLenum r = glClientWaitSync(g_fence, 0, 0);
            if (r != GL_ALREADY_SIGNALED && r != GL_CONDITION_SATISFIED) return;
            glDeleteSync(g_fence); g_fence = nullptr; glBindBuffer(GL_PIXEL_PACK_BUFFER, g_pbo);
            if (auto* d = (const unsigned char*)glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, 56 * 32 * 4, GL_MAP_READ_BIT))
            { long s = 0; for (int i = 0; i < 56 * 32; i++) s += std::max(d[i * 4], std::max(d[i * 4 + 1], d[i * 4 + 2])); g_presetAvg = s / (56 * 32 * 255.f); glUnmapBuffer(GL_PIXEL_PACK_BUFFER); }
            glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
        }
        static int n = 0; if (++n % 20) return;
        if (!g_pbo) { glGenBuffers(1, &g_pbo); glBindBuffer(GL_PIXEL_PACK_BUFFER, g_pbo); glBufferData(GL_PIXEL_PACK_BUFFER, 56 * 32 * 4, nullptr, GL_STREAM_READ); }
        glBindBuffer(GL_PIXEL_PACK_BUFFER, g_pbo); glBindFramebuffer(GL_FRAMEBUFFER, mini.fbo);
        glReadPixels(0, 0, 56, 32, GL_RGBA, GL_UNSIGNED_BYTE, nullptr); glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
        g_fence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    }

    void ApplySize()
    {
        // quality = short side in pixels; 0 = automatic
        float q = p("quality"); int shortS = std::min(g_sw, g_sh); if (shortS <= 0) return;
        float base = q > 0 ? q : 720.f, sc = std::min(1.f, base * (q > 0 ? 1.f : g_scale) / shortS);
        int w = std::max(64, (int)(g_sw * sc) / 8 * 8), h = std::max(64, (int)(g_sh * sc) / 8 * 8);
        if (w == g_w && h == g_h) return;
        g_w = w; g_h = h; projectm_set_window_size(g_pm, w, h); g_echoFresh = true;
    }

    void Govern(bool mayScale)
    {
        g_frames++;
        double span = g_now - g_winStart;
        if (span < 1.0) return;
        g_fps = (float)(g_frames / span); g_frames = 0; g_winStart = g_now;
        if (p("quality") > 0 || !mayScale) { g_slow = 0; return; }
        float target = std::min(60.f, p("fps"));
        g_slow = g_fps < target * .86f ? g_slow + 1 : std::max(0.f, g_slow - .5f);
        if (g_slow >= 3 && g_scale > .76f && g_now - g_scaleSince > 3) { g_failScale = g_scale; g_failAt = g_now; g_scale = std::max(.75f, g_scale * .86f); g_scaleSince = g_now; g_slow = 0; }
        else if (g_slow == 0 && g_scale < 1.f && g_now - g_scaleSince > 15 && g_now - g_presetSince < 1.5)
        { float n = std::min(1.f, g_scale / .86f); if (n < g_failScale * .99f || g_now - g_failAt > 120) { g_scale = n; g_scaleSince = g_now; } }
    }
}

namespace Engine
{
    bool LoadPresetPack(const unsigned char* d, size_t n)
    {
        g_presets.clear(); size_t o = 0; auto u32 = [&]() { unsigned v = 0; if (o + 4 <= n) memcpy(&v, d + o, 4); o += 4; return v; };
        unsigned c = u32();
        for (unsigned i = 0; i < c; i++)
        {
            unsigned a = u32(); if (o + a > n) return false; std::string nm((const char*)d + o, a); o += a;
            unsigned b = u32(); if (o + b > n) return false; g_presets.push_back({ nm, std::string((const char*)d + o, b) }); o += b;
        }
        g_base = (int)g_presets.size(); return g_base > 0;
    }
    void SetMask(const std::vector<unsigned char>& m) { std::lock_guard<std::mutex> l(S.mx); g_mask = m; }
    void SetDataDir(const std::string& d)
    {
        g_dir = d; std::vector<unsigned char> b;
        if (FILE* f = fopen((d + "/liked.bin").c_str(), "rb")) { unsigned char t[4096]; size_t n; while ((n = fread(t, 1, sizeof t, f)) > 0) b.insert(b.end(), t, t + n); fclose(f); }
        size_t o = 0; auto u32 = [&]() { unsigned v = 0; if (o + 4 <= b.size()) memcpy(&v, &b[o], 4); o += 4; return v; }; unsigned c = b.empty() ? 0 : u32();
        for (unsigned i = 0; i < c && o < b.size(); i++) { Preset q; bool ok = true; for (std::string* s : { &q.name, &q.text }) { unsigned n = u32(); if (o + n > b.size()) { ok = false; break; } s->assign((char*)&b[0] + o, n); o += n; } if (!ok) break; g_presets.push_back(q); g_liked.push_back((int)g_presets.size() - 1); }
        if (FILE* f = fopen((d + "/taste.txt").c_str(), "r")) { if (fscanf(f, "%d %d %f", &g_born, &g_votes, &g_taste.bias) == 3) for (float& w : g_taste.w) if (fscanf(f, "%f", &w) != 1) break; g_taste.seen = g_votes; fclose(f); }
        if (FILE* f = fopen((d + "/speed.txt").c_str(), "r")) { for (auto& q : neo::g_perf) if (fscanf(f, "%d %d", &q.level, &q.cap) != 2) break; else { q.level = std::max(0, std::min(4, q.level)); q.cap = std::max(0, std::min(3, q.cap)); } fclose(f); }
    }
    int PresetCount() { return g_base; }
    void BreedAction(int a) { g_reqBreed = a; }
    void ResetSpeed() { for (auto& q : neo::g_perf) q = neo::Perf(); neo::g_perfDirty = true; }
    int SceneLevel(int i) { return i >= 1 && i <= 20 ? neo::g_perf[i].level : 0; }
    std::string PresetName(int i) { std::lock_guard<std::mutex> l(g_pmx); return i >= 0 && i < (int)g_presets.size() ? g_presets[i].name : ""; }

    void ContextCreated()
    {
        neo::Forget();
        g_pm = nullptr;                                         // everything from the old context died with it
        for (RT* r : { &scene, &half_, &q1, &q2, &e1, &e2, &ray1, &ray2, &st1, &st2, &dof1, &dof2, &out_, &echo[0], &echo[1], &mini, &miniO, &stat[0], &stat[1], &statO[0], &statO[1], &trip }) *r = RT();
        g_pbo = 0; g_fence = nullptr; g_err.clear(); g_w = g_h = 0; g_echoFresh = true; g_hdrOk = g_halfOk = g_10Ok = g_f32Ok = g_rgOk = true; const char* ext = (const char*)glGetString(GL_EXTENSIONS); g_floatLinear = ext && strstr(ext, "GL_OES_texture_float_linear");
        glGenVertexArrays(1, &g_vao);
        Make(pCopy, "copy", kCopy); Make(pBlur, "blur", kBlur); Make(pBright, "bright", kBright); Make(pStat, "stat", kStat); Make(pRays, "rays", kRays);
        Make(pStreak, "streak", kStreak); Make(pEcho, "echo", kEcho); Make(pOut, "out", kOut); Make(pFinal, "final", kFinal);
        std::string t = kTripCommon; Make(pTrip[0], "trip1", t + kTrip1); Make(pTrip[1], "trip2", t + kTrip2); Make(pTrip[2], "trip3", t + kTrip3);
        g_pm = projectm_create();
        if (!g_pm) g_err += "projectM could not start";
        else
        {
            projectm_set_preset_locked(g_pm, true); projectm_set_hard_cut_enabled(g_pm, false); projectm_set_aspect_correction(g_pm, true); projectm_set_mesh_size(g_pm, 48, 32);
            projectm_set_preset_switch_failed_event_callback(g_pm, OnPresetFail, nullptr);
        }
        std::lock_guard<std::mutex> l(g_smx); g_st.error = g_err;
    }
    void Resize(int w, int h) { g_sw = w; g_sh = h; }

    void AudioStart(int rate) { std::lock_guard<std::mutex> l(g_amx); g_rate = std::max(4000, rate); g_wr = g_rd = 0; g_frac = 0; g_pl = g_pr = 0; g_gen++; }
    void AudioActive(bool on) { g_active = on; }
    void AudioPush(const float* s, int n)
    {
        std::lock_guard<std::mutex> l(g_amx); double step = g_rate / 44100.0;
        for (int i = 0; i < n; i++)
        {
            float a = s[i * 2], b = s[i * 2 + 1];
            while (g_frac < 1.0) { float f = (float)g_frac; int k = (int)(g_wr % kRing) * 2; g_ring[k] = g_pl + (a - g_pl) * f; g_ring[k + 1] = g_pr + (b - g_pr) * f; g_wr++; g_frac += step; }
            g_frac -= 1.0; g_pl = a; g_pr = b;
        }
    }
    void SetParam(const std::string& k, float v) { std::lock_guard<std::mutex> l(S.mx); S.v[k] = v; }
    void Next() { g_reqStep++; } void Prev() { g_reqStep--; } void Show(int i) { g_reqShow = i; }                   // 0.. a preset, -1..-15 a Neo scene, -100 back to presets

    void Frame(double now, long long played, unsigned fbo)
    {
        { std::lock_guard<std::mutex> l(S.mx); P = S.v; }
        if (!g_pm || !g_sw || g_presets.empty()) { glBindFramebuffer(GL_FRAMEBUFFER, fbo); glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT); return; }
        if (g_last < 0) { g_rng.seed((unsigned)p("seed") + 1u); g_winStart = g_scaleSince = now; }
        g_dt = g_last < 0 ? 1.f / 60 : std::max(1.f / 400, std::min(.1f, (float)(now - g_last)));
        bool gap = g_last >= 0 && now - g_last > .5; g_last = g_now = now;
        if (gap) { g_frames = 0; g_winStart = now; g_slow = 0; }
        ApplySize();
        PumpAudio(played);
        if (g_cur < 0) RandomPreset(0); else if (!g_w) return;
        static projectm_handle shown = nullptr; if (shown != g_pm) { shown = g_pm; if (g_cur >= 0) LoadPreset(g_cur, 0, g_hist.empty()); }
        UpdateBeat();

        projectm_set_fps(g_pm, (int)std::max(20.f, std::min(144.f, g_fps > 5 ? g_fps : p("fps"))));
        projectm_set_frame_time(g_pm, now);
        int w = g_w, h = g_h; if (!Alloc(scene, w, h, F_SCENE)) return;

        // ---- version 2 switched on or off
        bool v2 = V2(), draw = true; static bool was2 = false;
        if (v2 && !neo::g_started) neo::Start();
        if (!v2 && was2) { neo::Reset(); neo::FreeMemory(); if (g_cur >= g_base) LoadPreset(PickRandom(), .5f, true); }
        was2 = v2;
        if (v2)
        {
            auto& n = neo::g_n; n.speed = p("neoSpeed"); n.react = p("neoReact"); n.reflect = p("neoReflect"); n.hue = p("neoHue"); n.hueSpeed = p("neoHueSpeed"); n.amount3d = p("amount3d"); n.relief = p("relief"); n.speed3d = p("speed3d"); n.mode3d = (int)p("mode3d");
            auto& d = neo::g_d; d.now = fmod(now, 100000.0); d.dt = g_dt; d.bass = Q.bassEnv; d.kick = Q.kick * g_vjLevel; d.snare = Q.snare * g_vjLevel; d.drop = Q.drop; d.mid = std::min(1.f, std::max(0.f, (g_mid - .6f) * .6f)); d.treb = std::min(1.f, std::max(0.f, (g_treb - .6f) * .6f)); d.energy = g_bi.energy;
            neo::Drive();
            // behind a Neo scene the preset is only seen in reflections: draw it now and then, or not at all when power is short
            static int nth = 0; if (neo::Covered()) draw = p("neoReflect") > .01f && neo::g_perf[neo::g_shown].level <= 1 && ++nth % 4 == 0;
        }

        // ---- trip layer goes into the feedback picture, so the preset warps and smears it
        int tm = (int)p("tripMode"); if (tm == 4) tm = 1 + ((int)(now / 45)) % 3;
        if (draw && tm >= 1 && tm <= 3 && p("tripAmount") > .001f && pTrip[tm - 1].id && Alloc(trip, w / 3, h / 3, F_LDR))
        {
            glBindVertexArray(g_vao); glDisable(GL_BLEND); Prog& t = pTrip[tm - 1]; Use(t);
            U(t, 0, (float)fmod(now * p("tripSpeed"), 1000.0), g_bass, g_mid, g_treb); U(t, 1, g_beat, (float)fmod(now * .015, 1.0), (float)w / h, p("tripAmount") * .20f);
            Draw(trip);
            glBindVertexArray(0); glViewport(0, 0, w, h); glEnable(GL_BLEND); glBlendEquation(GL_FUNC_ADD); glBlendFunc(GL_ONE, GL_ONE);      // add to the picture, do not replace it
            projectm_opengl_burn_texture(g_pm, trip.tex, 0, 0, w, h);
            glDisable(GL_BLEND);
        }
        if (draw) projectm_opengl_render_frame_fbo(g_pm, scene.fbo);

        glBindVertexArray(g_vao);
        glDisable(GL_BLEND); glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glDisable(GL_SCISSOR_TEST); glDisable(GL_STENCIL_TEST); glColorMask(1, 1, 1, 1);
        for (int i = 0; i < 8; i++) glBindSampler(i, 0);
        const RT* src = v2 ? neo::Process(scene) : &scene;
        GLuint st = Measure(*src, mini, stat, g_stat); ReadBack();
        // a preset that is stuck on black or solid white: move on (never when it was picked by hand)
        static double badSince = 0; bool bad = g_presetAvg < .012f || g_presetAvg > .97f;
        if (!bad || (v2 && neo::g_cur) || g_level < .05f || g_manual || p("lock") > .5f) { badSince = now; if (!bad) g_blackTries = 0; }
        else if (now - badSince > 3 && now - g_presetSince > 3 && g_blackTries < 4) { g_blackTries++; badSince = now; RandomPreset(.5f); }

        const RT* res = src;
        if (p("post") > .5f && pFinal.id)
        {
            bool wb = p("bloom") > .001f, wr = p("rays") > .001f && st, wf = p("flare") > .001f, wd = p("dof") > .001f;
            if (wb || wr || wf)
            {
                Alloc(half_, w / 2, h / 2, F_HDR); Alloc(q1, w / 4, h / 4, F_HDR); Alloc(q2, w / 4, h / 4, F_HDR);
                Use(pBright); U(pBright, 0, .5f / w, .5f / h); U(pBright, 1, p("threshold"), .28f); Tex(0, src->tex); Draw(half_); Copy(half_, q1);
            }
            if (wr)
            {
                Alloc(ray1, w / 4, h / 4, F_HDR); Alloc(ray2, w / 4, h / 4, F_HDR); float len = .25f + .70f * p("raysLength");
                Use(pRays); Tex(1, st); U(pRays, 0, len / 12, .94f); Tex(0, q1.tex); Draw(ray1); U(pRays, 0, len / 144, .99f); Tex(0, ray1.tex); Draw(ray2);
            }
            if (wf)
            {
                Alloc(st1, w / 8, h / 4, F_HDR); Alloc(st2, w / 8, h / 4, F_HDR); float a = std::max(1.f, (float)h / w);
                Use(pStreak); U(pStreak, 0, .0055f * a, 1); Tex(0, q1.tex); Draw(st1); U(pStreak, 0, .024f * a, 0); Tex(0, st1.tex); Draw(st2);
            }
            if (wb) { Alloc(e1, w / 8, h / 8, F_HDR); Alloc(e2, w / 8, h / 8, F_HDR); Blur(q1, q2, 1); Blur(q1, q2, 2); Copy(q1, e1); Blur(e1, e2, 1.5f); Blur(e1, e2, 3); }
            if (wd) { Alloc(dof1, w / 3, h / 3, F_HDR); Alloc(dof2, w / 3, h / 3, F_HDR); Copy(*src, dof1); Blur(dof1, dof2, 1); Blur(dof1, dof2, 1.8f); }

            Alloc(out_, w, h, F_HDR);
            float br = p("beatReact") * g_vjLevel, tt = (float)fmod(now, 1000.0); int mir = (int)p("mirror"); if (mir == 6) mir = Q.mirror;
            float mc = mir >= 3 ? 3.f : (float)mir, seg = mir == 4 ? 8.f : mir == 5 ? 12.f : 6.f; int look = p("lookOnDrops") > .5f ? Q.look : (int)p("look"); if (p("lookOnDrops") > .5f && !look) look = (int)p("look");
            Prog& f = pFinal; Use(f);
            Tex(0, src->tex); Tex(1, q1.tex); Tex(2, e1.tex); Tex(3, ray2.tex); Tex(4, st2.tex); Tex(5, dof1.tex); Tex(6, st);
            U(f, 0, wb ? p("bloom") : 0, p("chroma"), p("vignette"), p("exposure")); U(f, 1, tt, g_beat, p("saturation"), p("grain")); U(f, 2, (float)w / h, 0, br, Q.drop * br);
            U(f, 3, p("punch") * .07f * Q.kick * br, p("shake") * .012f * Q.kick * br * cosf(Q.ang), p("shake") * .012f * Q.kick * br * sinf(Q.ang), p("liquid") * (.35f + Q.bassEnv));
            U(f, 4, mc, seg, tt * p("mirrorSpin") * .5f, p("glitch") * g_vjLevel * std::min(1.f, Q.snare + Q.drop * .8f)); U(f, 5, (float)look, look ? p("lookAmount") : 0);
            U(f, 6, wr ? p("rays") : 0, wf ? p("flare") * (.40f + .35f * Q.kick * br + 1.5f * Q.drop * br) : 0, wd ? p("dof") : 0, p("holo")); U(f, 7, 0, 0, 2.f / w, 2.f / h);
            Draw(out_); res = &out_;

            if (p("echo") > .001f || p("motionBlur") > .001f)
            {
                Alloc(echo[0], w, h, F_HDR); Alloc(echo[1], w, h, F_HDR);
                if (g_echoFresh) { for (RT& r : echo) { glBindFramebuffer(GL_FRAMEBUFFER, r.fbo); glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT); } g_echoFresh = false; }
                int cur = 1 - g_echo; float dec = p("echo") > .001f ? powf(.55f + p("echo") * .4f, g_dt * 60) : 0, mb = p("motionBlur") > .001f ? powf(.25f + .62f * p("motionBlur"), g_dt * 60) : 0;
                Use(pEcho); U(pEcho, 0, dec, p("echoZoom") * g_dt * 60, mb); Tex(0, out_.tex); Tex(1, echo[g_echo].tex); Draw(echo[cur]); g_echo = cur; res = &echo[cur];
            }
            else g_echoFresh = true;
        }
        GLuint so = Measure(*res, miniO, statO, g_statO);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo); glViewport(0, 0, g_sw, g_sh);
        Use(pOut); float bl = p("brightLimit"); U(pOut, 0, bl, (float)fmod(now, 10.0), so && bl < .99f && p("post") > .5f ? 1.f : 0.f); Tex(0, res->tex); Tex(1, so);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glBindVertexArray(0); glActiveTexture(GL_TEXTURE0);

        int key = v2 ? neo::Key() : 0; Govern(key == 0);
        if (v2)
        {
            static double last = 0; neo::Protect((float)(now - last)); last = now;
            if (key && neo::g_perf[key].level == 4 && !g_manual && p("neoQuality") <= 0 && p("lock") < .5f) { if (key <= 15) LoadPreset(PickRandom(), .5f, true); else if (neo::g_over3d > 0) Pick3d(); }     // more than this phone can do smoothly
            static double saved = 0; if (neo::g_perfDirty && now - saved > 8) { saved = now; SavePerf(); }
        }
        std::lock_guard<std::mutex> l(g_smx);
        g_st.preset = g_cur; g_st.bpm = g_active && g_level > .02f && g_bi.confidence > .12f ? g_bi.bpm : 0; g_st.fps = g_fps; g_st.w = w; g_st.h = h; g_st.avg = g_presetAvg; g_st.mirror = Q.mirror; g_st.look = Q.look; g_st.drops = g_drops;
        g_st.scene = v2 ? neo::g_cur : 0; g_st.mode3d = v2 ? neo::Current3d() : 0; g_st.section = Vj() ? g_section : -1; g_st.level = key ? neo::g_perf[key].level : -1; g_st.pending = v2 ? neo::Pending() : 0; g_st.bred = g_cur >= g_base; g_st.liked = std::find(g_liked.begin(), g_liked.end(), g_cur) != g_liked.end(); g_st.votes = g_votes; g_st.likes = (int)g_liked.size(); g_st.nh = key ? std::min(neo::g_cur ? neo::r_neo.w : neo::r_3d.w, neo::g_cur ? neo::r_neo.h : neo::r_3d.h) : 0; g_st.mother = g_mother; g_st.father = g_father;
    }
    Status GetStatus() { std::lock_guard<std::mutex> l(g_smx); return g_st; }
    void Shutdown() { if (g_pm) projectm_destroy(g_pm); g_pm = nullptr; }
}
