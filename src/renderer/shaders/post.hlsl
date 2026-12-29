/* the look of the 3D world: water, weather, light (post.c), for MSAA_N samples */
#if MSAA_N > 1
Texture2DMS<float, MSAA_N> LZ : register(t1);
#define LZL(p) LZ.Load(int2(p), 0)
#else
Texture2D<float> LZ : register(t1);
#define LZL(p) LZ.Load(int3(p, 0))
#endif
#if MSAA_N > 1
Texture2DMS<float2, MSAA_N> LW : register(t4);
#define LWL(p) LW.Load(int2(p), 0)
#else
Texture2D<float2> LW : register(t4);
#define LWL(p) LW.Load(int3(p, 0))
#endif
#if MSAA_N > 1
Texture2DMS<float4, MSAA_N> LN : register(t5);
#define LNL(p) LN.Load(int2(p), 0)
#else
Texture2D<float4> LN : register(t5);
#define LNL(p) LN.Load(int3(p, 0))
#endif
Texture2D SC : register(t0); Texture2D B0 : register(t2); Texture2D B1 : register(t3);
SamplerState SL : register(s0);
cbuffer PC : register(b5) {
  float4 dst, src, px;       /* quad (NDC), source uv rect, x y = source texel, z w = target size */
  float4 wb, grade, shade;   /* white balance rgb + saturation; contrast, exposure, bloom threshold, bloom strength; shadow tint rgb */
  float4 haze, zr, wx, cam;  /* haze rgb + amount; near/far z, view rect y0 y1; weather type, amount, time, -; camera px, view x0 x1 */
  float4 pj, vq, sunv;       /* projection _11 _22 _31 _32; 3D view x y w h; towards the sun (view space) + strength */
  float4 r0, r1, r2, tr;     /* the camera: rows of its rotation and its translation (view = world * R + t) */
  float4 wp;                 /* water: on, strength, reflections, foam */
  float4 fx0, fx1;           /* 3.3: cloud shadows, snow on objects, wetness, snow on the ground; lights, heat shimmer, rain now, - */
  float4 lp[12], lc[12];     /* fires: view position + reach; colour + strength */
};
struct QO { float4 p : SV_Position; float2 uv : TEXCOORD0; };
QO vs_post(uint id : SV_VertexID) {
  float2 k = float2(id & 1, id >> 1); QO o;
  o.p = float4(lerp(dst.x, dst.z, k.x), lerp(dst.y, dst.w, k.y), 0, 1);
  o.uv = lerp(src.xy, src.zw, k); return o;
}
float lum(float3 c) { return dot(c, float3(0.2126, 0.7152, 0.0722)); }
float hash(float2 p) { p = frac(p * float2(123.34, 456.21)); p += dot(p, p + 45.32); return frac(p.x * p.y); }
float vnoise(float2 p) {
  float2 i = floor(p), f = frac(p); f = f * f * (3 - 2 * f);
  return lerp(lerp(hash(i), hash(i + float2(1, 0)), f.x), lerp(hash(i + float2(0, 1)), hash(i + 1), f.x), f.y);
}
/* view-space position of pixel p at view depth z, and back */
float3 vpos(float2 p, float z) {
  float2 n = float2((p.x - vq.x) / vq.z * 2 - 1, 1 - (p.y - vq.y) / vq.w * 2);
  return float3((n.x - pj.z) * z / pj.x, (n.y - pj.w) * z / pj.y, z);
}
float2 vpix(float3 q) {
  float2 n = float2(q.x * pj.x / q.z + pj.z, q.y * pj.y / q.z + pj.w);
  return float2(vq.x + (n.x + 1) * 0.5 * vq.z, vq.y + (1 - n.y) * 0.5 * vq.w);
}
/* water: moving waves (normal from a sum of travelling sine waves in world space), the sky and the
   units / buildings / trees reflected (screen-space), sun glints, lighter shallows and foam along the shore */
static float g_wk;
bool is_water(int2 ip, out float lwz, out float zs) {
  float2 w = wp.x > 0 ? LWL(ip) : 0; lwz = w.x; zs = LZL(ip);
  g_wk = saturate(w.y / 0.45);   /* where the game fades its water out, so do the effects */
  return lwz > 0 && g_wk > 0.01 && !(zs < 0 && -zs < lwz - 0.05);
}
float3 water(float2 pp, float3 c0, float lwz, float zs, bool full) {
  float3 c = c0;
  float t = wx.z;
  float3 P = vpos(pp, lwz);
  float3 q = P - tr.xyz;
  float2 W = float2(dot(q, r0.xyz), dot(q, r1.xyz));
  static const float4 wd[4] = { float4(0.8, 0.6, 2.2, 1.3), float4(-0.5, 0.85, 3.1, 1.7), float4(0.95, -0.3, 5.3, 2.3), float4(-0.2, -0.98, 7.9, 2.9) };
  static const float wa[4] = { 0.05, 0.035, 0.02, 0.012 };
  float2 g = 0;
  [unroll] for (int k = 0; k < 4; k++) g += wa[k] * wd[k].z * cos(dot(wd[k].xy, W) * wd[k].z + t * wd[k].w) * wd[k].xy;
  g *= wp.y;
  float3 nw = normalize(float3(-g, 1));
  float3 N = normalize(nw.x * r0.xyz + nw.y * r1.xyz + nw.z * r2.xyz);
  float3 E = normalize(-P);
  float ndv = saturate(dot(N, E));
  float3 sky = lerp(haze.rgb, float3(0.42, 0.60, 0.84), 0.75);
  float fr = 0.10 + 0.5 * pow(1 - ndv, 3);
  float3 refl = sky; float hit = 0;
  if (full && wp.z > 0) {
    float3 R = reflect(-E, N);
    [loop] for (int s = 1; s <= 22; s++) {
      float3 Q = P + R * (0.04 * s + 0.012 * s * s);
      if (Q.z < 0.1) break;
      float2 sp = vpix(Q);
      if (sp.x < vq.x || sp.y < vq.y || sp.x >= vq.x + vq.z || sp.y >= vq.y + vq.w) break;
      float zo = LZL(int2(sp));
      if (zo < 0 && Q.z > -zo + 0.02 && Q.z + zo < 1.2) {
        refl = SC.Load(int3(sp, 0)).rgb;
        float2 e = min(sp - vq.xy, vq.xy + vq.zw - sp);
        hit = saturate(min(e.x, e.y) / 40) * (1 - s / 23.0) * wp.z;
        break;
      }
    }
  }
  c = lerp(c, sky, fr * 0.35 * wp.y);
  c = lerp(c, c * c * 1.25, 0.18 * wp.y);
  c = lerp(c, refl * 0.85, saturate(hit * (fr + 0.3)));
  float3 H = normalize(E + sunv.xyz);
  c += float3(1.0, 0.95, 0.85) * pow(saturate(dot(N, H)), 220) * 2.5 * sunv.w * wp.y;
  if (zs > 0 && wp.w > 0) {
    float dep = max(zs - lwz, 0);
    float sh = saturate(1 - dep / 1.4);
    c = lerp(c, c * float3(0.92, 1.08, 1.04) + float3(0.0, 0.03, 0.03), sh * 0.6);
    float n = vnoise(W * 3.0 + float2(t * 0.25, -t * 0.18)) + 0.5 * vnoise(W * 7.0 - t * 0.4);
    float band = sin(dep * 16 - t * 1.7 + n * 2.5) * 0.5 + 0.5;
    float foam = smoothstep(0.55, 0.05, dep) * smoothstep(0.45, 1.0, n * 0.75 + band * 0.5);
    c = lerp(c, float3(0.90, 0.94, 0.96), saturate(foam) * 0.6 * wp.w);
  }
  return lerp(c0, c, g_wk);
}
/* bright pass at quarter size: 4 bilinear taps = a 4x4 box; pixels without 3D add nothing */
float4 ps_bright(QO i) : SV_Target {
  float2 t = px.xy;
  float3 c = 0; float n = 0;
  [unroll] for (int k = 0; k < 4; k++) {
    float2 o = float2(k & 1 ? 1 : -1, k & 2 ? 1 : -1) * t;
    float2 uv = i.uv + o;
    int2 ip = int2(uv * px.zw);
    if (LZL(ip) != 0) { c += SC.SampleLevel(SL, uv, 0).rgb; n += 1; }
  }
  if (n == 0) return 0;
  c /= n;
  { int2 ic = int2(i.uv * px.zw); float lwz, zs; if (is_water(ic, lwz, zs)) c = water(ic + 0.5, c, lwz, zs, false); }
  float l = lum(c), w = saturate((l - grade.z) / max(1 - grade.z, 0.05));
  return float4(c * w * w, 1);
}
float4 ps_down(QO i) : SV_Target {
  float2 t = px.xy; float3 c = 0;
  [unroll] for (int k = 0; k < 4; k++) c += SC.SampleLevel(SL, i.uv + float2(k & 1 ? 1 : -1, k & 2 ? 1 : -1) * t, 0).rgb;
  return float4(c * 0.25, 1);
}
/* 9-tap gaussian as 5 bilinear taps; px.xy = one texel along the blur direction */
float4 ps_blur(QO i) : SV_Target {
  float2 d = px.xy;
  float3 c = SC.SampleLevel(SL, i.uv, 0).rgb * 0.2270270;
  c += (SC.SampleLevel(SL, i.uv + d * 1.3846154, 0).rgb + SC.SampleLevel(SL, i.uv - d * 1.3846154, 0).rgb) * 0.3162162;
  c += (SC.SampleLevel(SL, i.uv + d * 3.2307692, 0).rgb + SC.SampleLevel(SL, i.uv - d * 3.2307692, 0).rgb) * 0.0702703;
  return float4(c, 1);
}
/* falling snow: three layers of flakes in a grid of cells, each layer a different size, speed and parallax */
float snow(float2 p, float t) {
  float a = 0;
  [unroll] for (int L = 0; L < 3; L++) {
    float s = L == 0 ? 1.0 : (L == 1 ? 0.72 : 0.5);
    float cell = 96 * s;
    float2 q = (p + cam.xy * (0.55 + 0.25 * L)) / cell;
    q.y -= t * (0.55 + 0.25 * L) / s * 0.35;
    q.x += sin(t * 0.6 + q.y * 1.7 + L * 2.1) * 0.18;
    float2 id = floor(q), f = frac(q);
    float h = hash(id + L * 17.0);
    if (h < 1 - wx.y * (0.55 + 0.2 * L)) continue;
    float2 c = 0.2 + 0.6 * float2(hash(id + 3.1 + L), hash(id + 7.7 + L));
    float r = (4.6 - L * 0.9) / cell;
    float d = length((f - c) * float2(1, 1));
    a += smoothstep(r, r * 0.2, d) * (1.0 - 0.12 * L);
  }
  return saturate(a);
}
/* rain: thin slanted streaks in tall cells */
float rain(float2 p, float t) {
  float a = 0;
  [unroll] for (int L = 0; L < 3; L++) {
    float2 cs = float2(28, 190) * (1 - 0.18 * L);
    float2 q = p + cam.xy * (0.7 + 0.2 * L);
    q.x += q.y * 0.18;
    q /= cs;
    q.y -= t * (5.5 + 1.5 * L);
    float2 id = floor(q), f = frac(q);
    float h = hash(id + L * 11.0);
    if (h < 1 - wx.y * 0.55) continue;
    float x0 = 0.15 + 0.7 * hash(id + 5.3 + L), y0 = 0.6 * hash(id + 9.1 + L);
    float w = 1.5 / cs.x, len = 0.36;
    float k = smoothstep(w, 0, abs(f.x - x0)) * smoothstep(0, 0.05, f.y - y0) * smoothstep(len, len - 0.15, f.y - y0);
    a += k * (0.8 - 0.15 * L);
  }
  return saturate(a);
}
float4 ps_final(QO i) : SV_Target {
  int2 ip = int2(i.p.xy);
  float zs0 = LZL(ip), z = abs(zs0);
  if (z == 0) discard;
  float t = wx.z;
  float3 P = vpos(i.p.xy, z);
  float2 sp = i.p.xy;
  int nl = (int)fx1.x;
/* 3.3: the air above a fire shimmers: the picture is read a few pixels off, in a column over the flames */
  if (nl > 0 && fx1.y > 0) {
    float am = 0;
    [loop] for (int k = 0; k < nl; k++) {
      float2 q = vpix(lp[k].xyz);
      float pr = max(lp[k].w * 0.22 * pj.y / lp[k].z * vq.w * 0.5, 6.0);
      float2 d = sp - q;
      am += saturate(1 - abs(d.x) / pr) * saturate(1 + d.y / (3.5 * pr)) * saturate(1 - d.y / (0.4 * pr)) * lc[k].w;
    }
    am = saturate(am) * fx1.y;
    if (am > 0.01) {
      float s = vq.w / 1440;
      float2 nq = sp * (0.05 / s);
      float2 o = float2(vnoise(nq + float2(0, t * 5)), vnoise(nq + float2(31.7, t * 5))) - 0.5;
      sp = clamp(sp + o * am * 8 * s, vq.xy + 0.5, vq.xy + vq.zw - 1.5);
    }
  }
  float3 c = SC.Load(int3(sp, 0)).rgb;
  float lwz, zsw; bool wat = is_water(ip, lwz, zsw);
  if (wat) c = water(i.p.xy, c, lwz, zsw, true);
  float3 q3 = P - tr.xyz;
  float2 W = float2(dot(q3, r0.xyz), dot(q3, r1.xyz));
  float4 nc = LNL(ip);
  float3 N = dot(nc.xyz, nc.xyz) > 0.01 ? normalize(nc.xyz) : r2.xyz;
  bool obj = zs0 < 0;
  float up = dot(N, r2.xyz);
/* 3.3: snow settles: on roofs, rocks and other tops, speckled on trees, in growing patches on the ground */
  if (!wat && (fx0.y > 0 || fx0.w > 0)) {
    float l0 = lum(c);
    float3 sc = float3(0.93, 0.95, 1.0) * saturate(0.22 + l0 * 2.3);   /* as bright as the light there (dark under the fog of war) */
    float vis = smoothstep(0.012, 0.08, l0);
    float n = vnoise(W * 4.0) * 0.6 + vnoise(W * 11.0) * 0.4;
    float s = 0;
    if (obj) s = nc.w < -0.25 ? fx0.y * smoothstep(0.06, 0.26, l0 + (n - 0.5) * 0.12) * 0.8 : fx0.y * smoothstep(0.5, 0.8, up + (n - 0.5) * 0.25);
    else s = saturate((fx0.w * 1.3 - n) / 0.3) * smoothstep(0.5, 0.8, up);
    c = lerp(c, sc, s * 0.88 * vis);
  }
/* 3.3: rain: the ground gets darker, puddles mirror the sky and the sun, then it dries */
  if (!wat && fx0.z > 0) {
    float wet = fx0.z;
    if (!obj) {
      float pn = vnoise(W * 0.8) * 0.65 + vnoise(W * 2.6) * 0.35;
      float lit = saturate(lum(c) * 4);   /* nothing to mirror under the fog of war */
      float pud = smoothstep(0.60, 0.74, pn) * saturate(wet * 1.5 - 0.3) * smoothstep(0.9, 0.97, up) * lit;
      c *= lerp(1, 0.80, wet);
      float3 E = normalize(-P);
      float2 rp = fx1.z > 0 ? (float2(vnoise(W * 9 + t * 3), vnoise(W * 9 - t * 3 + 5)) - 0.5) * 0.10 * fx1.z : 0;
      float3 Nw = normalize(r2.xyz + rp.x * r0.xyz + rp.y * r1.xyz);
      float fr = 0.14 + 0.6 * pow(1 - saturate(dot(Nw, E)), 3);
      float3 sky = lerp(haze.rgb, float3(0.55, 0.62, 0.72), 0.6) * 0.75;
      c = lerp(c, sky, pud * fr);
      float3 H = normalize(E + sunv.xyz);
      c += float3(1, 0.96, 0.88) * pow(saturate(dot(Nw, H)), 160) * (pud * 1.2 + wet * 0.08) * sunv.w;
      c += sky * 0.05 * wet * lit * pow(1 - saturate(dot(N, E)), 2);
    } else c *= lerp(1, 0.90, wet);
  }
/* 3.3: cloud shadows drift across the map */
  if (fx0.x > 0) {
    float2 cw = W * 0.045 + float2(t * 0.016, t * 0.009);
    float n = vnoise(cw) * 0.6 + vnoise(cw * 2.3 + 3.7) * 0.3 + vnoise(cw * 5.1) * 0.1;
    c *= 1 - fx0.x * 0.30 * smoothstep(0.46, 0.70, n);
  }
/* 3.3: fires and explosions light up what is around them */
  if (nl > 0) {
    float3 add = 0;
    [loop] for (int k = 0; k < nl; k++) {
      float3 d = lp[k].xyz - P; float dist = length(d);
      float a = saturate(1 - dist / lp[k].w); a *= a;
      if (a > 0) add += lc[k].rgb * (a * (0.35 + 0.65 * saturate(dot(N, d / max(dist, 1e-4)) + 0.2)) * lc[k].w);
    }
    c = c * (1 + add * 1.7) + add * 0.06;
  }
/* colour per epoch: white balance, saturation, a soft S-curve, a tint in the shadows */
  c *= grade.y;
  c *= wb.rgb;
  float l = lum(c);
  c = lerp(l.xxx, c, wb.w);
  c = saturate(c);
  c = lerp(c, c * c * (3 - 2 * c), grade.x);
  c += shade.rgb * (1 - saturate(l * 2.2)) * 0.5;
/* distance haze: towards the far edge of the view */
  float zn = zr.x, zf = zr.y;
  float zt = abs(LZL(int2((cam.z + cam.w) * 0.5, zr.z + (zr.w - zr.z) * 0.06)));
  float zb = abs(LZL(int2((cam.z + cam.w) * 0.5, zr.z + (zr.w - zr.z) * 0.88)));
  if (zt > 0 && zb > 0 && zt > zb) { zn = zb; zf = zt; }
  float hz = zf > zn ? saturate((z - zn) / (zf - zn)) : 0;
/* 3.9.1: the air between the camera and the far land - it gathers smoothly (not a band), the far land
   loses colour and contrast first, and the air is lighter towards the horizon. Unexplored (black) land
   stays dark (3.3). */
  float keep = saturate(lum(c) * 5 + 0.1);
  float ae = haze.w * (1 - exp(-2.6 * hz * hz)) / (1 - exp(-2.6));
  float3 air = haze.rgb * (0.94 + 0.14 * hz);
  c = lerp(c, lum(c).xxx * 0.55 + c * 0.45, saturate(ae * 1.6) * 0.5 * keep);
  c = lerp(c, air, ae * keep);
/* 3.9.1: ground mist: thin patches lying on the land that drift slowly (world-fixed, so they stay on the
   land when the camera moves), denser towards the distance; units, trees and buildings stand out of it.
   Its amount comes with the age and the weather. */
  if (wx.w > 0) {
    float2 mw = W * 0.05 + float2(t * 0.012, -t * 0.007);
    float n = vnoise(mw) * 0.6 + vnoise(mw * 2.6 + 5.3) * 0.4;
    float m = wx.w * smoothstep(0.38, 0.80, n) * (0.30 + 0.70 * hz) * keep * (zs0 < 0 ? 0.3 : 1.0);
    c = lerp(c, lerp(air, float3(0.90, 0.92, 0.95), 0.4), saturate(m * 1.6) * 0.42);
  }
/* bloom: quarter size (tight) and sixteenth size (wide) */
  float2 uv = i.p.xy / px.zw;
  float3 b = B0.SampleLevel(SL, uv, 0).rgb * 0.65 + B1.SampleLevel(SL, uv, 0).rgb * 0.55;
  c += b * grade.w;
/* weather */
  if (wx.x == 1) {
    c = lerp(c, c * float3(0.94, 0.98, 1.06) + 0.03, wx.y * 0.6);
    c = lerp(c, float3(0.97, 0.98, 1.0), snow(i.p.xy, wx.z) * 0.85);
  } else if (wx.x == 2) {
    float g = lum(c);
    c = lerp(c, lerp(g.xxx, c, 0.8) * float3(0.86, 0.9, 0.96), wx.y * 0.8);
    c = lerp(c, float3(0.80, 0.86, 0.92), rain(i.p.xy, wx.z) * 0.6);
  }
  return float4(saturate(c), 1);
}
