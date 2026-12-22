#version 330 core
in vec2 v_local_pos;
in vec2 v_size;
in float v_radius;
in vec4 v_color;

out vec4 o_frag_color;

void main() {
    float alpha = v_color.a;
    if (v_radius > 0.0) {
        vec2 half_size = v_size * 0.5;
        vec2 p         = abs(v_local_pos - half_size) - (half_size - vec2(v_radius));
        float dist     = length(max(p, 0.0)) + min(max(p.x, p.y), 0.0) - v_radius;
        alpha *= 1.0 - smoothstep(-0.5, 0.5, dist);
    }
    o_frag_color = vec4(v_color.rgb, alpha);
}
