Texture2D<float4> g_SrcTexture : register(t0, space0);
RWTexture2D<float4> g_DstTexture : register(u0, space1);

cbuffer PushConstants : register(b0) {
    uint srcIdx;
    uint dstIdx;
    float alpha;
    uint _pad;
};

[numthreads(32, 32, 1)]
void CSMain(uint3 DTid : SV_DispatchThreadID) {
    uint2 coord = DTid.xy;
    float4 src = g_SrcTexture[coord];
    float a = src.a * alpha;
    g_DstTexture[coord] = float4(src.rgb * a, a);
}