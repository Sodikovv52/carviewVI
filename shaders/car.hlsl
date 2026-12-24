// Отрисовка машины. Числа kind совпадают с enum Kind в car.h, 20: ровный цвет (сетка).
cbuffer Frame : register(b0) { row_major float4x4 VP; float3 eye; float night; float3 paint; float tint; float3 la; float drl; float3 lb; uint layers; int mode; int liv; int hasSheet; float pad0; };
cbuffer Mesh : register(b1) { int kind; int mat; int gen; int sheeted; float4 flat3; };
Buffer<float4> bones : register(t0);      // на кость: три строки матрицы и цвет света
Texture2D sheet : register(t1); Texture2D mask : register(t2); Buffer<float4> tones : register(t3); SamplerState smp : register(s0);
struct VI { float3 p : POSITION; float4 n : NORMAL; int2 uv : TEXCOORD0; int2 lv : TEXCOORD1; uint x : TEXCOORD2; };
struct VO { float4 o : SV_Position; float3 n : NORMAL; float3 p : POSITION; float2 uv : TEXCOORD0; float2 lv : TEXCOORD1; float ld : TEXCOORD2; nointerpolation float3 l : COLOR0; nointerpolation uint3 id : TEXCOORD3; };   // id: кость, панель, признаки
VO vs(VI i) {
    VO o; uint b = i.x & 0xFFFF; float4 r0 = bones[b * 4], r1 = bones[b * 4 + 1], r2 = bones[b * 4 + 2], p = float4(i.p, 1);
    o.p = float3(dot(r0, p), dot(r1, p), dot(r2, p)); o.n = float3(dot(r0.xyz, i.n.xyz), dot(r1.xyz, i.n.xyz), dot(r2.xyz, i.n.xyz)); o.l = bones[b * 4 + 3].rgb;
    o.uv = i.uv / 8192.; o.lv = i.lv / 8192.; o.ld = i.n.w * .16; o.id = uint3(b, i.x >> 16 & 255, i.x >> 24); o.o = mul(VP, float4(o.p, 1)); return o;
}
float3 hue(uint i) { float h = frac(float(i) * .61803399 + .13); float3 k = abs(frac(h + float3(0, 2. / 3, 1. / 3)) * 6 - 3) - 1; return lerp(1, saturate(k), .62) * (.55 + .4 * frac(float(i) * .371)); }
float3 sky(float3 d) { float t = smoothstep(-.12, .12, d.z); float3 day = lerp(float3(.16, .155, .15), lerp(float3(.72, .77, .82), float3(.22, .36, .6), saturate(d.z * 1.3)), t), ni = lerp((float3).012, lerp(float3(.11, .12, .16), float3(.03, .035, .06), saturate(d.z * 2)), t); return lerp(day, ni, night); }
float3 unknown(float2 q, float k) { float2 g = floor(q * k); return fmod(abs(g.x + g.y), 2) < 1 ? float3(.8, 0, .62) : (float3).02; }     // рисунка в сборке нет
float3 gam(float3 c) { return pow(max(c, 0), 1 / 2.2); }
float4 ps(VO i) : SV_Target {
    if (kind == 20) return float4(flat3.rgb, 1);
    float3 V = normalize(eye - i.p), N = normalize(i.n + 1e-6); if (dot(N, V) < 0) N = -N; float nv = max(dot(N, V), 0);
    if (mode > 0) { float3 c = mode == 1 ? hue(i.id.x) : mode == 2 ? hue((uint)mat) : hue(i.id.y); if (kind == 2 && mode == 3) c = .3; return float4(gam(c * (.35 + .65 * nv)) * 1.05, 1); }
    if (kind == 8) discard;
    float3 Ls = normalize(float3(.45, .5, .95)); float d = max(dot(N, Ls), 0), z = N.z * .5 + .5; float3 amb = lerp(lerp((float3).13, float3(.42, .46, .52), z), lerp((float3).05, float3(.10, .11, .15), z), night), sun = lerp(float3(1.05, 1, .92), float3(.10, .11, .15), night);
    float F = .04 + .96 * pow(1 - nv, 5); float3 S = sky(reflect(-V, N)), a = .1, em = 0; float gl = .25;
    if (kind == 2) { float al = max((i.id.z & 2) ? tint : .06, F); return float4(gam(.01 * amb + S * F), al); }
    if (kind == 3) { bool red = (i.id.z & 1) != 0; a = red ? float3(.24, .004, .004) : (float3).75; return float4(gam(a * (amb + sun * d * .4) + S * F), max(red ? .72 : .10, F)); }
    if (kind == 0 || kind == 9) {
        float4 tn = tones[i.id.y]; a = tn.rgb;
        if (tn.a > .5 && gen == 1) {
            a = paint; gl = 1; bool on = all(i.lv >= 0);
            if (liv == 2 && on) { float2 g = floor(i.lv * 24); if (fmod(g.x + g.y, 2) < 1) a = lerp(a, float3(.8, 0, .62), .35); }
            if (liv == 3) { float4 m = mask.Sample(smp, i.lv); a = lerp(a, m.rgb * m.rgb, m.a); }
            if (liv == 1 && on && all(i.lv <= 1)) { float4 m = mask.Sample(smp, i.lv); uint w, h; mask.GetDimensions(w, h); int bl = int(mask.Load(int3(min(int2(i.lv * float2(w, h)), int2(w, h) - 1), 0)).b * 255 + .5); uint ly = uint((bl + 2) / 8); if (ly < 32 && (layers >> ly & 1)) a = lerp(a, lerp(la, lb, smoothstep(.18, .3, m.g)), smoothstep(.18, .3, m.r)); }
        }
    } else if (kind == 4) { float k = smoothstep(.11, .05, i.ld); em = i.l * k; a = .32 * lerp(1, .6, k); if (dot(i.l, 1) > .01 && k < .05) a = .03; }
    else if (kind == 5) { a = .2; em = float3(1, .96, .88) * drl; }
    else if (kind == 6) a = sheeted && hasSheet ? pow(sheet.Sample(smp, i.uv).rgb, 2.2) : unknown(i.uv, 8);
    else if (kind == 7) { a = unknown(i.uv, 8); em = a * .12; }
    float3 c = a * (amb + sun * d) + S * F * gl * (gl > .9 ? 1 : .35); c *= .55 + .45 * smoothstep(-.35, .15, i.p.z + N.z * .2); c += em * lerp(1.15, 1.5, night); c /= 1 + max(max(c.r, c.g), c.b) * .18; return float4(gam(c), 1);
}
// линии, коробки мигалок и точки света
struct DI { float3 p : POSITION; float4 c : COLOR0; float2 q : TEXCOORD0; }; struct DO { float4 o : SV_Position; float4 c : COLOR0; float2 q : TEXCOORD0; };
DO dvs(DI i) { DO o; o.o = mul(VP, float4(i.p, 1)); o.c = i.c; o.q = i.q; return o; }
float4 dps(DO i) : SV_Target { float r = dot(i.q, i.q); if (r > 1) discard; return i.c.a > .5 ? float4(i.c.rgb, 1) : float4(i.c.rgb * pow(1 - r, 3) * .55, 0); }
