// Uyawa HLSL SM 5.0 Pass 1: Instanced Solid & SDF Rounded Rectangles (Windows x64 & ARM64)
cbuffer FrameConstants : register(b0) {
    float2 u_viewport;
    float2 u_pad;
};

struct VsIn {
    uint   vertex_id : SV_VertexID;
    float4 rect      : INSTANCE_RECT;
    float  radius    : INSTANCE_RADIUS;
    float4 color     : INSTANCE_COLOR;
};

struct PsIn {
    float4 pos       : SV_Position;
    float2 local_pos : TEXCOORD0;
    float2 size      : TEXCOORD1;
    float  radius    : TEXCOORD2;
    float4 color     : COLOR0;
};

PsIn vs_main(VsIn input) {
    float2 corner = float2(float(input.vertex_id & 1U), float((input.vertex_id >> 1U) & 1U));
    float2 px     = input.rect.xy + corner * input.rect.zw;
    float2 ndc    = (px / u_viewport) * 2.0F - 1.0F;
    PsIn out_v;
    out_v.pos       = float4(ndc.x, -ndc.y, 0.0F, 1.0F);
    out_v.local_pos = corner * input.rect.zw;
    out_v.size      = input.rect.zw;
    out_v.radius    = input.radius;
    out_v.color     = input.color;
    return out_v;
}

float4 ps_main(PsIn input) : SV_Target {
    float alpha = input.color.a;
    if (input.radius > 0.0F) {
        float2 half_size = input.size * 0.5F;
        float2 p         = abs(input.local_pos - half_size) - (half_size - float2(input.radius, input.radius));
        float dist       = length(max(p, 0.0F)) + min(max(p.x, p.y), 0.0F) - input.radius;
        alpha *= 1.0F - smoothstep(-0.5F, 0.5F, dist);
    }
    return float4(input.color.rgb, alpha);
}
