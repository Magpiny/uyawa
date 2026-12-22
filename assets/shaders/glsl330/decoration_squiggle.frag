#version 330 core
in vec2 v_local;
in float v_amp;
in float v_wave;
in vec4 v_color;

out vec4 o_frag_color;

void main() {
    float wave_y = sin(v_local.x * (6.2831853 / max(v_wave, 1.0))) * v_amp;
    float dist   = abs(v_local.y - wave_y);
    float alpha  = 1.0 - smoothstep(0.45, 1.15, dist);
    o_frag_color = vec4(v_color.rgb, v_color.a * alpha);
}
