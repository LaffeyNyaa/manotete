#version 440

layout(location = 0) in vec2 a_position;
layout(location = 1) in vec2 a_uv;
layout(location = 2) in vec4 a_color;
layout(location = 3) in vec4 a_shape;
layout(location = 4) in vec4 a_radii;
layout(location = 5) in float a_stroke;

layout(location = 0) out vec2 v_uv;
layout(location = 1) out vec4 v_color;
layout(location = 2) out vec2 v_position;
layout(location = 3) out vec4 v_shape;
layout(location = 4) out vec4 v_radii;
layout(location = 5) out float v_stroke;

layout(binding = 0, std140) uniform manotete_vertex_data {
    vec2 u_screen_size;
};

void main() {
    vec2 ndc = vec2(a_position.x / u_screen_size.x * 2.0 - 1.0,
                    1.0 - a_position.y / u_screen_size.y * 2.0);

    gl_Position = vec4(ndc, 0.0, 1.0);
    v_uv = a_uv;
    v_color = a_color;
    v_position = a_position;
    v_shape = a_shape;
    v_radii = a_radii;
    v_stroke = a_stroke;
}
