struct PSInput {
    float4 pos : SV_POSITION;
    float2 uv : TEXCOORD0;
};

Texture2D<float4> g_Texture : register(t0);
SamplerState g_Sampler : register(s0);

float4 PSMain(PSInput input) : SV_TARGET {
    return g_Texture.SampleLevel(g_Sampler, input.uv, 0);
}