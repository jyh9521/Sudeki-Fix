// The shader of brightness.cpp, whose bytes are in brightness_shader.hpp:
//   fxc /nologo /T ps_2_0 /E main /O3 /Qstrip_reflect /Qstrip_debug /Vn kBrightnessShader /Fh brightness_shader.hpp brightness.hlsl
sampler2D picture : register(s0);
sampler2D curve : register(s1);  // 256x1, one entry per level

float4 main(float2 at : TEXCOORD0) : COLOR {
    const float3 level = tex2D(picture, at).rgb * (255.0 / 256.0) + 0.5 / 256.0;
    return float4(tex2D(curve, float2(level.r, 0.5)).r, tex2D(curve, float2(level.g, 0.5)).g, tex2D(curve, float2(level.b, 0.5)).b, 1);
}
