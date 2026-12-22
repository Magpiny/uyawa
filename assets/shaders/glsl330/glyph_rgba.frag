#version 330 core
uniform sampler2D u_atlas_rgba;
in vec2 v_uv;
out vec4 o_frag_color;

void main() {
    o_frag_color = texture(u_atlas_rgba, v_uv);
}
