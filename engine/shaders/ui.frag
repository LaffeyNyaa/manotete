#version 440

layout(location = 0) in vec2 v_uv;
layout(location = 1) in vec4 v_color;
layout(location = 2) in vec2 v_position;
layout(location = 3) in vec4 v_shape;
layout(location = 4) in vec4 v_radii;
layout(location = 5) in float v_stroke;

layout(location = 0) out vec4 o_color;

layout(binding = 0) uniform sampler2D u_texture;

layout(binding = 1, std140) uniform manotete_fragment_data {
    vec4 u_clip_rect;
    vec4 u_text_params;
};

float rounded_box_distance(vec2 point, vec2 half_size, vec4 radius) {
    float corner = point.x < 0.0 ? (point.y < 0.0 ? radius.x : radius.w)
                                 : (point.y < 0.0 ? radius.y : radius.z);

    corner = min(corner, min(half_size.x, half_size.y));

    vec2 offset = abs(point) - half_size + corner;

    return min(max(offset.x, offset.y), 0.0) + length(max(offset, 0.0)) -
           corner;
}

void main() {
    if (gl_FragCoord.x < u_clip_rect.x || gl_FragCoord.y < u_clip_rect.y ||
        gl_FragCoord.x >= u_clip_rect.x + u_clip_rect.z ||
        gl_FragCoord.y >= u_clip_rect.y + u_clip_rect.w) {
        discard;
    }

    vec4 sampled = texture(u_texture, v_uv);

    if (u_text_params.x > 0.5) {
        float width = max(fwidth(sampled.r) * 0.5, 0.0001);
        float alpha = smoothstep(0.5 - width, 0.5 + width, sampled.r);
        o_color = v_color * vec4(alpha, alpha, alpha, alpha);

        return;
    }

    vec4 pixel = v_color * sampled;

    if (v_shape.z > v_shape.x) {
        vec2 half_size = (v_shape.zw - v_shape.xy) * 0.5;
        vec2 point = v_position - (v_shape.xy + v_shape.zw) * 0.5;

        float distance = rounded_box_distance(point, half_size, v_radii);

        if (v_stroke > 0.0) {
            distance = abs(distance + v_stroke * 0.5) - v_stroke * 0.5;
        }

        float width = max(fwidth(distance), 0.0001);

        pixel *= clamp(0.5 - distance / width, 0.0, 1.0);
    }

    o_color = pixel;
}
