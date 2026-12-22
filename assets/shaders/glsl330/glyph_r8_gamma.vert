#version 330 core
// Uyawa GLSL 330 Pass 3: Instanced R8 Stem-Darkened Linear-Gamma Text
layout(location = 0) in vec4 a_dst_rect;   // x, y, w, h (pixels)
layout(location = 1) in vec4 a_src_uv;     // u0, v0, u1, v1 (normalized atlas coords)
layout(location = 2) in vec4 a_color;      // normalized RGBA

uniform vec2 u_viewport;

out vec2 v_uv;
out vec4 v_color;

void main() {
    vec2 corner = vec2(float(gl_VertexID & 1), float((gl_VertexID >> 1) & 1));
    vec2 px     = a_dst_rect.xy + corner * a_dst_rect.zw;
    vec2 ndc    = (px / u_viewport) * 2.0 - 1.0;
    gl_Position = vec4(ndc.x, -ndc.y, 0.0, 1.0);
    v_uv        = mix(a_src_uv.xy, a_src_uv.zw, corner);
    v_color     = a_color;
}
