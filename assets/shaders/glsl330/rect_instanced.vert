#version 330 core
// Uyawa GLSL 330 Pass 1: Instanced Solid & SDF Rounded Rectangles
layout(location = 0) in vec4 a_rect;         // x, y, w, h (pixels)
layout(location = 1) in float a_radius;      // corner radius (pixels)
layout(location = 2) in vec4 a_color;        // normalized RGBA

uniform vec2 u_viewport;

out vec2 v_local_pos;
out vec2 v_size;
out float v_radius;
out vec4 v_color;

void main() {
    vec2 corner = vec2(float(gl_VertexID & 1), float((gl_VertexID >> 1) & 1));
    vec2 px     = a_rect.xy + corner * a_rect.zw;
    vec2 ndc    = (px / u_viewport) * 2.0 - 1.0;
    gl_Position = vec4(ndc.x, -ndc.y, 0.0, 1.0);
    v_local_pos = corner * a_rect.zw;
    v_size      = a_rect.zw;
    v_radius    = a_radius;
    v_color     = a_color;
}
