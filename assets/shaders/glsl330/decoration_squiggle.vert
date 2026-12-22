#version 330 core
// Uyawa GLSL 330 Pass 2: Analytical Sine-Wave Diagnostic Squiggles
layout(location = 0) in vec4 a_params;   // x, y, width, amplitude
layout(location = 1) in float a_wave;    // wavelength (pixels)
layout(location = 2) in vec4 a_color;    // normalized RGBA

uniform vec2 u_viewport;

out vec2 v_local;
out float v_amp;
out float v_wave;
out vec4 v_color;

void main() {
    float band_h = a_params.w * 2.0 + 3.0;
    vec2 corner  = vec2(float(gl_VertexID & 1), float((gl_VertexID >> 1) & 1));
    vec2 origin  = vec2(a_params.x, a_params.y - band_h * 0.5);
    vec2 px      = origin + corner * vec2(a_params.z, band_h);
    vec2 ndc     = (px / u_viewport) * 2.0 - 1.0;
    gl_Position  = vec4(ndc.x, -ndc.y, 0.0, 1.0);
    v_local      = vec2(corner.x * a_params.z, (corner.y - 0.5) * band_h);
    v_amp        = a_params.w;
    v_wave       = a_wave;
    v_color      = a_color;
}
