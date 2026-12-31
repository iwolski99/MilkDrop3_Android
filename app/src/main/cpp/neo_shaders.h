// neo_shaders.h - GLSL ES 3.00 versions of the Neo scenes and 3D mode, converted from the PC version by script.
#pragma once
static const char* kNeoHead = R"GLSL(#define float2 vec2
#define float3 vec3
#define float4 vec4
#define frac fract
#define lerp mix
#define saturate(x) clamp(x, 0.0, 1.0)
#define atan2(a, b) atan(a, b)
#define tex2D(s, u) texture(s, u)
uniform sampler2D s0, s1, s2; uniform float PORT, STEPS;
)GLSL";
// scenes work with y pointing down, like the PC version
static const char* kNeoDown = R"GLSL(vec4 tex2Dlod(sampler2D s, vec4 c) { return textureLod(s, vec2(c.x, 1.0 - c.y), 0.0); }
)GLSL";
static const char* kNeoUp = R"GLSL(vec4 tex2Dlod(sampler2D s, vec4 c) { return textureLod(s, c.xy, 0.0); }
)GLSL";
static const char* kNeoMainDown = R"GLSL(void main() { O = mainI(vec2(uv.x, 1.0 - uv.y)); }
)GLSL";
static const char* kNeoMainUp = R"GLSL(void main() { O = mainI(uv); }
)GLSL";
static const char* kNeoCommon = R"GLSL(
uniform vec4 n0;
uniform vec4 n1;
uniform vec4 n2;
uniform vec4 n3;

#define T n0.x
#define BASS n0.y
#define MID n0.z
#define TREB n0.w
#define KICK n1.x
#define HUE n1.y
#define ASPECT n1.z
#define RT_ n1.w
#define DROP n2.x
#define SNARE n2.y
#define ENERGY n2.z
#define PMIX n2.w
float3 pal(float t) { return 0.5 + 0.5 * cos(6.28318 * (t + float3(0.0, 0.33, 0.67))); }
float2 rot(float2 p, float a) { float c = cos(a), s = sin(a); return float2(c * p.x - s * p.y, s * p.x + c * p.y); }
float3 mod3(float3 x, float y) { return x - y * floor(x / y); }
float3 preset(float2 uv) { return saturate(tex2Dlod(s0, float4(uv, 0.0, 0.0)).rgb); }
float2 mirr(float2 uv) { return 1.0 - abs(frac(uv * 0.5) * 2.0 - 1.0); }
float3 envr(float3 rd) {
  float3 c = lerp(float3(0.006, 0.006, 0.018), pal(HUE + 0.55 + rd.y * 0.15) * 0.10, saturate(rd.y * 0.5 + 0.5));
  return c + preset(mirr(rd.xy * 0.45 + 0.5)) * PMIX;
}
float3 cam(float2 uv, float3 ro, float3 ta, float zoom, float roll) {
  float2 p = (uv - 0.5) * float2(ASPECT, -1.0) * 2.0 * PORT;
  p = rot(p, roll);
  float3 f = normalize(ta - ro);
  float3 r = normalize(cross(float3(0.0, 1.0, 0.0001), f));
  float3 u = cross(f, r);
  return normalize(p.x * r + p.y * u + zoom * f);
}
float3 finish(float3 c) { c = max(c, 0.0) * 1.65; return c / (1.0 + max(c.r, max(c.g, c.b)) * 0.45); }
)GLSL";
static const char* kNeoHall = R"GLSL(
float2 path(float z) { return float2(0.12 * sin(z * 0.6), 0.12 * cos(z * 0.47)); }
float map(float3 p, out float4 trap) {
  float2 off = p.xy - path(p.z);
  float3 c = float3(0.92, 0.905, 0.92); float s = 1.0; trap = vec4(9.0);
  p -= 4.0 * c * floor(p / (4.0 * c) + 0.5);
  float R0 = 1.0 + 0.06 * sin(T * 0.11) + KICK * 0.010;
  for (int i_ = 0; i_ < 7; ++i_) { float i = float(i_);
    p = 2.0 * clamp(p, -c, c) - p;
    float r2 = dot(p, p);
    trap = min(trap, float4(abs(p), r2));
    float k = max(R0 / r2, 1.0); p *= k; s *= k;
  }
  float r = length(p.xy);
  float d = max(r - 0.928, abs(r * p.z) / length(p)) / s;
  return max(d, 0.17 - length(off));
}
vec4 mainI(vec2 uv) {
  float2 sc = (uv - 0.5) * float2(ASPECT, 1.0);
  float z = T * 0.42;
  float3 ro = float3(path(z), z), ta = float3(path(z + 0.8), z + 0.8);
  float3 rd = cam(uv, ro, ta, 0.95 - KICK * 0.10, T * 0.08);
  float t = 0.02, st = 0.0, hit = 0.0; vec4 tr = vec4(1.0);
  for (int i_ = 0; i_ < int(110.0 * STEPS); ++i_) { float i = float(i_);
    float d = map(ro + rd * t, tr); st = i;
    if (d < 0.0008 + 0.0014 * t) { hit = 1.0; break; }
    t += d * 0.85;
    if (t > 13.0) break;
  }
  float3 fogc = pal(HUE + 0.62 + T * 0.012) * (0.06 + BASS * 0.05 + DROP * 0.25);
  float3 col = fogc;
  if (hit > 0.5) {
    float4 tk = tr, u4; float3 p = ro + rd * t; float2 e = float2(1.0, -1.0) * (0.0012 + 0.0022 * t);
    float3 n = normalize(e.xyy * map(p + e.xyy, u4) + e.yyx * map(p + e.yyx, u4) + e.yxy * map(p + e.yxy, u4) + e.xxx * map(p + e.xxx, u4) + 1e-7);
    float nv = saturate(-dot(n, rd)), ao = saturate(1.06 - st / 112.0); ao *= ao;
    float ring = sqrt(tk.w), k = p.z * 0.09;
    float3 a = pal(HUE + k + ring * 0.55), b = pal(HUE + k + 0.38 + tk.z * 0.9), c3 = pal(HUE + k + 0.70 + tk.x * 1.1);
    float3 base = a * 0.55 + b * 0.40 * smoothstep(0.05, 0.6, tk.y) + c3 * 0.40 * smoothstep(0.5, 0.0, tk.x);
    base = max(lerp(dot(base, float3(0.3, 0.55, 0.15)) * float3(1.0, 1.0, 1.0), base, 1.55), 0.0);
    float vein = exp(-abs(frac(ring * 5.0 - RT_ * 0.35) - 0.5) * 13.0);           // light crawling along the carving
    float wave = exp(-abs(frac((p.z - z) * 0.20 - RT_ * 0.4) - 0.5) * 15.0);
    float3 film = 0.55 + 0.45 * cos(6.28318 * ((nv * 1.1 + k * 2.0) * float3(1.0, 1.18, 1.36) + HUE));
    col = base * (0.35 + 0.95 * nv) * (0.85 + wave * 0.9 + KICK * 0.5) * ao;
    col += pal(HUE + k + ring * 0.4 + 0.2) * vein * (0.22 + KICK * 0.45 + TREB * 0.2) * ao;
    col += film * 0.40 * pow(1.0 - nv, 3.0) * ao;
    col += film * pow(saturate(dot(reflect(rd, n), normalize(float3(0.3, 0.7, 0.6)))), 24.0) * 0.45 * ao;
    col += envr(reflect(rd, n)) * 0.5 * ao;
    col = lerp(fogc, col, exp(-t * t * 0.016));
  }
  col += pal(HUE + 0.12) * exp(-dot(sc, sc) * 30.0) * (0.05 + KICK * 0.10 + DROP * 0.4);
  return float4(finish(col), saturate(t / 13.0 * 1.3));
}
)GLSL";
static const char* kNeoJulia = R"GLSL(
float4 JC() {
  float3 d = normalize(float3(0.55 * sin(T * 0.09), 0.55 * cos(T * 0.07), 0.85));
  return float4(-0.20 + 0.09 * sin(T * 0.11), d * (0.68 + 0.045 * sin(T * 0.083 + 1.0) + KICK * 0.008));
}
float map(float3 p, float4 c, out float4 trap) {
  float4 z = float4(p, 0.12 * sin(T * 0.23));
  float md = 1.0, mz = dot(z, z); trap = float4(abs(z.xyz), mz);
  for (int i_ = 0; i_ < 9; ++i_) { float i = float(i_);
    md *= 4.0 * mz;
    z = float4(z.x * z.x - dot(z.yzw, z.yzw), 2.0 * z.x * z.yzw) + c;
    mz = dot(z, z);
    trap = min(trap, float4(abs(z.xyz), mz));
    if (mz > 200.0) break;
  }
  // cut the set open, so you see the chambers inside
  float3 cd = normalize(float3(sin(T * 0.2), 0.8, cos(T * 0.2)));
  return max(0.25 * sqrt(mz / md) * log(mz), dot(p, cd) - 0.10 - 0.25 * sin(T * 0.17));
}
vec4 mainI(vec2 uv) {
  float4 c = JC();
  float an = T * 0.2;
  float3 ro = 1.95 * float3(cos(an), 0.55 + 0.35 * sin(T * 0.13), sin(an));
  float3 rd = cam(uv, ro, vec3(0.0), 1.9 + KICK * 0.12, 0.3 * sin(T * 0.08));
  float b = dot(ro, rd), h = b * b - dot(ro, ro) + 2.2;
  float3 bg = envr(rd), col = bg;
  float t = 6.0, glow = 0.0, hit = 0.0, st = 0.0; vec4 tr = vec4(1.0);
  if (h > 0.0) {
    t = max(-b - sqrt(h), 0.01);
    for (int i_ = 0; i_ < int(90.0 * STEPS); ++i_) { float i = float(i_);
      float d = map(ro + rd * t, c, tr);
      glow += exp(-abs(d) * 22.0);
      st = i;
      if (d < 0.0012) { hit = 1.0; break; }
      t += min(d, 0.2);
      if (t > 4.5) break;
    }
  }
  if (hit > 0.5) {
    float3 p = ro + rd * t; float4 q; float2 e = float2(1.0, -1.0) * 0.0035;
    float3 n = normalize(e.xyy * map(p + e.xyy, c, q) + e.yyx * map(p + e.yyx, c, q) + e.yxy * map(p + e.yxy, c, q) + e.xxx * map(p + e.xxx, c, q));
    float nv = saturate(-dot(n, rd));
    float ao = saturate(1.1 - st / 70.0);
    float film = 1.5 * nv + sqrt(tr.w) * 0.9 + p.y * 0.4;                 // soap-film interference
    float3 ir = 0.5 + 0.5 * cos(6.28318 * (film * float3(1.0, 1.22, 1.45) + HUE));
    float fr = pow(1.0 - nv, 3.0);
    float3 li = normalize(float3(-0.5, 0.8, 0.4));
    float sp = pow(saturate(dot(reflect(rd, n), li)), 40.0);
    col = ir * (0.26 + 0.85 * saturate(dot(n, li)) + 0.12 * saturate(n.y)) * ao;
    col += envr(reflect(rd, n)) * (0.4 + fr * 1.4) * ao;
    col += ir * fr * (0.45 + KICK * 0.7) + sp * 0.65;
  }
  col += pal(HUE + 0.7) * glow * 0.004 * (0.5 + BASS + DROP);
  return float4(finish(col), saturate(t / 4.5));
}
)GLSL";
static const char* kNeoMenger = R"GLSL(
float map(float3 p) {
  float tw = 0.10 * sin(p.z * 0.35 + T * 0.1) * (0.4 + BASS * 0.6);
  p.xy = rot(p.xy, tw);
  float d = -1.0, s = 1.0;
  for (int m_ = 0; m_ < 4; ++m_) { float m = float(m_);
    float3 a = mod3(p * s, 2.0) - 1.0;
    s *= 3.0;
    float3 r = abs(1.0 - 3.0 * abs(a));
    float c = (min(max(r.x, r.y), min(max(r.y, r.z), max(r.z, r.x))) - 1.0) / s;
    d = max(d, c);
  }
  return d;
}
vec4 mainI(vec2 uv) {
  float z = T * 0.75;
  float3 ro = float3(0.12 * sin(T * 0.21), 0.12 * cos(T * 0.17), z);
  float3 ta = ro + float3(0.5 * sin(T * 0.13), 0.35 * sin(T * 0.19), 1.0);
  float3 rd = cam(uv, ro, ta, 1.25 - KICK * 0.08, 0.5 * sin(T * 0.06));
  float t = 0.02, st = 0.0, hit = 0.0;
  for (int i_ = 0; i_ < int(88.0 * STEPS); ++i_) { float i = float(i_);
    float d = map(ro + rd * t);
    st = i;
    if (d < 0.0008 + 0.0009 * t) { hit = 1.0; break; }
    t += d;
    if (t > 11.0) break;
  }
  float3 fogc = pal(HUE + 0.62 + T * 0.01) * (0.07 + BASS * 0.10) + float3(0.004, 0.004, 0.012);
  float3 col = fogc;
  if (hit > 0.5) {
    float3 p = ro + rd * t; float2 e = float2(1.0, -1.0) * 0.0008;
    float3 n = normalize(e.xyy * map(p + e.xyy) + e.yyx * map(p + e.yyx) + e.yxy * map(p + e.yxy) + e.xxx * map(p + e.xxx));
    float ao = saturate(1.0 - st / 95.0); ao *= ao;
    float nv = saturate(-dot(n, rd));
    float3 g = abs(frac(p * 4.5) - 0.5);
    float3 w = abs(n);
    float2 gu = w.x > 0.5 ? g.yz : (w.y > 0.5 ? g.xz : g.xy);
    float ln = smoothstep(0.462, 0.492, max(gu.x, gu.y));                  // glowing seams
    float cell = frac(sin(dot(floor(p * 4.5 + n * 0.1), float3(12.9, 78.2, 37.7))) * 43758.5);
    float wave = exp(-abs(frac((p.z - z) * 0.16 - RT_ * 0.35) - 0.5) * 22.0);   // light pulse travelling away
    float3 base = pal(HUE + p.z * 0.06 + p.x * 0.3) * 0.17 + 0.03;
    col = base * (0.35 + 1.1 * nv) * ao;
    col += pal(HUE + 0.1 + p.z * 0.04) * ln * (0.16 + wave * 1.1 + KICK * 0.55) * ao;
    col += pal(HUE + 0.45 + cell * 3.0 + p.z * 0.05) * step(0.90 - SNARE * 0.10, cell) * (0.30 + MID * 0.5 + KICK * 0.5) * ao;
    col += envr(reflect(rd, n)) * (0.18 + pow(1.0 - nv, 3.0) * 0.6) * ao;
    col = lerp(fogc, col, exp(-t * t * 0.030));
  }
  col += pal(HUE + 0.05) * pow(saturate(rd.z), 60.0) * (0.10 + DROP * 0.45 + KICK * 0.15);
  return float4(finish(col), saturate(t / 9.0));
}
)GLSL";
static const char* kNeoKleinian = R"GLSL(
float map(float3 p, float s, out float4 trap) {
  float scale = 1.0; trap = vec4(1000.0);
  for (int i_ = 0; i_ < 8; ++i_) { float i = float(i_);
    p = -1.0 + 2.0 * frac(0.5 * p + 0.5);
    float r2 = dot(p, p);
    trap = min(trap, float4(abs(p), r2));
    float k = s / r2;
    p *= k; scale *= k;
  }
  return 0.25 * abs(p.y) / scale;
}
vec4 mainI(vec2 uv) {
  float t0 = T * 0.22;
  float s = 1.12 + 0.36 * smoothstep(-0.4, 0.4, cos(T * 0.07)) + KICK * 0.012;
  float3 ro = float3(2.8 * cos(0.1 + 0.33 * t0), 0.4 + 0.30 * cos(0.37 * t0), 2.8 * cos(0.5 + 0.35 * t0));
  float3 ta = float3(1.9 * cos(1.2 + 0.41 * t0), 0.4 + 0.10 * cos(0.27 * t0), 1.9 * cos(2.0 + 0.38 * t0));
  float3 rd = cam(uv, ro, ta, 1.55 - KICK * 0.07, 0.25 * cos(0.1 * t0));
  float t = 0.01, st = 0.0, hit = 0.0; vec4 tr = vec4(1.0);
  for (int i_ = 0; i_ < int(110.0 * STEPS); ++i_) { float i = float(i_);
    float d = map(ro + rd * t, s, tr);
    st = i;
    if (d < 0.0010 * t) { hit = 1.0; break; }
    t += d;
    if (t > 22.0) break;
  }
  float3 fogc = pal(HUE + 0.58) * 0.08 + float3(0.004, 0.004, 0.010);
  float3 col = fogc;
  if (hit > 0.5) {
    float3 p = ro + rd * t; float4 q; float2 e = float2(1.0, -1.0) * 0.0010 * t;
    float3 n = normalize(e.xyy * map(p + e.xyy, s, q) + e.yyx * map(p + e.yyx, s, q) + e.yxy * map(p + e.yxy, s, q) + e.xxx * map(p + e.xxx, s, q));
    float ao = pow(saturate(tr.w * 2.0), 1.1) * saturate(1.15 - st / 110.0);
    float3 li = normalize(float3(0.58, 0.58, -0.58));
    float dif = saturate(dot(n, li)), dom = saturate(0.5 + 0.5 * n.y);
    float3 al = lerp(pal(HUE + 0.5 + p.y * 0.5 + length(p.xz) * 0.15), pal(HUE + tr.y * 0.9), saturate(6.0 * tr.y));
    al = lerp(al, pal(HUE + 0.35), pow(saturate(1.0 - 2.0 * tr.z), 8.0));
    col = al * (dif * 1.15 + dom * 0.42 + 0.10) * ao;
    col += pal(HUE + 0.15 + tr.x * 0.4) * pow(saturate(1.0 - tr.x * 2.2), 7.0) * (0.40 + BASS * 0.7 + KICK * 0.9);
    col += envr(reflect(rd, n)) * ao * (0.25 + pow(saturate(1.0 + dot(n, rd)), 4.0));
    col = lerp(fogc, col, exp(-t * 0.13));
  }
  return float4(finish(col), saturate(t / 8.0));
}
)GLSL";
static const char* kNeoHyper = R"GLSL(
uniform vec4 n4;
float2 cmul(float2 a, float2 b) { return float2(a.x * b.x - a.y * b.y, a.x * b.y + a.y * b.x); }
float2 cdiv(float2 a, float2 b) { return float2(dot(a, b), a.y * b.x - a.x * b.y) / max(dot(b, b), 1e-9); }
vec4 mainI(vec2 uv) {
  // a3: P, Q, disk-to-band morph, seed
  float P = n3.x, Q = n3.y;
  float2 p = (uv - 0.5) * float2(ASPECT, 1.0) * 2.0 * PORT;
  p = rot(p, 0.15 * sin(T * 0.11));
  p *= 1.0 - KICK * 0.045;
  float der = 1.0;
  // band model: an endless strip of the hyperbolic plane, conformally mapped to the disk
  float2 w = float2(p.x, p.y * 0.985) * 0.785398;
  float2 num = float2(sinh(2.0 * w.x), sin(2.0 * w.y));
  float den = cosh(2.0 * w.x) + cos(2.0 * w.y);
  float2 zb = num / max(den, 1e-4);
  float2 zd = p * 0.98;
  float r2 = dot(zd, zd);
  if (r2 > 1.0) zd /= r2;                                              // mirror the outside of the disk back in
  float2 z = lerp(zd, zb, step(0.5, n3.z));
  float lim0 = 1.0 - dot(z, z);
  z = cdiv(cmul(n4.xy, z) + n4.zw, cmul(float2(n4.z, -n4.w), z) + float2(n4.x, -n4.y));
  float lim = n3.z > 0.5 ? 1.0 : lim0;
  float cp = cos(3.14159265 / Q), sp = sin(3.14159265 / P);
  float k = 1.0 / sqrt(max(cp * cp - sp * sp, 1e-4));
  float cx = cp * k, r = sp * k;
  float seg = 6.2831853 / P, flips = 0.0;
  for (int i_ = 0; i_ < 26; ++i_) { float i = float(i_);
    float a = atan2(z.y, z.x);
    float n = floor(a / seg + 0.5);
    z = rot(z, -n * seg);
    if (z.y < 0.0) { z.y = -z.y; flips += 1.0; }
    float2 d = z - float2(cx, 0.0); float dd = dot(d, d);
    if (dd >= r * r) break;
    float q = r * r / max(dd, 1e-6);
    z = d * q + float2(cx, 0.0); der *= q; flips += 1.0;
  }
  float par = abs(flips - 2.0 * floor(flips * 0.5));
  float edge = abs(length(z - float2(cx, 0.0)) - r);
  float spoke = min(abs(z.y), abs(dot(z, float2(sin(seg * 0.5), -cos(seg * 0.5)))));
  float aa = saturate(1.3 - der * 0.018);
  float ln = exp(-edge * edge * 5200.0) + 0.55 * exp(-spoke * spoke * 9000.0);
  float rr = length(z);
  float3 tex = preset(mirr(z * 1.15 + 0.5));
  float3 c1 = pal(HUE + rr * 0.55 + 0.0 - T * 0.05);
  float3 c2 = pal(HUE + 0.5 + rr * 0.35 - T * 0.05);
  float petals = 0.5 + 0.5 * sin(rr * (26.0 + BASS * 10.0) - RT_ * 2.2 + par * 3.14159);
  float3 col = lerp(c1 * 0.42, c2 * 0.10, par) * (0.60 + 0.95 * petals * petals);
  col = lerp(col, tex * (0.35 + 0.65 * par), saturate(PMIX * 1.4));
  col += pal(HUE + 0.15 + rr * 0.3) * ln * aa * (0.35 + KICK * 0.75 + TREB * 0.25);
  col += c2 * exp(-rr * rr * 60.0) * (0.25 + KICK * 0.8 + SNARE * 0.3);
  col *= smoothstep(0.0, 0.05, lim + 0.012);
  return float4(finish(col), saturate(0.35 + 0.5 * dot(p, p)));
}
)GLSL";
static const char* kNeoPolyFinal = R"GLSL(
vec4 mainI(vec2 uv) {
  float2 p = (uv - 0.5) * float2(ASPECT, 1.0) * 2.0 * PORT;
  float r = length(p), a = atan2(p.y, p.x);
  float3 l = tex2D(s1, uv).rgb, b = tex2D(s2, uv).rgb;
  float3 bg = float3(0.006, 0.006, 0.016) + pal(HUE + 0.6 + r * 0.12) * exp(-r * r * 1.6) * (0.05 + BASS * 0.07);
  bg += preset(mirr(float2(a * 0.3183 + T * 0.02, 0.35 / (r + 0.12) + T * 0.15))) * PMIX * smoothstep(0.05, 0.9, r) * 0.6;
  float3 c = bg + b * (0.75 + KICK * 0.5) + l * (0.9 + KICK * 0.35);
  return float4(finish(c), 0.45);
}
)GLSL";
static const char* kFluidAdvect = R"GLSL(
 
// a3: dt, dissipation
vec4 mainI(vec2 uv) {
  float2 v = tex2Dlod(s1, float4(uv, 0.0, 0.0)).xy;
  return tex2Dlod(s2, float4(uv - n3.x * v * float2(1.0 / ASPECT, 1.0), 0.0, 0.0)) * n3.y;
}
)GLSL";
static const char* kFluidSplat = R"GLSL(
uniform vec4 pos[6];     // xy, radius, _
uniform vec4 val[6];
uniform vec4 ring;      // xy, radius, strength (outward push)
vec4 mainI(vec2 uv) {
  float4 c = tex2Dlod(s2, float4(uv, 0.0, 0.0));
  for (int i_ = 0; i_ < 6; ++i_) { float i = float(i_);
    float2 d = (uv - pos[i_].xy) * float2(ASPECT, 1.0);
    c += val[i_] * exp(-dot(d, d) / pos[i_].z);
  }
  float2 q = (uv - ring.xy) * float2(ASPECT, 1.0); float r = length(q) + 1e-4;
  c.xy += q / r * ring.w * exp(-r * r / ring.z);
  return c;
}
)GLSL";
static const char* kFluidVort = R"GLSL(
// a3: texel xy, dt, strength
float2 V(float2 uv) { return tex2Dlod(s1, float4(uv, 0.0, 0.0)).xy; }
float curl(float2 uv) { float2 d = n3.xy; return 0.5 * (V(uv + float2(d.x, 0.0)).y - V(uv - float2(d.x, 0.0)).y - V(uv + float2(0.0, d.y)).x + V(uv - float2(0.0, d.y)).x); }
vec4 mainI(vec2 uv) {
  float2 d = n3.xy;
  float c = curl(uv);
  float2 g = float2(abs(curl(uv + float2(0.0, d.y))) - abs(curl(uv - float2(0.0, d.y))), abs(curl(uv - float2(d.x, 0.0))) - abs(curl(uv + float2(d.x, 0.0))));
  g /= length(g) + 1e-3;
  float2 v = V(uv) + g * c * n3.w * n3.z;
  float2 e = min(uv, 1.0 - uv);
  v *= smoothstep(0.0, 0.03, min(e.x * ASPECT, e.y));
  return float4(clamp(v, -4.0, 4.0), 0.0, 1.0);
}
)GLSL";
static const char* kFluidDiv = R"GLSL(
vec4 mainI(vec2 uv) {
  float2 d = n3.xy;
  float r = 0.5 * (tex2Dlod(s1, float4(uv + float2(d.x, 0.0), 0.0, 0.0)).x - tex2Dlod(s1, float4(uv - float2(d.x, 0.0), 0.0, 0.0)).x
                 + tex2Dlod(s1, float4(uv + float2(0.0, d.y), 0.0, 0.0)).y - tex2Dlod(s1, float4(uv - float2(0.0, d.y), 0.0, 0.0)).y);
  return float4(r, 0.0, 0.0, 1.0);
}
)GLSL";
static const char* kFluidJacobi = R"GLSL(
 
vec4 mainI(vec2 uv) {
  float2 d = n3.xy;
  float s = tex2Dlod(s1, float4(uv + float2(d.x, 0.0), 0.0, 0.0)).x + tex2Dlod(s1, float4(uv - float2(d.x, 0.0), 0.0, 0.0)).x
          + tex2Dlod(s1, float4(uv + float2(0.0, d.y), 0.0, 0.0)).x + tex2Dlod(s1, float4(uv - float2(0.0, d.y), 0.0, 0.0)).x;
  return float4((s - tex2Dlod(s2, float4(uv, 0.0, 0.0)).x) * 0.25, 0.0, 0.0, 1.0);
}
)GLSL";
static const char* kFluidGrad = R"GLSL(
 
vec4 mainI(vec2 uv) {
  float2 d = n3.xy;
  float2 g = float2(tex2Dlod(s2, float4(uv + float2(d.x, 0.0), 0.0, 0.0)).x - tex2Dlod(s2, float4(uv - float2(d.x, 0.0), 0.0, 0.0)).x,
                    tex2Dlod(s2, float4(uv + float2(0.0, d.y), 0.0, 0.0)).x - tex2Dlod(s2, float4(uv - float2(0.0, d.y), 0.0, 0.0)).x);
  return float4(tex2Dlod(s1, float4(uv, 0.0, 0.0)).xy - 0.5 * g, 0.0, 1.0);
}
)GLSL";
static const char* kFluidShow = R"GLSL(
float3 D(float2 uv) { return tex2D(s1, uv).rgb; }
vec4 mainI(vec2 uv) {
  uv = (uv - 0.5) * 0.84 + 0.5;
  float2 d = n3.xy * 1.5;
  float3 L = float3(0.35, 0.45, 0.3);
  float3 c = D(uv);
  float hx = dot(D(uv + float2(d.x, 0.0)) - D(uv - float2(d.x, 0.0)), L), hy = dot(D(uv + float2(0.0, d.y)) - D(uv - float2(0.0, d.y)), L);
  float3 n = normalize(float3(-hx * 2.2, -hy * 2.2, 1.0));
  float lit = 0.72 + 0.5 * dot(n, normalize(float3(-0.5, -0.7, 0.6)));
  float sp = pow(saturate(dot(reflect(float3(0.0, 0.0, -1.0), n), normalize(float3(-0.4, -0.6, 0.7)))), 26.0);
  float amt = saturate(dot(c, vec3(0.33)) * 2.0);
  float3 o = (1.0 - exp(-c * 1.25)) * lit + sp * amt * 0.30;
  o += float3(0.004, 0.005, 0.014) + envr(float3(n.xy * 1.5, 1.0)) * (0.15 + 0.6 * amt);
  return float4(finish(o), 0.4);
}
)GLSL";
static const char* kAttrInit = R"GLSL(
float h(float2 p) { return frac(sin(dot(p, float2(12.9898, 78.233)) + n3.x) * 43758.5453); }
vec4 mainI(vec2 uv) {
  return float4((float3(h(uv), h(uv + 0.37), h(uv + 0.71)) - 0.5) * n3.y + float3(0.1, 0.1, 0.1), h(uv + 0.13));
}
)GLSL";
static const char* kAttrStep = R"GLSL(
// a3: type, dt, seed, morph wobble
float h(float2 p) { return frac(sin(dot(p, float2(12.9898, 78.233)) + n3.z) * 43758.5453); }
float3 F(float3 p) {
  float w = n3.w;
  if (n3.x < 0.5) { p.z += 25.0; return float3(10.0 * (p.y - p.x), p.x * (28.0 + w * 6.0 - p.z) - p.y, p.x * p.y - 2.6667 * p.z) * 0.10; }                  // Lorenz
  if (n3.x < 1.5) { p.z += 0.5; return float3((p.z - 0.7) * p.x - (3.5 + w) * p.y, (3.5 + w) * p.x + (p.z - 0.7) * p.y,
                    0.6 + 0.95 * p.z - p.z * p.z * p.z / 3.0 - dot(p.xy, p.xy) * (1.0 + 0.25 * p.z) + 0.1 * p.z * p.x * p.x * p.x) * 0.6; }              // Aizawa
  if (n3.x < 2.5) return float3(sin(p.y), sin(p.z), sin(p.x)) * 1.0 * 1.6 - (0.19 + w * 0.02) * 1.6 * p;                                            // Thomas
  p -= 3.0 * float3(1.0, 1.0, 1.0) * 0.9;
  return float3(-(1.4 + w * 0.05) * p.x - 4.0 * p.y - 4.0 * p.z - p.y * p.y, -(1.4 + w * 0.05) * p.y - 4.0 * p.z - 4.0 * p.x - p.z * p.z, -(1.4 + w * 0.05) * p.z - 4.0 * p.x - 4.0 * p.y - p.x * p.x) * 0.10;  // Halvorsen
}
vec4 mainI(vec2 uv) {
  float4 s = tex2Dlod(s1, float4(uv, 0.0, 0.0));
  float3 p = s.xyz; float dt = n3.y;
  for (int i_ = 0; i_ < 3; ++i_) { float i = float(i_); float3 k = F(p); p += dt * F(p + 0.5 * dt * k); }
  float lim = n3.x < 0.5 ? 90.0 : (n3.x < 1.5 ? 4.0 : (n3.x < 2.5 ? 12.0 : 40.0));
  if (!(dot(p, p) < lim * lim) || h(uv + 0.5) < 0.0006) p = (float3(h(uv), h(uv + 0.3), h(uv + 0.6)) - 0.5) * lim * 0.12;
  return float4(p, length(F(p)));
}
)GLSL";
static const char* kAttrShow = R"GLSL(
 
vec4 mainI(vec2 uv) {
  float2 p = (uv - 0.5) * float2(ASPECT, 1.0) * 2.0 * PORT;
  float3 c = tex2D(s1, uv).rgb, b = tex2D(s2, uv).rgb;
  float3 o = (1.0 - exp(-c * 1.35)) + b * (0.30 + KICK * 0.35);
  o += envr(normalize(float3(p, 1.6))) * 0.55;
  return float4(finish(o), 0.45);
}
)GLSL";
static const char* kRdInit = R"GLSL(
float h(float2 p) { return frac(sin(dot(p, float2(127.1, 311.7))) * 43758.5453); }
vec4 mainI(vec2 uv) {
  float2 g = floor(uv * float2(40.0, 22.0)); float s = step(0.86, h(g + n3.x)) * step(length(frac(uv * float2(40.0, 22.0)) - 0.5), 0.35);
  return float4(1.0 - s * 0.5, s * 0.5, 0.0, 1.0);
}
)GLSL";
static const char* kRdStep = R"GLSL(
// a3: texel xy, feed shift, kill shift
float2 S(float2 uv) { return tex2Dlod(s1, float4(uv, 0.0, 0.0)).xy; }
vec4 mainI(vec2 uv) {
  float2 d = n3.xy;
  float2 c = S(uv);
  float2 l = 0.2 * (S(uv + float2(d.x, 0.0)) + S(uv - float2(d.x, 0.0)) + S(uv + float2(0.0, d.y)) + S(uv - float2(0.0, d.y)))
           + 0.05 * (S(uv + d) + S(uv - d) + S(uv + float2(d.x, -d.y)) + S(uv + float2(-d.x, d.y))) - c;
  float2 q = (uv - 0.5) * float2(ASPECT, 1.0);
  float fld = sin(q.x * 4.2 + T * 0.11) * cos(q.y * 5.1 - T * 0.09);          // regions drift between coral, worms and spots
  float F = 0.0395 + 0.0100 * fld + n3.z, K = 0.0612 + 0.0016 * fld + n3.w;
  float r = c.x * c.y * c.y;
  return float4(saturate(c.x + 1.0 * l.x - r + F * (1.0 - c.x)), saturate(c.y + 0.5 * l.y + r - (F + K) * c.y), 0.0, 1.0);
}
)GLSL";
static const char* kRdFlow = R"GLSL(
uniform vec4 sd[4];      // xy, radius, strength
vec4 mainI(vec2 uv) {
  float2 p = (uv - 0.5) * float2(ASPECT, 1.0);
  float r = length(p);
  p = rot(p, n3.y * exp(-r * 1.2)) * (1.0 - n3.x);
  float2 c = tex2Dlod(s1, float4(p / float2(ASPECT, 1.0) + 0.5, 0.0, 0.0)).xy;
  for (int i_ = 0; i_ < 4; ++i_) { float i = float(i_);
    float2 q = (uv - sd[i_].xy) * float2(ASPECT, 1.0); float e = abs(length(q) - sd[i_].z);
    c.y = max(c.y, sd[i_].w * smoothstep(0.012, 0.0, e));
  }
  return float4(c, 0.0, 1.0);
}
)GLSL";
static const char* kRdShow = R"GLSL(
float H(float2 uv) { float2 c = tex2D(s1, uv).xy; return c.y; }
vec4 mainI(vec2 uv) {
  float2 d = n3.xy;
  float b = H(uv);
  float2 g = float2(H(uv + float2(d.x, 0.0)) - H(uv - float2(d.x, 0.0)), H(uv + float2(0.0, d.y)) - H(uv - float2(0.0, d.y)));
  float3 n = normalize(float3(-g * 9.0, 1.0));
  float2 p = (uv - 0.5) * float2(ASPECT, 1.0) * 2.0 * PORT;
  float2 lp = 0.8 * float2(cos(T * 0.3), sin(T * 0.37));
  float3 li = normalize(float3(lp - p, 0.75));
  float m = smoothstep(0.08, 0.26, b);
  float film = b * 2.1 + n.x * 0.35 + n.y * 0.25 + length(p) * 0.22 - T * 0.05;
  float3 flesh = pal(HUE + film);
  float3 deep = pal(HUE + 0.55 + length(p) * 0.25 + b) * 0.10;
  float dif = saturate(dot(n, li));
  float sp = pow(saturate(dot(reflect(-li, n), float3(0.0, 0.0, 1.0))), 34.0);
  float3 c = lerp(deep, flesh * (0.10 + 0.62 * dif), m) + sp * m * 0.55;
  float rim = saturate(length(g) * 5.5);
  float wave = exp(-abs(length(p) - frac(RT_ * 0.45) * 2.4) * 7.0);
  c += pal(HUE + 0.18 + b) * rim * (0.10 + KICK * 0.55 + wave * MID * 0.8);
  c += envr(reflect(float3(0.0, 0.0, 1.0), n)) * m * 0.7;
  return float4(finish(c), 0.55 - m * 0.2);
}
)GLSL";
static const char* kDmtCommon = R"GLSL(
float2 pfold(float2 p, float n) { float s = 6.2831853 / n; float a = atan2(p.y, p.x) + s * 0.5; a = abs(a - s * floor(a / s) - s * 0.5); return length(p) * float2(cos(a), sin(a)); }
float rep(float x, float s) { return x - s * floor(x / s + 0.5); }
// ornament: folded, turning line-work that covers every surface
float3 orn(float2 u, float k) {
  float v = 0.0, g = 0.0;
  u = abs(frac(u * 0.25) * 2.0 - 1.0) * 2.4 - 1.2;                         // mirror-tile, so it never runs out
  for (int i_ = 0; i_ < 4; ++i_) { float i = float(i_);
    u = abs(u) - float2(0.52, 0.34);
    u = rot(u, 0.785 + 0.22 * sin(T * 0.21 + i * 1.3) + KICK * 0.05);
    u *= 1.42;
    v += exp(-abs(length(u) - 0.55) * 15.0);
    g += exp(-abs(u.x) * 20.0);
  }
  float3 o = pal(HUE + k + v * 0.24) * (0.07 + v * 0.50) + pal(HUE + k + 0.42 + g * 0.2) * g * 0.30;
  return max(lerp(vec3(dot(o, float3(0.3, 0.55, 0.15))), o, 1.35), 0.0);
}
)GLSL";
static const char* kDmtMain = R"GLSL(
float world(float3 p) { return max(map(p), CARVE_ - length(p.xy - path(p.z))); }
vec4 mainI(vec2 uv) {
  float2 sc = (uv - 0.5) * float2(ASPECT, 1.0);
  if (KALEI_ > 0.5) { sc = pfold(rot(sc, T * 0.05), KALEI_); uv = rot(sc, 0.4 * sin(T * 0.07)) / float2(ASPECT, 1.0) + 0.5; }
  float z = T * SPEED_;
  float3 ro = float3(path(z), z), ta = float3(path(z + 0.9), z + 0.9);
  float3 rd = cam(uv, ro, ta, 1.02 - KICK * 0.10, T * 0.06);
  float t = 0.02, st = 0.0, hit = 0.0;
  for (int i_ = 0; i_ < int(100.0 * STEPS); ++i_) { float i = float(i_);
    float d = world(ro + rd * t); st = i;
    if (d < 0.0009 + 0.0011 * t) { hit = 1.0; break; }
    t += d * STEP_;
    if (t > FAR_) break;
  }
  float3 fogc = pal(HUE + 0.7 + T * 0.012) * (0.045 + BASS * 0.05 + DROP * 0.25);
  float3 col = fogc;
  if (hit > 0.5) {
    float3 p = ro + rd * t; float2 e = float2(1.0, -1.0) * (0.0008 + 0.0006 * t);
    float3 n = normalize(e.xyy * world(p + e.xyy) + e.yyx * world(p + e.yyx) + e.yxy * world(p + e.yxy) + e.xxx * world(p + e.xxx) + 1e-7);
    float nv = saturate(-dot(n, rd)), ao = saturate(1.08 - st / 105.0); ao *= ao;
    float3 w = pow(abs(n), vec3(4.0)); w /= w.x + w.y + w.z;
    float2 rx = pfold(p.xy, 8.0);
    float k = p.z * 0.07;
    float3 tx = orn(float2(p.z, rx.y) * SCALE_, k) * w.x + orn(float2(p.z, rx.x) * SCALE_, k + 0.2) * w.y + orn(rx * SCALE_, k + 0.4) * w.z;
    float3 film = 0.55 + 0.45 * cos(6.28318 * ((nv * 1.1 + k * 2.0) * float3(1.0, 1.18, 1.36) + HUE));
    float wave = exp(-abs(frac((p.z - z) * 0.22 - RT_ * 0.4) - 0.5) * 16.0);
    col = tx * (0.55 + 0.85 * nv) * (0.95 + wave * 1.0 + KICK * 0.6) * ao;
    col += film * (0.02 + 0.40 * pow(1.0 - nv, 3.0)) * ao;
    col += film * pow(saturate(dot(reflect(rd, n), normalize(float3(0.3, 0.7, 0.6)))), 24.0) * 0.5 * ao;
    col += envr(reflect(rd, n)) * 0.5 * ao;
    col = lerp(fogc, col, exp(-t * t * FOG_));
  }
  col += pal(HUE + 0.12) * exp(-dot(sc, sc) * 30.0) * (0.05 + KICK * 0.10 + DROP * 0.4);
  return float4(finish(col), saturate(t / FAR_ * 1.3));
}
)GLSL";
static const char* kDmtPalace = R"GLSL(
#define SCALE_ 2.2
#define FAR_ 14.0
#define SPEED_ 0.9
#define KALEI_ 0.0
#define CARVE_ 0.42
#define STEP_ 0.85
#define FOG_ 0.013
float2 path(float z) { return float2(0.22 * sin(z * 0.35), 0.22 * cos(z * 0.27)); }
float map(float3 p) {
  p.xy = rot(p.xy, p.z * 0.09 + 0.12 * sin(T * 0.17));
  p.xy = pfold(p.xy, 8.0);
  p.z = rep(p.z, 3.2);
  p.x -= 2.0;
  float s = 1.0;
  for (int i_ = 0; i_ < 5; ++i_) { float i = float(i_);
    p = abs(p) - float3(0.62, 0.30, 0.74) * (1.0 + BASS * 0.04);
    p.xy = rot(p.xy, 0.52 + 0.10 * sin(T * 0.13));
    p.xz = rot(p.xz, 0.38 + 0.08 * sin(T * 0.19 + i));
    p *= 1.36; s *= 1.36;
  }
  float3 q = abs(p) - float3(0.80, 0.26, 0.80);
  return (length(max(q, 0.0)) + min(max(q.x, max(q.y, q.z)), 0.0) - 0.06) / s;
}
)GLSL";
static const char* kDmtGyroid = R"GLSL(
#define SCALE_ 1.7
#define FAR_ 12.0
#define SPEED_ 0.8
#define KALEI_ 0.0
#define CARVE_ 0.50
#define STEP_ 0.70
#define FOG_ 0.018
float2 path(float z) { return float2(0.5 * sin(z * 0.4), 0.5 * cos(z * 0.31)); }
float map(float3 p) {
  float3 q = p; q.xy = rot(q.xy, q.z * 0.12);
  float br = 1.0 + 0.10 * sin(T * 0.4) + KICK * 0.12;
  float a = dot(sin(q * 1.9), cos(q.yzx * 1.9)) / 1.9;
  float b = dot(sin(q * 5.7 + T * 0.15), cos(q.zxy * 5.7)) / 5.7;
  float c = dot(sin(q * 15.0), cos(q.yzx * 15.0)) / 15.0;
  return (abs(a) - 0.13 * br - b * 0.42 - c * 0.22) * 0.72;
}
)GLSL";
static const char* kDmtLattice = R"GLSL(
#define SCALE_ 2.6
#define FAR_ 11.0
#define SPEED_ 0.7
#define KALEI_ 6.0
#define CARVE_ 0.26
#define STEP_ 0.90
#define FOG_ 0.022
float2 path(float z) { return float2(0.30 * sin(z * 0.5), 0.30 * cos(z * 0.41)); }
float map(float3 p) {
  float d = -1.0, s = 1.0;
  p.xy = rot(p.xy, 0.25 * sin(p.z * 0.4 + T * 0.1));
  for (int m_ = 0; m_ < 4; ++m_) { float m = float(m_);
    float3 a = mod3(p * s, 2.0) - 1.0; s *= 2.7 + 0.3 * cos(T * 0.05);
    a.xy = rot(a.xy, 0.35 * sin(T * 0.11 + m));
    float3 r = abs(1.0 - 3.0 * abs(a));
    d = max(d, (min(max(r.x, r.y), min(max(r.y, r.z), max(r.z, r.x))) - 1.0) / s);
  }
  return d * 0.85;
}
)GLSL";
static const char* kDmtFlower = R"GLSL(
vec4 mainI(vec2 uv) {
  float2 p = (uv - 0.5) * float2(ASPECT, 1.0) * 2.0 * PORT;
  p *= 1.0 - KICK * 0.05; p += 0.10 * float2(sin(T * 0.23), cos(T * 0.19));
  float fl = T * 0.85, id0 = floor(fl), fr = fl - id0;
  vec3 col = vec3(0.0); float tra = 1.0;
  for (int i_ = 0; i_ < 16; ++i_) { float i = float(i_);
    float z = (i + 1.0 - fr) * 0.30, id = i + id0;
    float2 q = p * z * 1.45;
    float dir = 1.0 - 2.0 * abs(id - 2.0 * floor(id * 0.5));
    q = rot(q, dir * (T * 0.10 + 0.05 * sin(T * 0.5 + id)) + id * 0.19);
    float n = 8.0 + 4.0 * (id - 3.0 * floor(id / 3.0));
    float r = length(q);
    float2 f = pfold(q, n);
    float petal = 0.62 + 0.30 * cos(atan2(f.y, f.x) * n * 0.5) + 0.05 * sin(T * 1.1 + id) + BASS * 0.05;   // open centre, scalloped edge
    float d = r - petal;
    float a = smoothstep(-0.012, 0.012, d) * (1.0 - smoothstep(3.0, 4.2, r));
    float3 c = orn(f * 2.1 + float2(id * 0.37, 0.0), id * 0.11) * (0.55 + 0.6 * exp(-d * 1.8));
    c += pal(HUE + id * 0.11 + 0.3) * exp(-abs(d) * 26.0) * (0.65 + KICK * 0.9);
    c *= 0.35 + 0.65 * saturate(d * 5.0 + 0.25);
    c *= 1.5 * exp(-z * 0.20) * smoothstep(0.0, 0.35, z);
    a *= smoothstep(0.02, 0.30, z);
    col += c * a * tra; tra *= 1.0 - a * 0.96;
    if (tra < 0.02) break;
  }
  float g = exp(-dot(p, p) * 5.0);
  col += tra * pal(HUE + 0.15 + T * 0.02) * (0.20 + g * (0.6 + KICK * 0.8 + DROP));
  return float4(finish(col), 0.45);
}
)GLSL";
static const char* kDmtPortals = R"GLSL(
uniform vec4 n4;
float2 cmul(float2 a, float2 b) { return float2(a.x * b.x - a.y * b.y, a.x * b.y + a.y * b.x); }
float2 cdiv(float2 a, float2 b) { return float2(dot(a, b), a.y * b.x - a.x * b.y) / max(dot(b, b), 1e-9); }
float2 iso(float2 z, float2 a, float2 b) { return cdiv(cmul(a, z) + b, cmul(float2(b.x, -b.y), z) + float2(a.x, -a.y)); }
// fold a point of the curved plane into one tile: xy = place in the tile, z = shrink factor, w = mirror count
float4 tile(float2 z, float cx, float r, float seg) {
  float der = 1.0, fl = 0.0;
  for (int i_ = 0; i_ < 24; ++i_) { float i = float(i_);
    float n = floor(atan2(z.y, z.x) / seg + 0.5);
    z = rot(z, -n * seg);
    if (z.y < 0.0) { z.y = -z.y; fl += 1.0; }
    float2 d = z - float2(cx, 0.0); float dd = dot(d, d);
    if (dd >= r * r) break;
    float q = r * r / max(dd, 1e-6);
    z = d * q + float2(cx, 0.0); der *= q; fl += 1.0;
  }
  return float4(z, der, fl);
}
// one curved world: rgb, a = 1 where its frames are solid, 0 where you look through
float4 layer(float2 z, float k, float open) {
  float P = n3.x, Q = n3.y;
  float cp = cos(3.14159265 / Q), sp = sin(3.14159265 / P);
  float kk = 1.0 / sqrt(max(cp * cp - sp * sp, 1e-4));
  float cx = cp * kk, r = sp * kk;
  float4 f = tile(z, cx, r, 6.2831853 / P);
  float rr = length(f.xy) / (cx - r), an = atan2(f.y, f.x);          // 1 = middle of a tile edge
  float par = abs(f.w - 2.0 * floor(f.w * 0.5));
  float edge = abs(length(f.xy - float2(cx, 0.0)) - r) / (cx - r);
  float hole = open * (1.0 + 0.10 * cos(an * P) + 0.05 * cos(an * P * 3.0 + T * 0.8)) + BASS * 0.05 + KICK * 0.05;
  float d = rr - hole;                                                 // scalloped window
  float aa = saturate(1.25 - f.z * 0.022);
  float3 c = orn(f.xy / (cx - r) * 0.95 + float2(0.3 * par, 0.0), k + rr * 0.10 + par * 0.12) * (0.85 + 0.3 * par);
  float rim = exp(-abs(d) * 30.0), ln = exp(-edge * edge * 700.0);
  float bev = saturate(d * 4.0) * saturate(edge * 5.0 + 0.15);          // rounded frames
  c *= 0.25 + 1.0 * bev;
  float3 film = 0.55 + 0.45 * cos(6.28318 * ((bev * 0.9 + k * 2.0 + rr * 0.5) * float3(1.0, 1.18, 1.36) + HUE));
  c += film * pow(1.0 - bev, 3.0) * 0.30;
  float wave = exp(-abs(frac(rr * 0.5 - RT_ * 0.45 + k) - 0.5) * 14.0);
  c *= 1.0 + 0.7 * wave + KICK * 0.5;
  c += pal(HUE + k + 0.15) * (rim * (0.55 + KICK * 0.8) + ln * 0.35 * (1.0 + TREB)) ;
  c = lerp(pal(HUE + k + 0.08 * log(f.z)) * 0.30, c, aa * aa);           // tiny far tiles melt into a glow instead of noise
  return float4(c, d);
}
vec4 mainI(vec2 uv) {
  float2 p = (uv - 0.5) * float2(ASPECT, 1.0) * 2.0 * PORT;
  p = rot(p, 0.2 * sin(T * 0.09)) * (1.0 - KICK * 0.045);
  float2 w = p * 0.66;
  float2 zb = float2(sinh(2.0 * w.x), sin(2.0 * w.y)) / max(cosh(2.0 * w.x) + cos(2.0 * w.y), 1e-4);
  float2 zd = p * 0.56; float r2 = dot(zd, zd);
  float lim = 1.0;
  if (n3.z < 0.5) lim = abs(1.0 - r2);
  if (r2 > 1.0) zd /= r2;
  float2 v = lerp(zd, zb, step(0.5, n3.z));
  vec3 col = vec3(0.0); float tra = 1.0, shade = 1.0;
  for (int i_ = 0; i_ < 3; ++i_) { float i = float(i_);
    float2 z = v * (1.0 - 0.10 * i);                                   // worlds further back drift more slowly
    if (i > 0.0) {
      float s = 0.42 * i, th = T * 0.07 * (i > 1.0 ? -1.0 : 1.0);
      z = iso(rot(z, th), float2(1.0, 0.0), 0.5 * float2(sin(T * 0.10 + s * 3.0), cos(T * 0.083 + s * 5.0)));
    }
    z = iso(z, n4.xy, n4.zw);
    float4 l = layer(z, 0.31 * i + T * 0.008, i > 1.0 ? -0.5 : 0.72 - 0.06 * i);
    float a = smoothstep(0.0, 0.03, l.a);
    col += l.rgb * a * tra * shade;
    tra *= 1.0 - a; shade *= 0.72 * saturate(0.20 - l.a * 3.2);
    if (tra < 0.01) break;
  }
  col += tra * pal(HUE + 0.6) * (0.35 + KICK * 0.7 + DROP);
  col = lerp(col, col * preset(mirr(uv)) * 1.8, PMIX * 0.35);
  col += pal(HUE + 0.15) * exp(-lim * 26.0) * (0.5 + KICK);
  return float4(finish(col), 0.45);
}
)GLSL";
static const char* kDmtApollo = R"GLSL(
#define SCALE_ 3.0
#define FAR_ 13.0
#define SPEED_ 0.42
#define KALEI_ 8.0
#define CARVE_ 0.07
#define STEP_ 0.95
#define FOG_ 0.012
float2 path(float z) { return float2(1.0 + 0.10 * sin(z * 0.9), 0.62 + 0.10 * cos(z * 0.7)); }
float map(float3 p) {
  float scale = 1.0, s = 1.16 + 0.12 * sin(T * 0.06) + KICK * 0.010;
  p = p.xzy;
  for (int i_ = 0; i_ < 8; ++i_) { float i = float(i_);
    p = -1.0 + 2.0 * frac(0.5 * p + 0.5);
    float k = s / dot(p, p); p *= k; scale *= k;
  }
  return 0.25 * abs(p.y) / scale;
}
)GLSL";
static const char* kMode3dCommon = R"GLSL(
          // small, blurred copy of the preset (distance + glow)
// a3: camera travel, amount of relief, _, _
float3 surf(float2 uv, float blur) {
  float2 q = mirr(uv);
  return lerp(saturate(tex2Dlod(s0, float4(q, 0.0, 0.0)).rgb), saturate(tex2Dlod(s1, float4(q, 0.0, 0.0)).rgb), saturate(blur));
}
float lum(float2 uv) { return dot(saturate(tex2Dlod(s1, float4(mirr(uv), 0.0, 0.0)).rgb), float3(0.35, 0.45, 0.2)); }
)GLSL";
static const char* kMode3d1 = R"GLSL(
float2 path(float z) { return float2(0.55 * sin(z * 0.21) + 0.25 * sin(z * 0.37), 0.42 * cos(z * 0.17)); }
vec4 mainI(vec2 uv) {
  float z0 = n3.x;
  float3 ro = float3(path(z0), z0);
  float3 ta = float3(path(z0 + 1.6), z0 + 1.6);
  float3 rd = cam(uv, ro, ta, 1.05 - KICK * 0.08, 0.35 * sin(T * 0.12));
  float t = 0.05; float3 p = ro; vec2 q = vec2(0.0);
  for (int i_ = 0; i_ < 46; ++i_) { float i = float(i_);
    p = ro + rd * t;
    q = p.xy - path(p.z);
    float d = 1.0 - length(q);
    if (d < 0.004 || t > 16.0) break;
    t += d * 0.8 + 0.002;
  }
  float a = atan2(q.y, q.x) * 0.159155 + 0.5;
  float2 tu = float2(a * 4.0 + 0.03 * T, p.z * 0.62);
  float3 c = surf(tu, t * 0.10);
  float fog = exp(-t * 0.17);
  float3 far = tex2Dlod(s1, float4(0.5, 0.5, 0.0, 0.0)).rgb;
  c = lerp(far * 0.35, c, fog);
  c *= 0.45 + 0.75 * saturate(1.0 - t * 0.02) ;
  float ring = exp(-abs(frac(p.z * 0.25 - RT_ * 0.6) - 0.5) * 26.0) * fog;
  c += c * ring * (0.5 + KICK * 1.2);
  return float4(c, saturate(t / 9.0));
}
)GLSL";
static const char* kMode3d2 = R"GLSL(
vec4 mainI(vec2 uv) {
  float3 ro = float3(0.0, 0.10, -2.45);
  float3 rd = cam(uv, ro, vec3(0.0), 1.75, 0.12 * sin(T * 0.2));
  float R = 1.0 + KICK * 0.05 + BASS * 0.04;
  float b = dot(ro, rd), h = b * b - dot(ro, ro) + R * R;
  float2 p = (uv - 0.5) * float2(ASPECT, 1.0) * 2.0 * PORT;
  float3 bg = tex2Dlod(s1, float4((uv - 0.5) * 0.7 + 0.5, 0.0, 0.0)).rgb * 0.30;
  float closest = sqrt(max(dot(ro, ro) - b * b, 0.0));
  float3 far = tex2Dlod(s1, float4(0.5, 0.5, 0.0, 0.0)).rgb;
  bg += (far * 0.8 + pal(HUE) * 0.12) * exp(-max(closest - R, 0.0) * 7.0) * (0.45 + KICK * 0.6);
  if (h < 0.0) return float4(bg, 1.0);
  float t = -b - sqrt(h);
  float3 n = normalize(ro + rd * t);
  float3 m = n;
  m.xz = rot(m.xz, n3.x * 0.35); m.xy = rot(m.xy, 0.35);
  float2 tu = float2(atan2(m.z, m.x) * 0.63662, asin(clamp(m.y, -1.0, 1.0)) * 0.63662 + 0.5);
  float e = 0.012;
  float2 g = float2(lum(tu + float2(e, 0.0)) - lum(tu - float2(e, 0.0)), lum(tu + float2(0.0, e)) - lum(tu - float2(0.0, e))) * n3.y * 1.4;
  float3 tx = normalize(cross(float3(0.0, 1.0, 0.001), n)), ty = cross(n, tx);
  float3 nn = normalize(n - tx * g.x - ty * g.y);
  float3 c = surf(tu, 0.0);
  float3 li = normalize(float3(-0.55, 0.7, -0.6));
  float nv = saturate(-dot(n, rd));
  float3 col = c * (0.30 + 0.85 * saturate(dot(nn, li)));
  col += pow(saturate(dot(reflect(rd, nn), li)), 30.0) * 0.35;
  float3 rf = reflect(rd, nn);
  col += tex2Dlod(s1, float4(mirr(rf.xy * 0.5 + 0.5), 0.0, 0.0)).rgb * (0.10 + 0.55 * pow(1.0 - nv, 3.0));
  col += (far + pal(HUE) * 0.25) * pow(1.0 - nv, 4.0) * 0.7;
  return float4(lerp(bg, col, smoothstep(0.0, 0.02, h)), 0.32);
}
)GLSL";
static const char* kMode3d3 = R"GLSL(
float3 room(float3 ro, float3 rd, out float3 n, out float t, out float3 c) {
  float3 B = float3(1.78, 1.0, 2.4);
  float3 m = 1.0 / (abs(rd) + 1e-5) * sign(rd + 1e-7);
  float3 k = abs(m) * B, t2 = -m * ro + k;
  t = min(t2.x, min(t2.y, t2.z));
  float3 p = ro + rd * t;
  n = t == t2.x ? float3(-sign(rd.x), 0.0, 0.0) : (t == t2.y ? float3(0.0, -sign(rd.y), 0.0) : float3(0.0, 0.0, -sign(rd.z)));
  float2 tu = abs(n.x) > 0.5 ? float2(p.z / 2.4, p.y) : (abs(n.y) > 0.5 ? float2(p.x / 1.78, p.z / 1.4) : float2(p.x / 1.78, p.y));
  c = surf(tu * 0.5 * float2(1.0, -1.0) + 0.5, t * 0.02);
  float3 q = abs(p) / B; float2 ed = abs(n.x) > 0.5 ? q.yz : (abs(n.y) > 0.5 ? q.xz : q.xy);
  float edge = max(ed.x, ed.y);
  c *= 0.55 + 0.45 * smoothstep(1.0, 0.7, edge);
  c += pal(HUE) * smoothstep(0.982, 0.995, edge) * (0.20 + KICK * 0.7);
  return p;
}
vec4 mainI(vec2 uv) {
  float an = n3.x * 0.22;
  float3 ro = float3(0.75 * sin(T * 0.13), 0.35 * sin(T * 0.17), 0.9 * cos(T * 0.11));
  float3 rd = cam(uv, ro, ro + float3(sin(an), 0.25 * sin(T * 0.1), cos(an)), 0.95 - KICK * 0.05, 0.12 * sin(T * 0.15));
  float3 n, c, n2, c2; float t, t2;
  float3 p = room(ro, rd, n, t, c);
  float3 rr = reflect(rd, n);
  room(p + n * 0.002, rr, n2, t2, c2);
  float fr = 0.10 + 0.5 * pow(saturate(1.0 + dot(rd, n)), 3.0) + 0.22 * step(0.5, n.y);
  return float4(c * 0.85 + c2 * fr, saturate(t / 4.5));
}
)GLSL";
static const char* kMode3d4 = R"GLSL(
float map(float3 p) {
  float d = -1.0, s = 1.0;
  for (int m_ = 0; m_ < 3; ++m_) { float m = float(m_);
    float3 a = mod3(p * s, 2.0) - 1.0; s *= 3.0;
    float3 r = abs(1.0 - 3.0 * abs(a));
    d = max(d, (min(max(r.x, r.y), min(max(r.y, r.z), max(r.z, r.x))) - 1.0) / s);
  }
  return d;
}
vec4 mainI(vec2 uv) {
  float z = n3.x * 0.55;
  float3 ro = float3(0.12 * sin(T * 0.23), 0.12 * cos(T * 0.19), z);
  float3 rd = cam(uv, ro, ro + float3(0.45 * sin(T * 0.15), 0.3 * sin(T * 0.21), 1.0), 1.15 - KICK * 0.07, 0.6 * sin(T * 0.07));
  float t = 0.02, st = 0.0, hit = 0.0;
  for (int i_ = 0; i_ < int(80.0 * STEPS); ++i_) { float i = float(i_);
    float d = map(ro + rd * t); st = i;
    if (d < 0.0009 + 0.0009 * t) { hit = 1.0; break; }
    t += d; if (t > 12.0) break;
  }
  float3 far = tex2Dlod(s1, float4(0.5, 0.5, 0.0, 0.0)).rgb * 0.3;
  if (hit < 0.5) return float4(far, 1.0);
  float3 p = ro + rd * t; float2 e = float2(1.0, -1.0) * 0.0008;
  float3 n = normalize(e.xyy * map(p + e.xyy) + e.yyx * map(p + e.yyx) + e.yxy * map(p + e.yxy) + e.xxx * map(p + e.xxx));
  float3 w = abs(n);
  float2 tu = w.x > 0.5 ? p.zy : (w.y > 0.5 ? p.xz : p.xy);
  float3 c = surf(tu * 0.75, t * 0.12);
  float ao = saturate(1.05 - st / 85.0); ao *= ao;
  float nv = saturate(-dot(n, rd));
  c = c * (0.35 + 0.85 * nv) * ao;
  c += tex2Dlod(s1, float4(mirr(reflect(rd, n).xy * 0.5 + 0.5), 0.0, 0.0)).rgb * 0.22 * ao * (1.0 - nv);
  return float4(lerp(far, c, exp(-t * 0.16)), saturate(t / 8.0));
}
)GLSL";
static const char* kMode3d5 = R"GLSL(
float H(float2 q) { return lum(q * 0.16) * (0.55 + BASS * 0.35) * n3.y; }
vec4 mainI(vec2 uv) {
  float z = n3.x * 1.6;
  float3 ro = float3(1.2 * sin(T * 0.13), 1.35 + 0.15 * sin(T * 0.2), z);
  float3 rd = cam(uv, ro, ro + float3(0.4 * sin(T * 0.17), -0.42 + KICK * 0.02, 1.0), 1.25, 0.14 * sin(T * 0.13));
  float t = 0.3, hit = 0.0, pt = 0.3;
  for (int i_ = 0; i_ < int(74.0 * STEPS); ++i_) { float i = float(i_);
    float3 p = ro + rd * t; float d = p.y - H(p.xz);
    if (d < 0.002 * t) { hit = 1.0; break; }
    pt = t; t += max(d * 0.5, 0.012 * t);
    if (t > 20.0 || p.y > 2.6) break;
  }
  float3 sky = tex2Dlod(s1, float4(mirr(rd.xy * float2(0.5, 0.9) + 0.5), 0.0, 0.0)).rgb * (0.30 + 0.35 * saturate(rd.y + 0.35));
  float3 hor = pal(HUE + 0.05) * exp(-abs(rd.y + 0.02) * 11.0) * (0.18 + KICK * 0.28);
  if (hit < 0.5) return float4(sky + hor, 1.0);
  for (int j_ = 0; j_ < 4; ++j_) { float j = float(j_); float mt = 0.5 * (pt + t); float3 q = ro + rd * mt; if (q.y < H(q.xz)) t = mt; else pt = mt; }
  float3 p2 = ro + rd * t; float e = 0.03 + 0.01 * t;
  float3 n = normalize(float3(H(p2.xz - float2(e, 0.0)) - H(p2.xz + float2(e, 0.0)), 2.0 * e, H(p2.xz - float2(0.0, e)) - H(p2.xz + float2(0.0, e))));
  float3 c = surf(p2.xz * 0.16, t * 0.05);
  float dif = saturate(dot(n, normalize(float3(0.5, 0.6, 0.55))));
  float2 g = abs(frac(p2.xz * 1.5) - 0.5);
  float ln = smoothstep(0.47 - 0.004 * t, 0.5, max(g.x, g.y)) * exp(-t * 0.16);
  c = c * (0.35 + 0.95 * dif) + pal(HUE + 0.1 + p2.z * 0.02) * ln * (0.14 + KICK * 0.5);
  return float4(lerp(sky + hor, c, exp(-t * 0.115)), saturate(t / 11.0));
}
)GLSL";
static const char* kNeoMixPS = R"GLSL(
  uniform vec4 n0;
vec4 mainI(vec2 uv) {
  float4 a = saturate(tex2D(s0, uv)), b = tex2D(s1, uv);
  if (n0.y > 0.5) a.a = 0.5;
  float w = smoothstep(0.0, 1.0, saturate(n0.x * 1.5 - 0.5 * (1.0 - max(b.r, max(b.g, b.b)))));
  return lerp(a, b, w);
}
)GLSL";
// drawn with their own vertex shaders
static const char* kPolyVS = R"GLSL(#version 300 es
layout(location = 0) in vec2 aP; layout(location = 1) in vec4 aC; layout(location = 2) in float aU; out vec4 c; out float u;
void main() { gl_Position = vec4(aP, 0.0, 1.0); c = aC; u = aU; }
)GLSL";
static const char* kPolyFS = R"GLSL(#version 300 es
precision highp float; in vec4 c; in float u; out vec4 O;
void main() { float g = exp(-u * u * 5.0), core = exp(-u * u * 60.0); O = vec4(c.rgb * c.a * (g * 0.55 + core * 1.5), 0.0); }
)GLSL";
static const char* kAttrVS = R"GLSL(#version 300 es
precision highp float; precision highp sampler2D;
uniform sampler2D s0; uniform vec4 n0, n1, n2, n3; uniform float PORT, SIDE; out vec3 c;
vec3 pal(float t) { return 0.5 + 0.5 * cos(6.28318 * (t + vec3(0.0, 0.33, 0.67))); }
void main() {
  int side = int(SIDE); vec4 s = texelFetch(s0, ivec2(gl_VertexID % side, gl_VertexID / side), 0);
  vec3 q = s.xyz * n0.w, v = vec3(dot(q, n0.xyz), dot(q, n1.xyz), dot(q, n2.xyz)); float z = v.z + n2.w, iz = 1.0 / max(z, 0.15);
  gl_Position = z < 0.2 ? vec4(9.0, 9.0, 0.5, 1.0) : vec4(v.x * iz * 1.9 / n1.w / PORT, v.y * iz * 1.9 / PORT, 0.5, 1.0);
  c = pal(n3.y + clamp(s.w * n3.w, 0.0, 1.0) * 0.75 + v.y * 0.16) * clamp(iz * 1.7, 0.0, 1.0);
  gl_PointSize = clamp(n3.x * iz * 2.0, 1.0, 7.0);
}
)GLSL";
static const char* kAttrFS = R"GLSL(#version 300 es
precision highp float; in vec3 c; uniform vec4 n4; out vec4 O;
void main() { vec2 d = gl_PointCoord - 0.5; O = vec4(c * n4.x * clamp(1.15 - dot(d, d) * 4.4, 0.0, 1.0), 0.0); }
)GLSL";
