struct PushConstants {
    float2 position;
    float2 size;
    float4 color;
};

ConstantBuffer<PushConstants> g_PC : register(b0);

struct MSVertex {
    float4 pos : SV_Position;
    float2 uv : TEXCOORD0;
};

[outputtopology("triangle")]
[numthreads(1, 1, 1)]
void MeshMain(
    uint gid : SV_GroupID,
    out indices uint3 tris[2],
    out vertices MSVertex verts[4])
{
    SetMeshOutputCounts(4, 2);

    float x0 = g_PC.position.x - g_PC.size.x * 0.5;
    float x1 = g_PC.position.x + g_PC.size.x * 0.5;
    float y0 = g_PC.position.y - g_PC.size.y * 0.5;
    float y1 = g_PC.position.y + g_PC.size.y * 0.5;

    verts[0].pos = float4(x0, y0, 0.5, 1.0);
    verts[0].uv = float2(0, 1);
    verts[1].pos = float4(x1, y0, 0.5, 1.0);
    verts[1].uv = float2(1, 1);
    verts[2].pos = float4(x0, y1, 0.5, 1.0);
    verts[2].uv = float2(0, 0);
    verts[3].pos = float4(x1, y1, 0.5, 1.0);
    verts[3].uv = float2(1, 0);

    tris[0] = uint3(0, 1, 2);
    tris[1] = uint3(2, 1, 3);
}