// shaders.h - GLSL ES 3.00 versions of the PC effect shaders
#pragma once
static const char* kHead = R"(#version 300 es
precision highp float;
precision highp sampler2D;
in vec2 uv; out vec4 O;
#define sat(x) clamp(x, 0.0, 1.0)
const vec3 LUM = vec3(0.299, 0.587, 0.114);
)";
static const char* kVS = R"(#version 300 es
out vec2 uv;
void main() { vec2 p = vec2(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0); uv = p * 0.5 + 0.5; gl_Position = vec4(p, 0.0, 1.0); }
)";
static const char* kCopy = R"(uniform sampler2D s0; void main() { O = vec4(texture(s0, uv).rgb, 1.0); })";
static const char* kBlur = R"(uniform sampler2D s0; uniform vec4 p0;
void main() {
  vec3 c = texture(s0, uv).rgb * 0.227027;
  c += (texture(s0, uv + p0.xy * 1.3846).rgb + texture(s0, uv - p0.xy * 1.3846).rgb) * 0.316216;
  c += (texture(s0, uv + p0.xy * 3.2308).rgb + texture(s0, uv - p0.xy * 3.2308).rgb) * 0.070270;
  O = vec4(c, 1.0);
})";
static const char* kBright = R"(uniform sampler2D s0; uniform vec4 p0, p1;
vec3 S(vec2 u) { return sat(texture(s0, u).rgb); }
void main() {
  vec3 c = 0.25 * (S(uv + p0.xy * vec2(-1, -1)) + S(uv + p0.xy * vec2(1, -1)) + S(uv + p0.xy * vec2(-1, 1)) + S(uv + p0.xy));
  float l = max(c.r, max(c.g, c.b));
  O = vec4(c * smoothstep(p1.x, p1.x + p1.y, l), 1.0);
})";
static const char* kStat = R"(uniform sampler2D s0, s1; uniform vec4 p0;
void main() {
  vec2 cen = vec2(0); float wsum = 1e-4, avg = 0.0, cov = 0.0;
  for (int y = 0; y < 8; y++) for (int x = 0; x < 14; x++) {
    vec2 p = vec2((float(x) + 0.5) / 14.0, (float(y) + 0.5) / 8.0);
    vec3 c = sat(textureLod(s0, p, 0.0).rgb);
    float l = dot(c, vec3(0.30, 0.55, 0.15)), m = max(c.r, max(c.g, c.b)), w = pow(m, 6.0);
    cen += p * w; wsum += w; avg += l * 0.6 + m * 0.4; cov += smoothstep(0.6, 0.9, m);
  }
  vec4 r = vec4(mix(vec2(0.5), cen / wsum, sat(wsum * 0.6)), avg / 112.0, cov / 112.0);
  vec4 o = textureLod(s1, vec2(0.5), 0.0);
  float up = r.b > o.b ? p0.z : p0.x;
  O = p0.y > 0.5 ? r : vec4(mix(o.rg, r.rg, p0.x), mix(o.b, r.b, up), mix(o.a, r.a, p0.x));
})";
static const char* kRays = R"(uniform sampler2D s0, s1; uniform vec4 p0;
void main() {
  vec2 c = textureLod(s1, vec2(0.5), 0.0).rg, d = (c - uv) * p0.x, p = uv; vec3 s = vec3(0); float w = 1.0, n = 0.0;
  for (int i = 0; i < 12; i++) { s += textureLod(s0, p, 0.0).rgb * w; n += w; w *= p0.y; p += d; }
  O = vec4(s / n, 1.0);
})";
static const char* kStreak = R"(uniform sampler2D s0; uniform vec4 p0;
void main() {
  vec3 s = vec3(0); float n = 0.0;
  for (int i = -8; i <= 8; i++) { float f = float(i), w = exp(-abs(f) * 0.26); vec3 c = textureLod(s0, uv + vec2(f * p0.x, 0.0), 0.0).rgb;
    if (p0.y > 0.5) c *= smoothstep(0.55, 1.0, max(c.r, max(c.g, c.b))); s += c * w; n += w; }
  O = vec4(s / n, 1.0);
})";
static const char* kEcho = R"(uniform sampler2D s0, s1; uniform vec4 p0;
void main() {
  vec3 cur = mix(texture(s0, uv).rgb, texture(s1, uv).rgb, p0.z);
  vec3 prev = texture(s1, (uv - 0.5) * (1.0 - p0.y * 0.014) + 0.5).rgb * p0.x;
  O = vec4(max(cur, prev), 1.0);
})";
static const char* kOut = R"(uniform sampler2D s0, s1; uniform vec4 p0;
void main() {
  vec3 c = max(texture(s0, uv).rgb, 0.0);
  float avg = textureLod(s1, vec2(0.5), 0.0).b;
  if (p0.z > 0.5) { float g = min(1.0, p0.x / max(avg, 0.001)); c *= g; c = mix(c, c * c * 0.35 + c * 0.65, sat((1.0 - g) * 1.2)); }
  float m = max(c.r, max(c.g, c.b));
  if (m > 0.85) c *= (0.85 + 0.15 * (1.0 - exp(-(m - 0.85) / 0.15))) / m;
  c += (fract(sin(dot(uv * 913.7 + p0.y, vec2(12.9898, 78.233))) * 43758.5453) - 0.5) / 255.0;
  O = vec4(c, 1.0);
})";
static const char* kFinal = R"(
uniform sampler2D s0, s1, s2, s3, s4, s5, s6;
uniform vec4 p0, p1, p2, p3, p4, p5, p6, p7;
// p0 bloom chroma vignette exposure | p1 time beat saturation grain | p2 aspect _ beatReact drop | p3 punch shake.xy liquid
// p4 mirror segments rotation glitch | p5 look amount | p6 rays flare dof holo | p7 _ _ texel.xy
float hash(float n) { return fract(sin(n) * 43758.5453); }
vec2 xform(vec2 u, out float gs) {
  float asp = p2.x; vec2 p = u - 0.5; p.x *= asp; float m = p4.x;
  if (m > 0.5 && m < 1.5) p.x = abs(p.x);
  else if (m > 1.5 && m < 2.5) p = abs(p);
  else if (m > 2.5) { float r = length(p), seg = 6.2831853 / p4.y, a = (r > 1e-6 ? atan(p.y, p.x) : 0.0) + p4.z;
                      a = abs(mod(a, seg) - seg * 0.5); p = r * vec2(cos(a), sin(a)); }
  p /= (1.0 + p3.x); p += p3.yz;
  if (p3.w > 0.0001) { float t = p1.x;
    p += p3.w * 0.018 * vec2(sin(p.y * 7.0 + t * 1.3 + sin(p.x * 4.0 + t * 0.7) * 1.5), cos(p.x * 6.0 - t * 1.1 + sin(p.y * 5.0 - t * 0.9) * 1.5)); }
  p.x /= asp; vec2 o = p + 0.5; gs = 0.0;
  if (p4.w > 0.001) { float row = floor(o.y * 18.0), tq = floor(p1.x * 24.0);
    if (hash(row * 13.1 + tq * 7.7) < p4.w * 0.45) { gs = (hash(row * 3.7 + tq) - 0.5) * p4.w * 0.12; o.x += gs; } }
  return o;
}
vec3 hueRot(vec3 c, float a) {
  float Y = dot(c, LUM), I = dot(c, vec3(0.596, -0.274, -0.322)), Q = dot(c, vec3(0.211, -0.523, 0.312)), cs = cos(a), sn = sin(a);
  float i = I * cs - Q * sn, q = I * sn + Q * cs;
  return vec3(Y + 0.956 * i + 0.621 * q, Y - 0.272 * i - 0.647 * q, Y - 1.106 * i + 1.703 * q);
}
vec3 split(vec3 c, vec3 sh, vec3 hi, float sa, float con) {
  float l = dot(c, LUM); vec3 b = (mix(vec3(l), c, sa) - 0.4) * con + 0.4;
  return max(b, 0.0) * mix(sh, hi, smoothstep(0.0, 0.9, l)) * 2.0;
}
vec3 look(vec3 c, float m) {
  float l = dot(c, LUM);
  if (m < 0.5) return c;
  if (m < 1.5) return split(c, vec3(0.58, 0.30, 0.78), vec3(0.72, 0.46, 0.62), 1.35, 1.10);
  if (m < 2.5) return max(hueRot(mix(vec3(l), c, 1.7), p1.x * 0.8), 0.0);
  if (m < 3.5) return split(c, vec3(0.32, 0.46, 0.72), vec3(0.46, 0.56, 0.62), 0.55, 1.05);
  if (m < 4.5) return mix(sat(vec3(l * 3.0, l * 3.0 - 1.0, l * 3.0 - 2.0)) * 1.15, c, 0.25);
  if (m < 5.5) return split(c, vec3(0.47, 0.50, 0.56), vec3(0.53, 0.50, 0.47), 0.0, 1.40);
  if (m < 6.5) return split(c, vec3(0.60, 0.50, 0.38), vec3(0.60, 0.54, 0.44), 0.60, 0.90) + 0.035;
  return split(c, vec3(0.45, 0.48, 0.62), vec3(0.50), 1.90, 1.30);
}
vec3 S(vec2 u) { return sat(texture(s0, u).rgb); }
void main() {
  float gs; vec2 u = xform(uv, gs), d = u - 0.5;
  float ca = (p0.y * (1.0 + p1.y * 1.6 * p2.z) + abs(gs) * 25.0 + p2.w * 0.6) * 0.010;
  vec3 c = S(u);
  if (ca > 0.00001) { c.r = S(u - d * ca).r; c.b = S(u + d * ca).b; }
  if (p6.z > 0.001) { float coc = smoothstep(0.16, 0.62, length(d * vec2(p2.x * 0.62, 1.0))); c = mix(c, texture(s5, u).rgb, sat(coc * p6.z * 1.35)); }
  vec4 st = textureLod(s6, vec2(0.5), 0.0);
  if (p6.w > 0.001) {
    float l0 = dot(c, LUM); vec2 g = vec2(dot(S(u + vec2(p7.z, 0.0)), LUM) - l0, dot(S(u + vec2(0.0, p7.w)), LUM) - l0);
    float ph = l0 * 1.3 + dot(g, vec2(3.0, 2.2)) + (uv.x * 0.9 + uv.y * 0.6) + p1.x * 0.06;
    vec3 film = 0.5 + 0.5 * cos(6.28318 * (ph * vec3(1.0, 1.18, 1.36) + vec3(0.0, 0.33, 0.67)));
    c *= mix(vec3(1.0), 0.45 + film, p6.w * smoothstep(0.12, 0.6, l0) * sat(1.3 - st.a * 2.0)); }
  float room = sat(1.15 - st.a * 1.6);
  vec3 g3 = vec3(0.0);
  if (p0.x > 0.001) g3 += (texture(s1, u).rgb * 0.60 + texture(s2, u).rgb * 0.70) * p0.x * (1.0 + p1.y * 0.35 * p2.z + p2.w * 0.6);
  if (p6.x > 0.001) g3 += texture(s3, u).rgb * p6.x * (0.9 + p1.y * 0.5 * p2.z + p2.w * 0.6);
  if (p6.y > 0.001) g3 += texture(s4, u).rgb * vec3(0.45, 0.72, 1.25) * p6.y;
  g3 = 1.0 - exp(-g3 * room);
  c += g3 * (1.0 - c);
  c *= p0.w * (1.0 + p2.w * 0.12);
  c = max(mix(vec3(dot(c, LUM)), c, p1.z), 0.0);
  c = mix(c, look(c, p5.x), p5.y);
  vec2 dv = (uv - 0.5) * vec2(max(p2.x, 1.0), max(1.0 / p2.x, 1.0)) * (p2.x > 1.0 ? 1.0 : 0.8);
  c *= 1.0 - p0.z * sat(dot(dv, dv) * 1.4);
  if (p1.w > 0.0) c += (fract(sin(dot(uv * 1000.0 + p1.x, vec2(12.9898, 78.233))) * 43758.5453) - 0.5) * p1.w * 0.08;
  O = vec4(c, 1.0);
})";
static const char* kTripCommon = R"(uniform vec4 p0, p1;
#define T p0.x
#define BASS p0.y
#define MID p0.z
#define TREB p0.w
#define BEAT p1.x
#define HUE p1.y
#define ASPECT p1.z
#define AMT p1.w
vec3 pal(float t) { return 0.5 + 0.5 * cos(6.28318 * (t + vec3(0.0, 0.33, 0.67))); }
vec2 rot(vec2 p, float a) { float c = cos(a), s = sin(a); return vec2(c * p.x - s * p.y, s * p.x + c * p.y); }
vec2 scr() { return (uv - 0.5) * vec2(ASPECT, 1.0) / min(ASPECT, 1.0) * 2.0; }
)";
static const char* kTrip1 = R"(void main() {
  vec2 p = rot(scr(), T * 0.07); float r = length(p) + 1e-4, a = atan(p.y, p.x);
  float z = 0.45 / r + T * (0.9 + BASS * 0.05) , tw = a / 6.28318 * 6.0 + z * 0.35 + sin(z * 0.5 + T) * 0.4;
  float rings = pow(abs(sin(z * 3.14159)), 18.0) * (0.6 + BEAT * 2.0), spokes = pow(abs(sin(tw * 3.14159)), 24.0) * (0.35 + TREB * 0.4);
  float cells = pow(abs(sin(z * 6.28 + sin(a * 3.0 + T)) * sin(tw * 6.28)), 6.0) * 0.5 * MID, fade = smoothstep(0.02, 0.45, r) * smoothstep(1.6, 0.6, r);
  O = vec4(pal(HUE + z * 0.04 + a * 0.08) * (rings + spokes + cells) * fade * AMT, 1.0);
})";
static const char* kTrip2 = R"(float map(vec3 q) {
  q.z = mod(q.z, 4.0) - 2.0; float s = 1.0;
  for (int i = 0; i < 5; i++) { q = abs(q) - vec3(0.85, 0.95, 0.75) * (1.0 + BASS * 0.06); q.xy = rot(q.xy, 0.6 + T * 0.05); q.xz = rot(q.xz, 0.35 + MID * 0.05);
    float k = 1.35 / clamp(dot(q, q), 0.25, 1.0); q *= k; s *= k; }
  return (length(q) - 0.2) / s;
}
void main() {
  vec2 p = scr(); vec3 ro = vec3(0.0, 0.0, T * 0.9 + 1.0), rd = normalize(vec3(rot(p, T * 0.08), 1.7)); float t = 0.0, glow = 0.0;
  for (int i = 0; i < 40; i++) { float d = map(ro + rd * t); glow += 0.012 / (0.012 + abs(d)); t += max(abs(d) * 0.75, 0.018); if (t > 10.0) break; }
  glow *= 0.066; vec3 col = pal(HUE + t * 0.06 + glow * 0.15) * glow * glow * (0.7 + BEAT * 1.2);
  O = vec4(col * (smoothstep(10.0, 2.0, t) * 0.8 + 0.2) * AMT, 1.0);
})";
static const char* kTrip3 = R"(void main() {
  vec2 p = rot(scr() * 1.1, T * 0.05); float r = length(p), seg = 6.28318 / 8.0, a = atan(p.y, p.x);
  a = abs(mod(a, seg) - seg * 0.5); p = r * vec2(cos(a), sin(a));
  p = p * (1.2 + 0.25 * sin(T * 0.21)) + vec2(0.3 * sin(T * 0.13), 0.2 * cos(T * 0.17)); float acc = 0.0, last = 0.0;
  for (int i = 0; i < 9; i++) { p = abs(p) / max(dot(p, p), 1e-5) - (0.82 + 0.06 * sin(T * 0.3) + BASS * 0.025); float l = length(p); acc += exp(-abs(l - last) * 4.0); last = l; }
  acc *= 0.11; vec3 col = pal(HUE + acc * 0.4 + r * 0.2) * pow(acc, 2.2) * (0.6 + BEAT * 1.3 + TREB * 0.2);
  O = vec4(col * smoothstep(0.0, 0.25, r) * AMT, 1.0);
})";
