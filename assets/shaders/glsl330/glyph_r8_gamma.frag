#version 330 core
uniform sampler2D u_atlas_r8;

in vec2 v_uv;
in vec4 v_color;

out vec4 o_frag_color;

void main() {
    float cov = texture(u_atlas_r8, v_uv).r;
    // Matches SimdCpuBackend gamma = 1.8 contrast curve for GPU/CPU parity.
    float gamma_cov = pow(cov, 1.0 / 1.8);
    o_frag_color    = vec4(v_color.rgb, v_color.a * gamma_cov);
}
