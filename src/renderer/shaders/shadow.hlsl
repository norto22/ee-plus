/* sun shadows and ambient occlusion (shadow.c), for MSAA_N samples */
struct VI { float4 p : POSITION; float3 n : NORMAL; float4 d : COLOR0; float4 s : COLOR1;
            float2 t0 : TEXCOORD0; float2 t1 : TEXCOORD1; float2 t2 : TEXCOORD2; float2 t3 : TEXCOORD3; };
cbuffer SHC : register(b3) { row_major float4x4 wvl; float4 sa; };
cbuffer SAC : register(b4) { row_major float4x4 lvp; float4 proj, vpr, sun, prm, aop; };
Texture2D T0 : register(t0); SamplerState S0 : register(s0);
#if MSAA_N > 1
Texture2DMS<float, MSAA_N> LZ : register(t1); Texture2DMS<float4, MSAA_N> LN : register(t3);
#define LZL(p) LZ.Load(int2(p), 0)
#define LNL(p) LN.Load(int2(p), 0)
#else
Texture2D<float> LZ : register(t1); Texture2D<float4> LN : register(t3);
#define LZL(p) LZ.Load(int3(p, 0))
#define LNL(p) LN.Load(int3(p, 0))
#endif
Texture2D<float> SM : register(t2);
Texture2D<float> AO : register(t4);
SamplerComparisonState SC : register(s1);
struct SO { float4 p : SV_Position; float2 t : TEXCOORD0; };
SO vs_smap(VI i) { SO o; o.p = mul(float4(i.p.xyz, 1), wvl); o.t = i.t0; return o; }
void ps_smap(SO i) { if (T0.Sample(S0, i.t).a < sa.x) discard; }
/* view-space position of a pixel centre p with linear depth z */
float3 vpos(float2 p, float z) {
  float2 n = float2((p.x - vpr.x) / vpr.z * 2 - 1, 1 - (p.y - vpr.y) / vpr.w * 2);
  return float3((n.x - proj.z) * z / proj.x, (n.y - proj.w) * z / proj.y, z);
}
float zat(int2 p) { return abs(LZL(p)); }
/* lz > 0: ground (unlit, already in view space), lz < 0: a lit object (unit, building, tree) */
float4 ps_apply(float4 pos : SV_Position, float2 uv : TEXCOORD0) : SV_Target {
  int2 ip = int2(pos.xy);
  float zs = LZL(ip);
  if (zs == 0) discard;
  bool obj = zs < 0;
  float z = abs(zs);
  float3 P = vpos(pos.xy, z);
  float4 nc = LNL(ip);
  float3 N = nc.xyz;
  float nn = dot(N, N);
  N = nn > 0.01 ? N * rsqrt(nn) : normalize(-P);
  float f = 1;
  if (prm.w > 0) {
    float ndl = dot(N, sun.xyz), k = saturate(ndl * 4);
    if (k > 0) {
      float4 L = mul(float4(P + N * (prm.y * (1.5 - ndl)), 1), lvp);
      float2 t = float2(L.x * 0.5 + 0.5, 0.5 - L.y * 0.5);
      float ref = L.z - prm.z, vis = 0;
      [unroll] for (int j = 0; j < 4; j++)
        [unroll] for (int i = 0; i < 4; i++)
          vis += SM.SampleCmpLevelZero(SC, t + (float2(i, j) - 1.5) * prm.x, ref);
      f = 1 - sun.w * (1 - vis * (1.0 / 16)) * k;
    }
  }
/* ground pixels: the ambient occlusion of the 4x4 block around this pixel (the AO pass rotates its
   samples in a 4x4 pattern, so this average removes the pattern), only over pixels at about the
   same depth so it does not bleed across edges */
  if (aop.x > 0 && !obj) {
    float ao = 0, wsum = 0;
    [unroll] for (int by = -2; by < 2; by++)
      [unroll] for (int bx = -2; bx < 2; bx++) {
        int2 p2 = ip + int2(bx, by);
        float z2 = LZL(p2);
        float w = z2 > 0 && abs(z2 - z) < z * 0.03 ? 1 : 0;
        ao += AO.Load(int3(p2, 0)) * w; wsum += w;
      }
    f *= 1 - aop.y * ao / max(wsum, 1);
  }
  f = lerp(f, 1, saturate(nc.w));   /* drawn over by an icon, effect or mark without depth */
  return float4(f, f, f, 1);
}
/* ambient occlusion of a ground pixel: only units, buildings and trees occlude (lz < 0) - the
   ground's own bumps are already in its baked lighting */
float ps_ao(float4 pos : SV_Position, float2 uv : TEXCOORD0) : SV_Target {
  int2 ip = int2(pos.xy);
  float z = LZL(ip);
  if (z <= 0) return 0;
  float3 P = vpos(pos.xy, z);
  float3 N = LNL(ip).xyz;
  float nn = dot(N, N);
  N = nn > 0.01 ? N * rsqrt(nn) : normalize(-P);
  float3 T = normalize(cross(N, abs(N.y) < 0.9 ? float3(0, 1, 0) : float3(1, 0, 0))), B = cross(N, T);
  static const float bayer[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 };
  float a0 = (bayer[(ip.x & 3) + (ip.y & 3) * 4] + 0.5) * (6.2831853 / 16);
  float occ = 0;
  [unroll] for (int s = 0; s < 12; s++) {
    float a = a0 + s * 2.3999632, r = aop.z * (0.25 + 0.75 * (s + 0.5) / 12);
    float3 q = P + (T * cos(a) + B * sin(a)) * r + N * (r * 0.5);
    if (q.z <= 0.1) continue;
    float2 n = float2(q.x * proj.x / q.z + proj.z, q.y * proj.y / q.z + proj.w);
    float zo = LZL(int2(vpr.x + (n.x + 1) * 0.5 * vpr.z, vpr.y + (1 - n.y) * 0.5 * vpr.w));
    if (zo < 0) { zo = -zo; if (zo < q.z - 0.05) occ += saturate(aop.z / max(z - zo, 1e-3)) * saturate((q.z - zo) * 3); }
  }
  return saturate(occ * (1.0 / 12) * 1.6);
}
