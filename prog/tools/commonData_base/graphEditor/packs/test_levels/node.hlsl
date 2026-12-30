float4 pack_test_levels_remap(float4 v, pack_test_levels_params p)
{
  float4 t = saturate((v - p.in_low) / max(p.in_high - p.in_low, 1e-5));
  return lerp(p.out_low, p.out_high, pow(t, p.gamma.xxxx));
}

void pack_test_levels_block(TexgenIn i, pack_test_levels_params p, float4 in_src, out float4 o_res)
{
  o_res = float4(pack_test_levels_remap(in_src, p).rgb, in_src.a);
}
