// Uyawa HLSL SM 5.0 Pass 3: Instanced R8 Stem-Darkened Linear-Gamma Text (Windows x64 & ARM64)
cbuffer FrameConstants : register(b0) {
    float2 u_viewport;
    float2 u_pad;
};

Texture2D<float> u_atlas_r8 : register(t0);
SamplerState     u_sampler  : register(s0);

struct VsIn {
    uint   vertex_id : SV_VertexID;
    float4 dst_rect  : INSTANCE_RECT;
    float4 src_uv    : INSTANCE_UV;
    float4 color     : INSTANCE_COLOR;
};

struct PsIn {
    float4 pos   : SV_Position;
    float2 uv    : TEXCOORD0;
    float4 color : COLOR0;
};

PsIn vs_main(VsIn input) {
    float2 corner = float2(float(input.vertex_id & 1U), float((input.vertex_id >> 1U) & 1U));
    float2 px     = input.dst_rect.xy + corner * input.dst_rect.zw;
    float2 ndc    = (px / u_viewport) * 2.0F - 1.0F;
    PsIn out_v;
    out_v.pos   = float4(ndc.x, -ndc.y, 0.0F, 1.0F);
    out_v.uv    = lerp(input.src_uv.xy, input.src_uv.zw, corner);
    out_v.color = input.color;
    return out_v;
}

float4 ps_main(PsIn input) : SV_Target {
    float cov       = u_atlas_r8.Sample(u_sampler, input.uv);
    float gamma_cov = pow(cov, 1.0F / 1.8F);
    return float4(input.color.rgb, input.color.a * gamma_cov);
}
