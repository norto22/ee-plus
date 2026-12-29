/* the fixed-function pipeline of Direct3D 7, rectangles and text (d3d_device.c). SOFT: soft smoke and fire,
   compiled for every anti-aliasing level (MSAA_N samples). */
struct Light { float4 dif, spc, amb, pos, dir, att, spot; };
cbuffer VSC : register(b0) {
  row_major float4x4 wvp; row_major float4x4 wv; row_major float4x4 nm; row_major float4x4 tm0; row_major float4x4 tm1;
  float4 vp, hp, mdif, mamb, mspc, memi, gamb, fogp, misc;
  int4 f0, f1, f2, tc0, tc1;
  Light L[8];
};
cbuffer PSC : register(b1) { int4 c0, a0, c1, a1; float4 tf, fogc, fogt, at; int4 pf; float4 xm; float4 pl; float4 pu; float4 wn; float4 sv; float4 sf; };
#ifdef SOFT
#if MSAA_N > 1
Texture2DMS<float, MSAA_N> ZT : register(t3);
#define ZTL(p) ZT.Load(int2(p), 0)
#else
Texture2D<float> ZT : register(t3);
#define ZTL(p) ZT.Load(int3(p, 0))
#endif
#endif
cbuffer QC : register(b2) { float4 qdst, qsrc, qcol; int4 qmode; };
Texture2D T0 : register(t0); Texture2D T1 : register(t1); Texture1D Lut : register(t2);
SamplerState S0 : register(s0); SamplerState S1 : register(s1);
struct VI { float4 p : POSITION; float3 n : NORMAL; float4 d : COLOR0; float4 s : COLOR1;
            float2 t0 : TEXCOORD0; float2 t1 : TEXCOORD1; float2 t2 : TEXCOORD2; float2 t3 : TEXCOORD3; };
struct VO { float4 p : SV_Position; float4 d : COLOR0; float4 s : COLOR1; float4 t0 : TEXCOORD0; float4 t1 : TEXCOORD1;
            float2 f : TEXCOORD2; float4 v : TEXCOORD3; float3 n : TEXCOORD4; float4 m : TEXCOORD5; float4 b : TEXCOORD6; };
float2 pick(VI i, int k) { if (k == 1) return i.t1; if (k == 2) return i.t2; if (k == 3) return i.t3; return i.t0; }
float4 texc(VI i, int4 tc, float4x4 m, float3 vpos, float3 vn) {
  float4 c;
  if (tc.y == 1) c = float4(vn, 1);
  else if (tc.y == 2) c = float4(vpos, 1);
  else if (tc.y == 3) { float3 e = normalize(vpos + float3(0, 0, 1e-6)); c = float4(e - 2 * dot(e, vn) * vn, 1); }
  else c = float4(pick(i, tc.x), 1, 0);
  if (tc.z > 0) {
    c = mul(c, m);
    if (tc.w > 0) { float q = tc.z == 2 ? c.y : (tc.z == 3 ? c.z : c.w); if (abs(q) > 1e-8) c.xy /= q; }
  }
  return c;
}
float4 msrc(int s, float4 m, float4 d, float4 sp) { if (s == 1) return d; if (s == 2) return sp; return m; }
VO vs_main(VI i) {
  VO o;
  float4 dif = i.d.zyxw, spc = i.s.zyxw;
  float3 vpos = 0, vn = 0;
  if (f0.x != 0) {
    float w = (i.p.w > 1e-20 && i.p.w < 1e20) ? 1.0 / i.p.w : 1.0;
    float x = (i.p.x + 0.5 - vp.x) / vp.z * 2 - 1;
    float y = 1 - (i.p.y + 0.5 - vp.y) / vp.w * 2;
    o.p = float4(x * w, y * w, i.p.z * w, w);
    o.d = dif; o.s = spc; o.f = float2(spc.a, w); o.v = 0; o.n = 0; o.m = 0; o.b = 0;
  } else {
    float4 P = float4(i.p.xyz, 1);
/* 3.3: trees in the wind: the trunk bends with the square of the height, the leaves flutter a little */
    if (wn.w > 0) {
      float h = max(P.z, 0), b = wn.y * h * h;
      float s1 = sin(wn.x * 1.5 + wn.z) * 0.6 + sin(wn.x * 2.7 + wn.z * 1.7) * 0.4;
      float s2 = cos(wn.x * 1.2 + wn.z * 0.8);
      float fl = sin(wn.x * 5.3 + P.x * 3.1 + P.y * 2.3 + wn.z) * 0.25;
      P.x += b * (s1 + 0.6 + fl);
      P.y += b * (s2 * 0.5 + fl * 0.7);
    }
    o.p = mul(P, wvp);
    o.p.xy += hp.xy * o.p.w;
    vpos = mul(P, wv).xyz;
    vn = mul(i.n, (float3x3)nm);
    if (f2.y != 0 && dot(vn, vn) > 1e-12) vn = normalize(vn);
    if (f0.y != 0) {
      float4 Md = msrc(f1.x, mdif, dif, spc), Ma = msrc(f1.y, mamb, dif, spc);
      float4 Ms = msrc(f1.z, mspc, dif, spc), Me = msrc(f1.w, memi, dif, spc);
      float3 accA = 0, accD = 0, accS = 0, accP = 0;
      for (int k = 0; k < 8; k++) {
        if (k < f0.z) {
          float3 Ld; float att = 1;
          if (L[k].pos.w > 2.5) { Ld = -L[k].dir.xyz; }
          else {
            float3 v = L[k].pos.xyz - vpos; float dist = length(v); Ld = v / max(dist, 1e-6);
            att = dist > L[k].dir.w ? 0 : 1 / max(L[k].att.x + L[k].att.y * dist + L[k].att.z * dist * dist, 1e-6);
            if (L[k].pos.w > 1.5) {
              float rho = dot(-Ld, L[k].dir.xyz);
              float sp = rho > L[k].spot.x ? 1 : (rho <= L[k].spot.y ? 0 :
                         pow(saturate((rho - L[k].spot.y) / max(L[k].spot.x - L[k].spot.y, 1e-6)), L[k].att.w));
              att *= sp;
            }
          }
          accA += L[k].amb.rgb * att;
          float nl = dot(vn, Ld);
          if (nl > 0) {
            accD += L[k].dif.rgb * nl * att;
            if (L[k].pos.w <= 2.5) accP += L[k].dif.rgb * nl * att;
            if (f0.w != 0) {
              float3 H = f2.x != 0 ? normalize(normalize(-vpos) + Ld) : normalize(float3(0, 0, -1) + Ld);
              float nh = dot(vn, H);
              if (nh > 0) accS += L[k].spc.rgb * pow(nh, misc.x) * att;
            }
          }
        }
      }
      o.d = float4(saturate(Me.rgb + Ma.rgb * (gamb.rgb + accA) + Md.rgb * accD), Md.a);
      o.s = float4(saturate(Ms.rgb * accS), spc.a);
      o.m = Md; o.b = float4(Me.rgb + Ma.rgb * (gamb.rgb + accA) + Md.rgb * accP, 1);
    } else { o.d = dif; o.s = spc; o.m = 0; o.b = 0; }
    float d = f2.z != 0 ? length(vpos) : abs(vpos.z);
    float fog = spc.a;
    if (fogp.w == 1) fog = exp(-fogp.z * d);
    else if (fogp.w == 2) fog = exp(-(fogp.z * d) * (fogp.z * d));
    else if (fogp.w == 3) fog = saturate((fogp.y - d) / max(fogp.y - fogp.x, 1e-6));
    o.f = float2(fog, vpos.z);
    o.v = float4(vpos, f0.y != 0 ? 1 : 0); o.n = vn;
  }
  o.t0 = texc(i, tc0, tm0, vpos, vn);
  o.t1 = texc(i, tc1, tm1, vpos, vn);
  return o;
}
float4 targ(int a, float4 cur, float4 dif, float4 spc, float4 tex) {
  int s = a & 15; float4 r = cur;
  if (s == 0) r = dif; else if (s == 2) r = tex; else if (s == 3) r = tf; else if (s == 4) r = spc;
  if ((a & 16) != 0) r = 1 - r;
  if ((a & 32) != 0) r = r.aaaa;
  return r;
}
float4 top(int o, float4 x, float4 y, float4 dif, float4 tex, float4 cur) {
  if (o == 2) return x;
  if (o == 3) return y;
  if (o == 4) return x * y;
  if (o == 5) return saturate(2 * x * y);
  if (o == 6) return saturate(4 * x * y);
  if (o == 7) return saturate(x + y);
  if (o == 8) return saturate(x + y - 0.5);
  if (o == 9) return saturate(2 * (x + y - 0.5));
  if (o == 10) return saturate(x - y);
  if (o == 11) return saturate(x + y - x * y);
  if (o == 12) return lerp(y, x, dif.a);
  if (o == 13) return lerp(y, x, tex.a);
  if (o == 14) return lerp(y, x, tf.a);
  if (o == 15) return saturate(x + y * (1 - tex.a));
  if (o == 16) return lerp(y, x, cur.a);
  if (o == 18) return saturate(float4(x.rgb + x.a * y.rgb, x.a));
  if (o == 19) return saturate(float4(x.rgb * y.rgb, x.a + y.a));
  if (o == 20) return saturate(float4(x.rgb + (1 - x.a) * y.rgb, x.a));
  if (o == 21) return saturate(float4((1 - x.rgb) * y.rgb, x.a + y.a));
  if (o == 24) { float d = saturate(4 * dot(x.rgb - 0.5, y.rgb - 0.5)); return float4(d, d, d, d); }
  return x;
}
float4 stage(int4 c, int4 a, float4 cur, float4 dif, float4 spc, float4 tex) {
  float4 rc = top(c.x, targ(c.y, cur, dif, spc, tex), targ(c.z, cur, dif, spc, tex), dif, tex, cur);
  float ra = cur.a;
  if (a.x > 1) ra = top(a.x, targ(a.y, cur, dif, spc, tex), targ(a.z, cur, dif, spc, tex), dif, tex, cur).a;
  return float4(rc.rgb, ra);
}
struct PO { float4 c : SV_Target0; float4 z : SV_Target1; float4 n : SV_Target2; float4 w : SV_Target3; };
PO ps_main(VO i) {
  float3 gn = cross(ddx(i.v.xyz), ddy(i.v.xyz));
  float3 N = i.v.w > 0.5 && dot(i.n, i.n) > 1e-10 ? i.n : gn;
  N *= rsqrt(max(dot(N, N), 1e-30));
  if (dot(N, i.v.xyz) > 0) N = -N;
  float4 dif = i.d, spc = i.s;
  float3 hl = 0;
/* stage 6: the sun on lit objects worked out per pixel from the interpolated normal, plus a highlight */
  if (pl.x > 0 && i.b.w > 0.5 && dot(i.n, i.n) > 1e-10) {
    float3 Nl = normalize(i.n), accD = 0;
    float3 E = normalize(-i.v.xyz);
    for (int k = 0; k < 8; k++) {
      if (k < f0.z && L[k].pos.w > 2.5) {
        float3 Ld = -L[k].dir.xyz;
        float nl = dot(Nl, Ld);
        accD += L[k].dif.rgb * saturate(nl);
        if (pl.y > 0 && nl > 0) hl += L[k].dif.rgb * pow(saturate(dot(Nl, normalize(E + Ld))), 18) * saturate(nl * 4);
      }
    }
    float up = dot(Nl, pu.xyz);   /* sky light from above, darker underneath */
    float3 base = i.b.rgb * lerp(0.82, 1.12, saturate(up * 0.5 + 0.5));
    float rim = pow(1 - saturate(dot(Nl, E)), 3) * saturate(up + 0.6) * pl.z;   /* a soft rim on the edges */
    dif = float4(saturate(base + i.m.rgb * (accD * 1.08 + rim)), i.m.a);
  }
  float4 cur = dif;
  float4 t0 = 1, t1 = 1;
  if (pf.y != 0) t0 = T0.Sample(S0, i.t0.xy);
  if (pf.z != 0) t1 = T1.Sample(S1, i.t1.xy);
  if (c0.x > 1) {
    cur = stage(c0, a0, cur, dif, spc, t0);
    if (c1.x > 1) cur = stage(c1, a1, cur, dif, spc, t1);
  }
/* 3.3: terrain detail: the ground texture's brightness as a height, lit by the sun (stronger when zoomed in) */
  if (sv.w > 0 && pf.y != 0) {
    float2 du = ddx(i.t0.xy), dv = ddy(i.t0.xy), ts;
    T0.GetDimensions(ts.x, ts.y);
    float tpp = max(length(du * ts), length(dv * ts));
    float k = sv.w * saturate(1.5 - tpp * 0.15);
    if (k > 0.01) {
      const float3 lw = float3(0.3, 0.59, 0.11);
      float2 uv = i.t0.xy;   /* central differences over 3 pixels on a softer mip level: bumps, not pixel noise */
      float hx = (dot(T0.SampleBias(S0, uv + du * 1.5, 1).rgb, lw) - dot(T0.SampleBias(S0, uv - du * 1.5, 1).rgb, lw)) / 3;
      float hy = (dot(T0.SampleBias(S0, uv + dv * 1.5, 1).rgb, lw) - dot(T0.SampleBias(S0, uv - dv * 1.5, 1).rgb, lw)) / 3;
      float h0 = 0;
      float3 px_ = ddx(i.v.xyz), py_ = ddy(i.v.xyz);
      float3 g = (hx - h0) * px_ / max(dot(px_, px_), 1e-8) + (hy - h0) * py_ / max(dot(py_, py_), 1e-8);
      float d = -0.07 * dot(g, sv.xyz) / max(dot(N, sv.xyz), 0.35);   /* linear in the slope: no overall darkening */
      cur.rgb *= 1 + k * clamp(d, -0.28, 0.28);
    }
  }
  float fwa = fwidth(cur.a);
  if (at.w > 0 && t0.a < 0.004) discard;
  if (pf.x != 0) cur.rgb = saturate(cur.rgb + spc.rgb);
  if (pl.y > 0 && at.z == 0) cur.rgb = saturate(cur.rgb + hl * pl.y * (0.35 + 0.65 * saturate(dot(t0.rgb, float3(0.3, 0.59, 0.11)) * 1.4)));
  if (at.z > 0 && xm.y > 0) {   /* alpha to coverage: the cut-out edge becomes partial coverage */
    cur.a = saturate((cur.a - at.x / 255.0) / max(fwa, 1.0 / 255) + 0.5);
    if (cur.a <= 0) discard;
  } else if (at.z > 0) {
    float a8 = floor(saturate(cur.a) * 255 + 0.5), r = at.x; int f = (int)at.y; bool ok = true;
    if (f == 1) ok = false; else if (f == 2) ok = a8 < r; else if (f == 3) ok = a8 == r;
    else if (f == 4) ok = a8 <= r; else if (f == 5) ok = a8 > r; else if (f == 6) ok = a8 != r;
    else if (f == 7) ok = a8 >= r;
    if (!ok) discard;
  }
  if (fogc.w > 0) {
    float f = i.f.x;
    if (fogc.w > 1.5) {
      float d = abs(i.f.y);
      if (fogt.w == 1) f = exp(-fogt.z * d);
      else if (fogt.w == 2) f = exp(-(fogt.z * d) * (fogt.z * d));
      else f = saturate((fogt.y - d) / max(fogt.y - fogt.x, 1e-6));
    }
    cur.rgb = lerp(fogc.rgb, cur.rgb, saturate(f));
  }
  cur.a *= xm.x;
/* 3.3: soft smoke and fire: an upright sprite fades out where it meets what is behind it */
#ifdef SOFT
  if (sf.x > 0) {
    float zs = abs(ZTL(i.p.xy)), zf = abs(i.f.y);
    if (zs > 0 && abs(dot(normalize(gn), pu.xyz)) < 0.85) {
      float k = saturate((zs - zf) / sf.y);
      cur.a *= k; if (sf.z > 0) cur.rgb *= k;
    }
  }
#endif
  float cov = pf.w == 1 ? saturate(cur.a) : (pf.w == 2 ? saturate(max(cur.r, max(cur.g, cur.b))) : (pf.w == 3 ? 1 : 0));
  if (wn.w > 0) cov = -0.5;   /* a tree (the weather pass puts snow on it) */
  PO o; o.c = cur; o.z = float4(i.v.w > 0.5 ? -i.f.y : i.f.y, 0, 0, 0); o.n = float4(N, cov);
  /* where the game's own water is black (unexplored, the dark sea around campaign maps) it counts as clear: post.hlsl
     fades its effects with this */
  o.w = float4(abs(i.f.y), saturate(cur.a) * smoothstep(0.02, 0.10, max(cur.r, max(cur.g, cur.b))), 0, 0);
  return o;
}
struct TI { float2 p : POSITION; float2 uv : TEXCOORD0; float4 c : COLOR0; };
struct TO { float4 p : SV_Position; float2 uv : TEXCOORD0; float4 c : COLOR0; };
TO vs_text(TI i) { TO o; o.p = float4(i.p.x * qsrc.x - 1, 1 + i.p.y * qsrc.y, 0, 1); o.uv = i.uv; o.c = i.c; return o; }
float4 ps_text(TO i) : SV_Target { return float4(i.c.rgb, T0.Sample(S0, i.uv).a); }
struct TP { float4 c : SV_Target0; float4 w : SV_Target1; };
TP ps_text_ct(TO i) { float4 t = T0.Sample(S0, i.uv); TP o; o.c = float4(i.c.rgb, 1); o.w = t; return o; }
Texture2D Tb : register(t3);
float lum3(float3 c) { return dot(c, float3(0.3, 0.59, 0.11)); }
float3 contrast(float3 c, float4 pos, float allow) {
  if (allow < 0.999 || lum3(c) > 0.42) return c;
  int2 p = int2(pos.xy);
  float b = lum3(Tb.Load(int3(p, 0)).rgb) + lum3(Tb.Load(int3(p + int2(6, 0), 0)).rgb) + lum3(Tb.Load(int3(p - int2(6, 0), 0)).rgb)
          + lum3(Tb.Load(int3(p + int2(0, 7), 0)).rgb) + lum3(Tb.Load(int3(p - int2(0, 7), 0)).rgb);
  float k = saturate((0.36 - b * 0.2) / 0.10);
  float mx = max(c.r, max(c.g, c.b)), mn = min(c.r, min(c.g, c.b));
  float3 lt = lerp(c / max(mx, 0.05), float3(1, 1, 1), 0.45);
  if (c.b > c.r + c.g) lt = float3(0.55, 0.78, 1.0);
  if (mx - mn < 0.16) lt = float3(0.925, 0.894, 0.824);
  return lerp(c, lt, k);
}
float4 ps_text_ac(TO i) : SV_Target { return float4(contrast(i.c.rgb, i.p, i.c.a), T0.Sample(S0, i.uv).a); }
TP ps_text_ct_ac(TO i) { float4 t = T0.Sample(S0, i.uv); TP o; o.c = float4(contrast(i.c.rgb, i.p, i.c.a), 1); o.w = t; return o; }
struct QO { float4 p : SV_Position; float2 uv : TEXCOORD0; };
QO vs_quad(uint id : SV_VertexID) {
  float2 k = float2(id & 1, id >> 1); QO o;
  o.p = float4(lerp(qdst.x, qdst.z, k.x), lerp(qdst.y, qdst.w, k.y), qmode.w != 0 ? qsrc.x : 0, 1);
  o.uv = lerp(qsrc.xy, qsrc.zw, k); return o;
}
float4 ps_quad(QO i) : SV_Target {
  if (qmode.x == 0) return qcol;
  float4 c = T0.Sample(S0, i.uv);
  if (qmode.y != 0) {
    float3 u = c.rgb * (255.0 / 256.0) + 0.5 / 256.0;
    c.rgb = float3(Lut.Sample(S1, u.r).r, Lut.Sample(S1, u.g).g, Lut.Sample(S1, u.b).b);
  }
  if (qmode.z == 0) c.a = 1;
  return c;
}
/* 3.9: the minimap. The game's S x S texels (the map 128, the explored-area mask 64) at 512 x 512 with a Catmull-Rom
   filter (sharp edges, no blocks) and the colours a little stronger, so the players' dots stand out from the land.
   3.9.7: those dots, in the 64 layer: opaque and a strong colour or white. They are drawn sharp, a little larger and
   with a dark edge, over the smoothed rest. qcol: S, 1 = dots drawn sharp */
float4 mm_texel(int2 p) { return floor(T0.Load(int3(clamp(p, 0, (int)qcol.x - 1), 0)) * 255 + 0.5); }
bool mm_dot(float4 c) {
  float mx = max(c.r, max(c.g, c.b)), mn = min(c.r, min(c.g, c.b));
  return qcol.y > 0 && c.a >= 250 && (mx - mn >= 140 || mn >= 230);
}
float4 mm_weights(float t) {
  float t2 = t * t, t3 = t2 * t;
  return float4(-0.5 * t3 + t2 - 0.5 * t, 1.5 * t3 - 2.5 * t2 + 1, -1.5 * t3 + 2 * t2 + 0.5 * t, 0.5 * t3 - 0.5 * t2);
}
float4 ps_minimap(QO i) : SV_Target {
  float K = 512 / qcol.x;                                   /* output pixels per texel */
  float2 px = floor(i.p.xy), cell = floor(px / K), ph = px - cell * K;
  float2 t = (ph + 0.5) / K - 0.5, back = float2(t.x < 0 ? 1 : 0, t.y < 0 ? 1 : 0);
  int2 b = int2(cell - back);
  float4 wx = mm_weights(t.x + back.x), wy = mm_weights(t.y + back.y);
  float4 sum = 0;
  [unroll] for (int y = 0; y < 4; y++)
    [unroll] for (int x = 0; x < 4; x++) {
      float4 c = mm_texel(b + int2(x - 1, y - 1));
      if (mm_dot(c)) c = 0;
      float l = dot(c.rgb, float3(0.299, 0.587, 0.114));
      sum += float4((l + (c.rgb - l) * 1.3) * 1.06, c.a) * (wx[x] * wy[y]);
    }
  float4 r = clamp(sum, 0, 255);
  float4 edge = 0, body = 0;                                /* of the dots here and next to here, the last one counts */
  [unroll] for (int dy = -1; dy <= 1; dy++)
    [unroll] for (int dx = -1; dx <= 1; dx++) {
      float2 q = cell + float2(dx, dy);
      float4 c = mm_texel(int2(q));
      if (q.x >= 0 && q.y >= 0 && q.x < qcol.x && q.y < qcol.x && mm_dot(c)) {
        float2 lo = q * K - px, hi = px - (q * K + K - 1);  /* how far outside the dot's square */
        float o = max(max(lo.x, hi.x), max(lo.y, hi.y));
        if (o <= 3) edge = float4(floor(c.rgb / 4), 224);
        if (o <= 1) body = float4(c.rgb, 255);
      }
    }
  if (edge.a > 0) r = edge;
  if (body.a > 0) r = body;
  return r / 255;
}
