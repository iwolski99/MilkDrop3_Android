// neo.inl - Neo scenes and 3D mode (part of engine.cpp). Nothing in here runs or uses memory while version 2 is switched off.
namespace neo
{
    enum { kScenes = 15, kModes = 5, kLevels = 5 };
    struct { float speed, react, reflect, hue, hueSpeed, amount3d, relief, speed3d; int mode3d; } g_n;
    struct { double now; float dt, bass, mid, treb, kick, snare, drop, energy; } g_d;

    struct NProg { GLuint id = 0; GLint n[5], pos, val, ring, sd, port, steps, side; };
    NProg p_scene[16], p_mode[6], p_mix, p_fade, p_poly, p_polyFinal, p_adv, p_splat, p_vort, p_div, p_jac, p_grad, p_fshow, p_ainit, p_astep, p_apt, p_ashow, p_rinit, p_rstep, p_rflow, p_rshow;
    RT r_neo, r_snap, r_3d, r_low, r_low2, r_vel[2], r_dye[2], r_prs[2], r_divg, r_pos[2], r_acc[2], r_blurA, r_blurB, r_lines, r_rd[2], r_mixed, r_mixed2;
    RT* const kAll[] = { &r_neo, &r_snap, &r_3d, &r_low, &r_low2, &r_vel[0], &r_vel[1], &r_dye[0], &r_dye[1], &r_prs[0], &r_prs[1], &r_divg, &r_pos[0], &r_pos[1], &r_acc[0], &r_acc[1], &r_blurA, &r_blurB, &r_lines, &r_rd[0], &r_rd[1], &r_mixed, &r_mixed2 };
    int i_vel = 0, i_dye = 0, i_prs = 0, i_pos = 0, i_acc = 0, i_rd = 0;
    int g_cur = 0, g_shown = 0; float g_fade = 0, g_fadeSpeed = 1, g_snapFade = 1, g_snapSpeed = 1; bool g_haveSnap = false;
    int g_mode3d = 0, g_over3d = -1; float g_fade3d = 0;
    double g_flow = 0, g_flow3d = 0; float g_kick = 0, g_bass = 0, g_mid = 0, g_treb = 0, g_hueNow = 0;
    int g_polyType = 0, g_attrType = 0; bool g_wasDrop = false;
    float g_port = 1, g_steps = 1; GLuint g_vbo = 0, g_vao2 = 0;
    const int kSide = 384;                                   // 384 x 384 = 147,456 particles

    struct Perf { int level = 1, cap = 0; float good = 0; }; Perf g_perf[21]; bool g_perfDirty = false;      // see "keeping the frame rate up"

    // ---------------------------------------------------------------- shaders, compiled on a second thread so the picture never stops
    struct Job { NProg* dst; std::string name, fs, vs; };
    struct Shared { std::mutex mx; std::vector<Job> todo; std::vector<std::pair<NProg*, NProg>> done; std::string err; std::atomic<bool> quit{ false }; std::atomic<int> left{ 0 }; };
    std::shared_ptr<Shared> g_sh; bool g_started = false;

    NProg Build(const Job& j, std::string& err)
    {
        NProg g; auto comp = [&](GLenum t, const std::string& s) { GLuint o = glCreateShader(t); const char* c = s.c_str(); glShaderSource(o, 1, &c, nullptr); glCompileShader(o); GLint ok = 0; glGetShaderiv(o, GL_COMPILE_STATUS, &ok);
            if (!ok) { char b[700]; glGetShaderInfoLog(o, sizeof b, nullptr, b); err += j.name + ": " + b + "\n"; glDeleteShader(o); return (GLuint)0; } return o; };
        GLuint v = comp(GL_VERTEX_SHADER, j.vs.empty() ? kVS : j.vs), f = comp(GL_FRAGMENT_SHADER, j.fs); if (!v || !f) return g;
        g.id = glCreateProgram(); glAttachShader(g.id, v); glAttachShader(g.id, f); glLinkProgram(g.id); glDeleteShader(v); glDeleteShader(f); GLint ok = 0; glGetProgramiv(g.id, GL_LINK_STATUS, &ok);
        if (!ok) { char b[700]; glGetProgramInfoLog(g.id, sizeof b, nullptr, b); err += j.name + ": " + b + "\n"; glDeleteProgram(g.id); g.id = 0; return g; }
        glUseProgram(g.id); auto U = [&](const char* n) { return glGetUniformLocation(g.id, n); };
        for (int i = 0; i < 3; i++) { char n[3] = { 's', (char)('0' + i), 0 }; GLint l = U(n); if (l >= 0) glUniform1i(l, i); }
        for (int i = 0; i < 5; i++) { char n[3] = { 'n', (char)('0' + i), 0 }; g.n[i] = U(n); }
        g.pos = U("pos"); g.val = U("val"); g.ring = U("ring"); g.sd = U("sd"); g.port = U("PORT"); g.steps = U("STEPS"); g.side = U("SIDE"); glUseProgram(0); return g;
    }
    void Start()
    {
        g_started = true; auto sh = std::make_shared<Shared>(); g_sh = sh;
        auto add = [&](NProg& d, const char* n, std::string fs, std::string vs = "") { sh->todo.push_back({ &d, n, fs, vs }); };
        std::string hd = std::string(kHead) + kNeoHead + kNeoDown + kNeoCommon, hu = std::string(kHead) + kNeoHead + kNeoUp + kNeoCommon, d = hd + kDmtCommon, m = hd + kMode3dCommon, ed = kNeoMainDown, eu = kNeoMainUp;
        add(p_mix, "mix", std::string(kHead) + kNeoHead + kNeoMixPS + eu);
        add(p_fade, "fade", std::string(kHead) + "uniform sampler2D s0; uniform vec4 n0; void main() { O = texture(s0, uv) * n0.x; }");
        add(p_mode[1], "3d tunnel", m + kMode3d1 + ed); add(p_scene[5], "hyperbolic", hd + kNeoHyper + ed); add(p_scene[4], "kleinian", hd + kNeoKleinian + ed); add(p_scene[3], "menger", hd + kNeoMenger + ed);
        add(p_mode[2], "3d planet", m + kMode3d2 + ed); add(p_scene[1], "cathedral", hd + kNeoHall + ed); add(p_scene[14], "portals", d + kDmtPortals + ed);
        add(p_poly, "poly", kPolyFS, kPolyVS); add(p_polyFinal, "polyFinal", hu + kNeoPolyFinal + eu);
        add(p_adv, "advect", hu + kFluidAdvect + eu); add(p_splat, "splat", hu + kFluidSplat + eu); add(p_vort, "vort", hu + kFluidVort + eu); add(p_div, "div", hu + kFluidDiv + eu); add(p_jac, "jacobi", hu + kFluidJacobi + eu); add(p_grad, "grad", hu + kFluidGrad + eu); add(p_fshow, "ink", hu + kFluidShow + eu);
        add(p_ainit, "attrInit", hu + kAttrInit + eu); add(p_astep, "attrStep", hu + kAttrStep + eu); add(p_apt, "attrPoint", kAttrFS, kAttrVS); add(p_ashow, "attrShow", hu + kAttrShow + eu);
        add(p_rinit, "coralInit", hu + kRdInit + eu); add(p_rstep, "coralStep", hu + kRdStep + eu); add(p_rflow, "coralFlow", hu + kRdFlow + eu); add(p_rshow, "coralShow", hu + kRdShow + eu);
        add(p_mode[3], "3d room", m + kMode3d3 + ed); add(p_mode[4], "3d hall", m + kMode3d4 + ed); add(p_mode[5], "3d landscape", m + kMode3d5 + ed);
        add(p_scene[13], "flower", d + kDmtFlower + ed); add(p_scene[2], "julia", hd + kNeoJulia + ed); add(p_scene[15], "apollo", d + kDmtApollo + kDmtMain + ed); add(p_scene[12], "lattice", d + kDmtLattice + kDmtMain + ed);
        add(p_scene[11], "gyroid", d + kDmtGyroid + kDmtMain + ed); add(p_scene[10], "palace", d + kDmtPalace + kDmtMain + ed);
        sh->left = (int)sh->todo.size();

        EGLDisplay dp = eglGetCurrentDisplay(); EGLContext cx = eglGetCurrentContext(), c2 = EGL_NO_CONTEXT; EGLSurface sf = EGL_NO_SURFACE;
        const EGLint a[] = { EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, 0x40, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_NONE }, ca[] = { EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE }, pa[] = { EGL_WIDTH, 1, EGL_HEIGHT, 1, EGL_NONE };
        EGLConfig cf; EGLint n = 0;
        if (eglChooseConfig(dp, a, &cf, 1, &n) && n > 0) { c2 = eglCreateContext(dp, cf, cx, ca); if (c2 != EGL_NO_CONTEXT) sf = eglCreatePbufferSurface(dp, cf, pa); }
        if (c2 == EGL_NO_CONTEXT || sf == EGL_NO_SURFACE) { if (c2 != EGL_NO_CONTEXT) eglDestroyContext(dp, c2); return; }      // then Collect() builds them one by one instead
        std::vector<Job> jobs; jobs.swap(sh->todo);
        std::thread([sh, dp, c2, sf, jobs]() {
            if (eglMakeCurrent(dp, sf, sf, c2))
            {
                for (auto& j : jobs) { if (sh->quit) break; std::string e; NProg g = Build(j, e); glFinish(); std::lock_guard<std::mutex> l(sh->mx); sh->done.push_back({ j.dst, g }); sh->err += e; sh->left--; }
                eglMakeCurrent(dp, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
            }
            else { std::lock_guard<std::mutex> l(sh->mx); sh->todo = jobs; }
            eglDestroySurface(dp, sf); eglDestroyContext(dp, c2); eglReleaseThread();
        }).detach();
    }
    void Collect()
    {
        if (!g_sh || g_sh->left < 0) return;
        std::vector<Job> one;
        { std::lock_guard<std::mutex> l(g_sh->mx); for (auto& x : g_sh->done) *x.first = x.second; g_sh->done.clear(); if (!g_sh->err.empty()) { std::lock_guard<std::mutex> s(g_smx); g_st.error += g_sh->err; g_sh->err.clear(); }
          if (!g_sh->todo.empty()) { one.push_back(g_sh->todo.front()); g_sh->todo.erase(g_sh->todo.begin()); } }
        for (auto& j : one) { std::string e; *j.dst = Build(j, e); g_sh->left--; if (!e.empty()) { std::lock_guard<std::mutex> s(g_smx); g_st.error += e; } }
    }
    int Pending() { return g_sh ? std::max(0, (int)g_sh->left) : 0; }
    void Forget()                                            // the GL context is gone, and everything in it
    {
        if (g_sh) g_sh->quit = true; g_sh.reset(); g_started = false;
        for (auto& x : p_scene) x = NProg(); for (auto& x : p_mode) x = NProg();
        for (NProg* x : { &p_mix, &p_fade, &p_poly, &p_polyFinal, &p_adv, &p_splat, &p_vort, &p_div, &p_jac, &p_grad, &p_fshow, &p_ainit, &p_astep, &p_apt, &p_ashow, &p_rinit, &p_rstep, &p_rflow, &p_rshow }) *x = NProg();
        for (RT* r : kAll) *r = RT(); g_vbo = g_vao2 = 0; g_haveSnap = false;
    }
    void FreeMemory() { for (RT* r : kAll) if (r->tex) { glDeleteTextures(1, &r->tex); glDeleteFramebuffers(1, &r->fbo); *r = RT(); } g_haveSnap = false; }

    bool Ready(int s)
    {
        if (s == 6) return p_poly.id && p_polyFinal.id; if (s == 7) return p_adv.id && p_splat.id && p_vort.id && p_div.id && p_jac.id && p_grad.id && p_fshow.id;
        if (s == 8) return p_ainit.id && p_astep.id && p_apt.id && p_ashow.id; if (s == 9) return p_rinit.id && p_rstep.id && p_rflow.id && p_rshow.id;
        return s >= 1 && s <= kScenes && p_scene[s].id;
    }

    // ---------------------------------------------------------------- drawing helpers
    float N[3][4];
    void Common(float aspect, double flow)
    {
        float r = g_n.react; float v[3][4] = { { (float)fmod(flow, 6000.0), g_bass * r, g_mid * r, g_treb * r }, { std::min(1.6f, g_kick * r), g_hueNow, aspect, (float)fmod(g_d.now, 1000.0) }, { g_d.drop * r, g_d.snare * r, g_d.energy, g_n.reflect } };
        memcpy(N, v, sizeof N);
    }
    void On(NProg& g) { glUseProgram(g.id); for (int i = 0; i < 3; i++) if (g.n[i] >= 0) glUniform4fv(g.n[i], 1, N[i]); if (g.port >= 0) glUniform1f(g.port, g_port); if (g.steps >= 0) glUniform1f(g.steps, g_steps); }
    void V(NProg& g, int i, float a, float b = 0, float c = 0, float d = 0) { if (g.n[i] >= 0) glUniform4f(g.n[i], a, b, c, d); }
    void Pass(RT& dst, GLuint a, GLuint b = 0) { Tex(1, a); Tex(2, b); Draw(dst); }
    void Additive(bool on) { if (on) { glEnable(GL_BLEND); glBlendEquation(GL_FUNC_ADD); glBlendFunc(GL_ONE, GL_ONE); } else glDisable(GL_BLEND); }
    void Black(RT& r) { glBindFramebuffer(GL_FRAMEBUFFER, r.fbo); glClearColor(0, 0, 0, 0); glClear(GL_COLOR_BUFFER_BIT); r.fresh = false; }
    void Nearest(RT& r) { glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, r.tex); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST); }

    // ---------------------------------------------------------------- 4D polytopes
    struct V4 { double v[4]; };
    struct Poly { std::vector<V4> verts; std::vector<std::pair<int, int>> edges; double width; };
    Poly g_poly[4];

    double Dot(const V4& a, const V4& b) { double s = 0; for (int i = 0; i < 4; i++) s += a.v[i] * b.v[i]; return s; }
    void Normalise(V4& a) { double l = sqrt(Dot(a, a)); for (double& x : a.v) x /= l; }

    void EdgesByLength(Poly& p)
    {
        double best = -2;     // neighbours on the unit 3-sphere have the largest dot product below 1
        for (size_t i = 1; i < p.verts.size(); i++) { double d = Dot(p.verts[0], p.verts[i]); if (d < 0.9999) best = std::max(best, d); }
        for (int i = 0; i < (int)p.verts.size(); i++)
            for (int j = i + 1; j < (int)p.verts.size(); j++)
                if (fabs(Dot(p.verts[i], p.verts[j]) - best) < 1e-4) p.edges.push_back({ i, j });
    }

    void BuildPolytopes()
    {
        if (!g_poly[0].verts.empty()) return;
        // tesseract
        for (int m = 0; m < 16; m++) { V4 v; for (int k = 0; k < 4; k++) v.v[k] = (m >> k & 1) ? 0.5 : -0.5; g_poly[0].verts.push_back(v); }
        EdgesByLength(g_poly[0]); g_poly[0].width = 0.050;
        // 24-cell
        for (int a = 0; a < 4; a++) for (int b = a + 1; b < 4; b++) for (int m = 0; m < 4; m++)
        { V4 v = {}; v.v[a] = (m & 1) ? 1 : -1; v.v[b] = (m & 2) ? 1 : -1; Normalise(v); g_poly[1].verts.push_back(v); }
        EdgesByLength(g_poly[1]); g_poly[1].width = 0.032;
        // 600-cell
        Poly& c6 = g_poly[2];
        for (int a = 0; a < 4; a++) for (int s = -1; s <= 1; s += 2) { V4 v = {}; v.v[a] = s; c6.verts.push_back(v); }
        for (int m = 0; m < 16; m++) { V4 v; for (int k = 0; k < 4; k++) v.v[k] = (m >> k & 1) ? 0.5 : -0.5; c6.verts.push_back(v); }
        const double ph = (1 + sqrt(5.0)) / 2;
        int perm[4] = { 0, 1, 2, 3 };
        do {
            int inv = 0; for (int i = 0; i < 4; i++) for (int j = i + 1; j < 4; j++) if (perm[i] > perm[j]) inv++;
            if (inv & 1) continue;
            for (int m = 0; m < 8; m++)
            {
                double b[4] = { (m & 1 ? 1 : -1) * ph / 2, (m & 2 ? 1 : -1) * 0.5, (m & 4 ? 1 : -1) / ph / 2, 0 };
                V4 v; for (int i = 0; i < 4; i++) v.v[perm[i]] = b[i];
                c6.verts.push_back(v);
            }
        } while (std::next_permutation(perm, perm + 4));
        EdgesByLength(c6); c6.width = 0.013;
        // 120-cell: one vertex per tetrahedral cell of the 600-cell
        int n = (int)c6.verts.size();
        std::vector<std::vector<char>> adj(n, std::vector<char>(n, 0));
        for (auto& e : c6.edges) adj[e.first][e.second] = adj[e.second][e.first] = 1;
        for (int a = 0; a < n; a++) for (int b = a + 1; b < n; b++) if (adj[a][b])
            for (int c = b + 1; c < n; c++) if (adj[a][c] && adj[b][c])
                for (int d = c + 1; d < n; d++) if (adj[a][d] && adj[b][d] && adj[c][d])
                {
                    V4 v; for (int k = 0; k < 4; k++) v.v[k] = c6.verts[a].v[k] + c6.verts[b].v[k] + c6.verts[c].v[k] + c6.verts[d].v[k];
                    Normalise(v); g_poly[3].verts.push_back(v);
                }
        EdgesByLength(g_poly[3]); g_poly[3].width = 0.010;
    }

    void Hue2(float t, float* c) { const float o[3] = { 0, 0.33f, 0.67f }; for (int i = 0; i < 3; i++) c[i] = 0.5f + 0.5f * cosf(6.28318f * (t + o[i])); }

    struct PV { float x, y, r, g, b, a, u; };
    std::vector<PV> g_pv;
    void DrawPolytope(float aspect)
    {
        const Poly& P = g_poly[g_polyType]; double t = g_flow, an[4] = { t * 0.23, t * 0.31, t * 0.17, t * 0.13 }, c[4], s[4]; for (int i = 0; i < 4; i++) { c[i] = cos(an[i]); s[i] = sin(an[i]); }
        double cam = 3.1 - g_kick * 0.16, zoom = 2.05, tilt = 0.45 * sin(t * 0.11), ct = cos(tilt), st = sin(tilt);
        auto project = [&](const V4& q, double* o)      // rotate in 4D, stereographic to 3D, perspective to 2D
        {
            double x = q.v[0], y = q.v[1], z = q.v[2], w = q.v[3], a, b;
            a = c[0] * x - s[0] * w; b = s[0] * x + c[0] * w; x = a; w = b; a = c[1] * y - s[1] * z; b = s[1] * y + c[1] * z; y = a; z = b;
            a = c[2] * z - s[2] * w; b = s[2] * z + c[2] * w; z = a; w = b; a = c[3] * x - s[3] * y; b = s[3] * x + c[3] * y; x = a; y = b;
            double k = 1.0 / (1.28 - w); x *= k; y *= k; z *= k; a = ct * y - st * z; b = st * y + ct * z; y = a; z = b;
            double iz = 1.0 / std::max(cam + z, 0.25); o[0] = x * iz * zoom; o[1] = y * iz * zoom; o[2] = k * iz; o[3] = cam + z; o[4] = w;
        };
        const int seg = P.edges.size() > 500 ? 5 : 12; g_pv.clear(); float hue = g_hueNow;
        for (auto& e : P.edges)
        {
            const V4 &A = P.verts[e.first], &B = P.verts[e.second]; double px = 0, py = 0, pw = 0; float pc[3] = {}, pa = 0; bool have = false;
            for (int i = 0; i <= seg; i++)
            {
                double f = (double)i / seg; V4 q; for (int k = 0; k < 4; k++) q.v[k] = A.v[k] + (B.v[k] - A.v[k]) * f; Normalise(q);
                double o[5]; project(q, o); double wd = std::min(0.075, P.width * o[2] * 3.2 * (1 + 0.5 * g_kick)); float col[3]; Hue2(hue + (float)o[4] * 0.32f + 0.1f, col);
                float al = (float)std::min(1.0, 1.5 / (o[3] * o[3]) * 1.6) * (float)(0.60 + 0.55 * g_mid + 0.5 * g_kick) * (P.edges.size() < 100 ? 1.6f : 1.0f);
                double wave = exp(-fabs(o[4] - (2.4 * fmod(g_d.now * 0.55, 1.0) - 1.2)) * 7); al = (float)std::min(1.0, al * (0.55 + 1.1 * wave * (0.4 + g_bass)));
                if (have && o[3] > 0.3)
                {
                    double dx = o[0] - px, dy = o[1] - py, l = sqrt(dx * dx + dy * dy);
                    if (l > 1e-6)
                    {
                        double nx = -dy / l, ny = dx / l;
                        auto put = [&](double x, double y, double w, double sg, const float* cc, float a) { g_pv.push_back({ (float)((x + nx * w * sg) / aspect / g_port), (float)((y + ny * w * sg) / g_port), cc[0], cc[1], cc[2], a, (float)sg }); };
                        put(px, py, pw, -1, pc, pa); put(px, py, pw, 1, pc, pa); put(o[0], o[1], wd, -1, col, al); put(o[0], o[1], wd, -1, col, al); put(px, py, pw, 1, pc, pa); put(o[0], o[1], wd, 1, col, al);
                    }
                }
                px = o[0]; py = o[1]; pw = wd; memcpy(pc, col, sizeof pc); pa = al; have = o[3] > 0.3;
            }
        }
        if (!g_vbo) { glGenBuffers(1, &g_vbo); glGenVertexArrays(1, &g_vao2); glBindVertexArray(g_vao2); glBindBuffer(GL_ARRAY_BUFFER, g_vbo); for (int i = 0; i < 3; i++) glEnableVertexAttribArray(i);
            glVertexAttribPointer(0, 2, GL_FLOAT, 0, sizeof(PV), (void*)0); glVertexAttribPointer(1, 4, GL_FLOAT, 0, sizeof(PV), (void*)8); glVertexAttribPointer(2, 1, GL_FLOAT, 0, sizeof(PV), (void*)24); }
        glBindVertexArray(g_vao2); glBindBuffer(GL_ARRAY_BUFFER, g_vbo); glBufferData(GL_ARRAY_BUFFER, g_pv.size() * sizeof(PV), g_pv.data(), GL_STREAM_DRAW);
        glUseProgram(p_poly.id); Additive(true); glDrawArrays(GL_TRIANGLES, 0, (GLsizei)g_pv.size()); Additive(false); glBindBuffer(GL_ARRAY_BUFFER, 0); glBindVertexArray(g_vao);
    }

    // ---------------------------------------------------------------- fluid
    void Fit(int shortSide, float aspect, int& w, int& h) { if (aspect >= 1) { h = shortSide; w = (int)(shortSide * aspect); } else { w = shortSide; h = (int)(shortSide / aspect); } }
    bool Fluid(RT& out, float aspect)
    {
        int gw, gh, dw, dh; Fit(144, aspect, gw, gh); Fit(480, aspect, dw, dh);
        bool ok = Alloc(r_divg, gw, gh, F_STAT); for (int i = 0; i < 2; i++) ok = ok && Alloc(r_vel[i], gw, gh, F_STAT) && Alloc(r_prs[i], gw, gh, F_STAT) && Alloc(r_dye[i], dw, dh, F_STAT);
        if (!ok || !g_halfOk) return false;
        for (int i = 0; i < 2; i++) for (RT* r : { &r_vel[i], &r_prs[i], &r_dye[i] }) if (r->fresh) Black(*r);
        float dt = std::min(.033f, std::max(.002f, g_d.dt)) * (.4f + .6f * g_n.speed), r = g_n.react, t = (float)fmod(g_flow, 6000.0);
        On(p_adv); V(p_adv, 3, dt, powf(.72f, dt)); Pass(r_vel[1 - i_vel], r_vel[i_vel].tex, r_vel[i_vel].tex); i_vel = 1 - i_vel;
        float pos[6][4], fv[6][4], dv[6][4], force = (1.2f + 7 * g_bass * r + 9 * g_kick * r) * dt * 1.6f, ink = (.55f + 2.2f * g_mid * r + 4.5f * g_kick * r) * dt;
        for (int i = 0; i < 6; i++)
        {
            float a = t * (.33f + .05f * i) + i * 1.0472f, b = t * (.41f - .03f * i) + i * 2.1f, x = .5f + .34f * cosf(a) * (.7f + .3f * sinf(t * .13f + i)), y = .5f + .34f * sinf(b);
            pos[i][0] = x; pos[i][1] = y; pos[i][2] = (.0035f + .003f * g_bass) * std::min(1.f, aspect); pos[i][3] = 0; float vx = -sinf(a), vy = cosf(b), l = sqrtf(vx * vx + vy * vy) + .01f;
            fv[i][0] = vx / l * force; fv[i][1] = vy / l * force; fv[i][2] = fv[i][3] = 0; float c[3]; Hue2(g_hueNow + i * .17f + t * .013f, c); for (int k = 0; k < 3; k++) dv[i][k] = c[k] * c[k] * ink * 2.2f; dv[i][3] = 0;
        }
        On(p_splat); glUniform4fv(p_splat.pos, 6, pos[0]); glUniform4fv(p_splat.val, 6, fv[0]); glUniform4f(p_splat.ring, .5f + .18f * sinf(t * .21f), .5f + .14f * cosf(t * .27f), .035f * std::min(1.f, aspect), (g_kick * 5 * r + g_d.drop * 16 * r) * dt);
        Pass(r_vel[1 - i_vel], 0, r_vel[i_vel].tex); i_vel = 1 - i_vel;
        On(p_vort); V(p_vort, 3, 1.f / gw, 1.f / gh, dt, 9 + 10 * g_treb * r); Pass(r_vel[1 - i_vel], r_vel[i_vel].tex); i_vel = 1 - i_vel;
        On(p_div); V(p_div, 3, 1.f / gw, 1.f / gh); Pass(r_divg, r_vel[i_vel].tex);
        On(p_jac); V(p_jac, 3, 1.f / gw, 1.f / gh); for (int i = 0; i < 14; i++) { Pass(r_prs[1 - i_prs], r_prs[i_prs].tex, r_divg.tex); i_prs = 1 - i_prs; }
        On(p_grad); V(p_grad, 3, 1.f / gw, 1.f / gh); Pass(r_vel[1 - i_vel], r_vel[i_vel].tex, r_prs[i_prs].tex); i_vel = 1 - i_vel;
        On(p_adv); V(p_adv, 3, dt, powf(.62f, dt)); Pass(r_dye[1 - i_dye], r_vel[i_vel].tex, r_dye[i_dye].tex); i_dye = 1 - i_dye;
        On(p_splat); glUniform4fv(p_splat.pos, 6, pos[0]); glUniform4fv(p_splat.val, 6, dv[0]); glUniform4f(p_splat.ring, .5f, .5f, .01f, 0); Pass(r_dye[1 - i_dye], 0, r_dye[i_dye].tex); i_dye = 1 - i_dye;
        On(p_fshow); V(p_fshow, 3, 1.f / dw, 1.f / dh); Pass(out, r_dye[i_dye].tex); return true;
    }

    // ---------------------------------------------------------------- attractors
    bool Attractor(RT& out, float aspect)
    {
        bool f1 = !r_pos[0].tex; if (!Alloc(r_pos[0], kSide, kSide, F_F32) || !Alloc(r_pos[1], kSide, kSide, F_F32) || !g_f32Ok) return false; if (f1) { Nearest(r_pos[0]); Nearest(r_pos[1]); }
        if (!Alloc(r_acc[0], out.w, out.h, F_STAT) || !Alloc(r_acc[1], out.w, out.h, F_STAT) || !Alloc(r_blurA, out.w / 4, out.h / 4, F_HDR) || !Alloc(r_blurB, out.w / 4, out.h / 4, F_HDR)) return false;
        for (RT& a : r_acc) if (a.fresh) Black(a);
        static const float kStep[4] = { .050f, .030f, .055f, .028f }, kScale[4] = { .036f, .66f, .245f, .092f }, kSpeed[4] = { .055f, .42f, .42f, .075f }; float seed = (float)fmod(g_d.now * 7.13, 100.0);
        if (r_pos[i_pos].fresh) { On(p_ainit); V(p_ainit, 3, seed, g_attrType == 0 ? 20.f : g_attrType == 1 ? 1.2f : 4.f); Pass(r_pos[i_pos], 0); r_pos[0].fresh = r_pos[1].fresh = false; }
        float frames = std::min(2.f, std::max(.25f, g_d.dt * 60)), dt = kStep[g_attrType] * frames * (.35f + .65f * g_n.speed) * (.55f + g_n.react * (.5f * g_bass + .9f * g_kick));
        On(p_astep); V(p_astep, 3, (float)g_attrType, dt, seed, (float)sin(g_flow * .21) * .5f); Pass(r_pos[1 - i_pos], r_pos[i_pos].tex); i_pos = 1 - i_pos;
        // fade the last frames, then add every particle
        glUseProgram(p_fade.id); V(p_fade, 0, powf(.80f, frames)); Tex(0, r_acc[i_acc].tex); Draw(r_acc[1 - i_acc]); i_acc = 1 - i_acc;
        double a = g_flow * .20, b = .35 + .35 * sin(g_flow * .13); float ca = (float)cos(a), sa = (float)sin(a), cb = (float)cos(b), sb = (float)sin(b); NProg& q = p_apt; glUseProgram(q.id);
        float shortS = (float)std::min(out.w, out.h), br = std::min(.16f, .018f * (720.f * 1280.f) / (shortS * shortS * 1.78f) * (262144.f / (kSide * kSide)) * (.7f + .8f * g_kick * g_n.react));
        V(q, 0, ca, sa, 0, kScale[g_attrType] * (1 + .05f * g_kick)); V(q, 1, sa * sb, -ca * sb, cb, aspect); V(q, 2, -sa * cb, ca * cb, sb, 2.45f - .22f * g_kick); V(q, 3, std::max(1.f, shortS / 720) * .75f, g_hueNow, 0, kSpeed[g_attrType]); V(q, 4, br);
        glUniform1f(q.port, g_port); glUniform1f(q.side, (float)kSide); Tex(0, r_pos[i_pos].tex); glBindFramebuffer(GL_FRAMEBUFFER, r_acc[i_acc].fbo); glViewport(0, 0, out.w, out.h); Additive(true); glDrawArrays(GL_POINTS, 0, kSide * kSide); Additive(false);
        Copy(r_acc[i_acc], r_blurA); Blur(r_blurA, r_blurB, 1); Blur(r_blurA, r_blurB, 2.2f); return true;
    }

    // ---------------------------------------------------------------- reaction-diffusion
    bool Coral(RT& out, float aspect)
    {
        int w, h; Fit(400, aspect, w, h); if (!Alloc(r_rd[0], w, h, F_RG32) || !Alloc(r_rd[1], w, h, F_RG32) || !g_rgOk) return false;
        if (r_rd[i_rd].fresh) { On(p_rinit); V(p_rinit, 3, (float)fmod(g_d.now, 50.0)); Pass(r_rd[i_rd], 0); r_rd[0].fresh = r_rd[1].fresh = false; }
        float frames = std::min(2.f, std::max(.2f, g_d.dt * 60)) * (.3f + .7f * g_n.speed); static float sd[4][4]; static int nx = 0; static float pk = 0; for (auto& q : sd) q[3] = 0;
        if (g_kick > pk + .25f) { double a = g_d.now * 12.9; float* q = sd[nx++ & 3]; q[0] = .5f + .40f * (float)sin(a); q[1] = .5f + .38f * (float)cos(a * 1.7); q[2] = (.015f + .05f * g_bass) * std::min(1.f, aspect * 1.3f); q[3] = .55f; if (g_d.drop > .8f) { q[0] = q[1] = .5f; q[2] = .26f * std::min(1.f, aspect * 1.3f); } }
        pk = g_kick;
        On(p_rflow); glUniform4fv(p_rflow.sd, 4, sd[0]); V(p_rflow, 3, frames * (.0006f + .0016f * g_kick * g_n.react), frames * .0016f * (float)sin(g_flow * .09)); Pass(r_rd[1 - i_rd], r_rd[i_rd].tex); i_rd = 1 - i_rd;
        int steps = std::max(2, std::min((int)(9 * frames * g_steps + .5f), 14)); On(p_rstep); V(p_rstep, 3, 1.f / w, 1.f / h, .0035f * g_bass * g_n.react, -.0006f * g_treb * g_n.react);
        for (int i = 0; i < steps; i++) { Pass(r_rd[1 - i_rd], r_rd[i_rd].tex); i_rd = 1 - i_rd; }
        On(p_rshow); V(p_rshow, 3, 1.f / w, 1.f / h); Pass(out, r_rd[i_rd].tex); return true;
    }

    // Camera for the hyperbolic scene: an isometry of the disk, z -> (a z + b) / (conj(b) z + conj(a)).
    // Every frame it is pulled back into the central tile by a symmetry of the tiling, so it can travel forever.
    void HyperCamera(int who, double P, double Q, bool band, float* out)
    {
        typedef std::complex<double> C;
        static C sa[2] = { C(1, 0), C(1, 0) }, sb[2]; static double skey[2], slast[2];      // one per scene, so a crossfade cannot mix them up
        C &a = sa[who], &b = sb[who]; double &key = skey[who], &last = slast[who];
        double k = P * 100 + Q + (band ? 0.5 : 0);
        if (k != key) { key = k; a = 1; b = 0; last = g_flow; }
        double step = std::min(0.2, g_flow - last) * (band ? 0.85 : 0.42); last = g_flow;
        double turn = band ? 0 : step * 0.35;
        C ta = std::polar(cosh(step / 2), turn / 2), tb = std::polar(sinh(step / 2), turn / 2);      // forward along the view
        C na = a * ta + b * std::conj(tb), nb = a * tb + b * std::conj(ta); a = na; b = nb;
        double cp = cos(3.14159265358979 / Q), sp = sin(3.14159265358979 / P), kk = 1 / sqrt(cp * cp - sp * sp), cx = cp * kk, r = sp * kk, seg = 6.28318530717959 / P;
        for (int i = 0; i < 24; i++)
        {
            C c = b / std::conj(a);
            double n = floor(std::arg(c) / seg + 0.5);
            if (n != 0) { C h = std::polar(1.0, -n * seg / 2); a = h * a; b = h * b; c = b / std::conj(a); }
            if (std::abs(c - cx) >= r) break;
            C ga(0, cx / r), gb(0, -1 / r);                                    // mirror in the tile edge + reflection = orientation kept
            na = ga * a + gb * std::conj(b); nb = ga * b + gb * std::conj(a); a = na; b = nb;
        }
        double det = sqrt(std::max(1e-9, std::norm(a) - std::norm(b))); a /= det; b /= det;
        out[0] = (float)a.real(); out[1] = (float)a.imag(); out[2] = (float)b.real(); out[3] = (float)b.imag();
    }

    // round things must fit the short side of the screen; fly-throughs only need a somewhat wider view
    float Port(float aspect, bool round) { float a = std::min(1.f, aspect); return round ? 1 / a : 1 / sqrtf(a); }

    bool RenderScene(int id, RT& preset, RT& out)
    {
        float aspect = (float)out.w / out.h; Common(aspect, g_flow); g_port = Port(aspect, id == 2 || id == 5 || id == 6 || id == 8 || id == 13 || id == 14); Tex(0, preset.tex);
        if (id <= 5 || id >= 10)
        {
            NProg& g = p_scene[id]; if (!g.id) return false; float m[4]; int k = 0; bool band = false; static const float kPQ[5][2] = { { 7, 3 }, { 5, 4 }, { 8, 3 }, { 6, 4 }, { 4, 6 } };
            if (id == 5 || id == 14) { int n = (int)(g_flow / 28.0) + (id == 14 ? 3 : 0); k = n % 5; band = (n & 1) != 0; HyperCamera(id == 14, kPQ[k][0], kPQ[k][1], band, m); }
            On(g); if (id == 5 || id == 14) { V(g, 4, m[0], m[1], m[2], m[3]); V(g, 3, kPQ[k][0], kPQ[k][1], band ? 1.f : 0.f); }
            Draw(out); return true;
        }
        if (id == 6)
        {
            BuildPolytopes(); if (!Ready(6) || !Alloc(r_lines, out.w, out.h, F_STAT) || !Alloc(r_blurA, out.w / 4, out.h / 4, F_HDR) || !Alloc(r_blurB, out.w / 4, out.h / 4, F_HDR)) return false;
            Black(r_lines); glViewport(0, 0, r_lines.w, r_lines.h); DrawPolytope(aspect); Copy(r_lines, r_blurA); Blur(r_blurA, r_blurB, 1); Blur(r_blurA, r_blurB, 2.5f);
            On(p_polyFinal); Tex(0, preset.tex); Pass(out, r_lines.tex, r_blurA.tex); return true;
        }
        if (id == 7) return Ready(7) && Fluid(out, aspect);
        if (id == 8) { if (!Ready(8) || !p_fade.id || !Attractor(out, aspect)) return false; On(p_ashow); Tex(0, preset.tex); Pass(out, r_acc[i_acc].tex, r_blurA.tex); return true; }
        return id == 9 && Ready(9) && Coral(out, aspect);
    }
    void Mix(const RT& a, const RT& b, RT& out, float k) { glUseProgram(p_mix.id); V(p_mix, 0, k, 1); Tex(0, a.tex); Tex(1, b.tex); Draw(out); }

    // ---------------------------------------------------------------- keeping the frame rate up: every scene remembers what this phone can handle
    // level 0: sharpest ... 3: fewest steps, 4: too heavy, automatic changes leave it out
    int g_perfKey = 0; float g_perfAge = 0, g_fpsT = 0; int g_fpsN = 0;
    int Key() { return g_cur && g_fade > 0 ? g_shown : g_mode3d ? 15 + g_mode3d : 0; }
    void LevelSize(int key, int w, int h, int& nw, int& nh)
    {
        int s = std::min(w, h); float want = p("neoQuality"); int lv = std::min(3, g_perf[key].level);
        if (want <= 0) { static const float kPx[4] = { 720, 630, 540, 540 }; want = kPx[lv]; g_steps = lv == 3 ? .72f : lv == 2 ? .9f : 1; } else g_steps = 1;
        float q = std::min(1.f, want / s); nw = std::max(64, (int)(w * q)); nh = std::max(64, (int)(h * q));
    }
    void Protect(float realDt)
    {
        int key = Key(); if (key != g_perfKey) { g_perfKey = key; g_perfAge = 0; g_fpsT = 0; g_fpsN = 0; }
        if (!key) return; g_perfAge += realDt; if (g_perfAge < 1.5f || realDt > .4f) { g_fpsT = 0; g_fpsN = 0; return; }
        g_fpsT += realDt; g_fpsN++; if (g_fpsT < 1.2f) return;
        float fps = g_fpsN / g_fpsT, target = std::min(60.f, p("fps")); g_fpsT = 0; g_fpsN = 0; Perf& q = g_perf[key];
        if (p("neoQuality") > 0) return;                    // fixed by hand: leave it alone
        if (fps < target * .87f) { q.cap = std::max(q.cap, std::min(3, q.level + 1)); q.good = 0; if (q.level < 4) { q.level += (fps < target * .6f && q.level < 3) ? 2 : 1; if (q.level > 4) q.level = 4; g_perfDirty = true; } g_perfAge = .5f; }
        else if (fps > target * .96f) { q.good += 1.2f; if (q.level == 4) { q.level = 3; g_perfDirty = true; } if (q.good > 6 && q.level > q.cap) { q.level--; q.good = 0; g_perfAge = .5f; g_perfDirty = true; } }
    }

    // ---------------------------------------------------------------- control
    void Go(int scene, float fade)
    {
        if (scene < 0 || scene > kScenes || scene == g_cur) return; float sp = fade > .02f ? 1 / fade : 1000.f; g_cur = scene; g_fadeSpeed = sp; if (!scene) return;
        if (g_shown && g_shown != scene && g_fade > .01f && r_neo.tex) { g_snapFade = 0; g_snapSpeed = sp; g_haveSnap = false; } else g_snapFade = 1;
        g_shown = scene; if (scene == 6) g_polyType = (g_polyType + 1) % 4; if (scene == 8) { g_attrType = (g_attrType + 1) % 4; r_pos[0].fresh = r_pos[1].fresh = true; }
    }
    int Current3d() { int m = g_n.mode3d; if (m > kModes || (m == 0 && g_over3d > 0)) m = g_over3d > 0 ? g_over3d : (g_n.mode3d && g_perf[16].level < 4 ? 1 : 0); return m; }
    void Reset() { g_cur = g_shown = 0; g_fade = g_fade3d = 0; g_mode3d = 0; g_over3d = -1; g_snapFade = 1; g_haveSnap = false; }

    void Drive()
    {
        float dt = g_d.dt; auto ease = [dt](float& v, float t, float up, float dn) { v += (t - v) * (1 - expf(-dt * (t > v ? up : dn))); };
        ease(g_kick, g_d.kick, 45, 30); ease(g_bass, g_d.bass, 10, 3.5f); ease(g_mid, g_d.mid, 9, 4); ease(g_treb, g_d.treb, 12, 6);
        double push = .55 + g_n.react * (.55 * g_bass + .5 * g_kick + .8 * g_d.drop); g_flow += dt * g_n.speed * push; g_flow3d += dt * g_n.speed3d * push * 1.15; g_hueNow = (float)fmod(g_n.hue + g_d.now * .02 * g_n.hueSpeed + 10, 1.0);
        bool drop = g_d.drop > .9f; if (drop && !g_wasDrop) { if (g_shown == 6) g_polyType = (g_polyType + 1) % 4; if (g_shown == 8) { g_attrType = (g_attrType + 1) % 4; r_pos[0].fresh = r_pos[1].fresh = true; } } g_wasDrop = drop;
        if (g_cur && !Ready(g_shown)) g_fade = 0; else if (g_cur) g_fade = std::min(1.f, g_fade + dt * g_fadeSpeed); else g_fade = std::max(0.f, g_fade - dt * g_fadeSpeed);
        g_snapFade = std::min(1.f, g_snapFade + dt * g_snapSpeed); int want = Current3d();
        if (want == g_mode3d && want) g_fade3d = std::min(1.f, g_fade3d + dt * 1.6f); else { g_fade3d = std::max(0.f, g_fade3d - dt * 3); if (g_fade3d <= 0) g_mode3d = want; }
    }
    bool Covered() { return g_cur && g_fade >= 1 && Ready(g_shown); }

    // Returns the picture to use from here on: the preset itself, or the Neo / 3D version of it.
    RT* Process(RT& scene)
    {
        Collect(); if (!p_mix.id) return &scene; RT* cur = &scene; int w = scene.w, h = scene.h, nw, nh;
        float a3 = g_fade3d * g_n.amount3d;
        if (g_mode3d && p_mode[g_mode3d].id && a3 > .003f && !Covered())
        {
            LevelSize(15 + g_mode3d, w, h, nw, nh);
            if (Alloc(r_3d, nw, nh, F_HDR) && Alloc(r_low, w / 6, h / 6, F_HDR) && Alloc(r_low2, w / 6, h / 6, F_HDR) && Alloc(r_mixed, w, h, F_HDR))
            {
                Copy(scene, r_low); Blur(r_low, r_low2, 1); Blur(r_low, r_low2, 1.8f); float asp = (float)nw / nh; Common(asp, g_flow3d); g_port = Port(asp, g_mode3d == 2);
                NProg& g = p_mode[g_mode3d]; On(g); V(g, 3, (float)fmod(g_flow3d, 4000.0), g_n.relief); Tex(0, scene.tex); Pass(r_3d, r_low.tex); Mix(scene, r_3d, r_mixed, a3); cur = &r_mixed;
            }
        }
        if (g_fade > 0 && g_shown)
        {
            LevelSize(g_shown, w, h, nw, nh);
            if (g_snapFade < 1 && !g_haveSnap) { if (r_neo.tex && Alloc(r_snap, nw, nh, F_HDR)) { Copy(r_neo, r_snap); g_haveSnap = true; } else g_snapFade = 1; }
            if (Alloc(r_neo, nw, nh, F_HDR) && RenderScene(g_shown, scene, r_neo))
            {
                RT* src = &r_neo;
                if (g_snapFade < 1 && g_haveSnap && Alloc(r_3d, nw, nh, F_HDR)) { Mix(r_snap, r_neo, r_3d, g_snapFade); src = &r_3d; }
                if (g_fade >= 1) cur = src;                 // fully covered: no need for another pass
                else { RT& to = cur == &r_mixed ? r_mixed2 : r_mixed; if (Alloc(to, w, h, F_HDR)) { Mix(*cur, *src, to, g_fade); cur = &to; } }
            }
        }
        else if (!g_cur) g_shown = 0;
        if (g_snapFade >= 1) g_haveSnap = false;
        return cur;
    }
}
