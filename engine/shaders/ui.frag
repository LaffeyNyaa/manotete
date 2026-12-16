#version 440

layout(location = 0) in vec2 v_uv;
layout(location = 1) in vec4 v_color;
layout(location = 2) in vec2 v_position;
layout(location = 3) in vec4 v_shape;
layout(location = 4) in vec4 v_radii;
layout(location = 5) in float v_stroke;

layout(location = 0) out vec4 o_color;

layout(binding = 0) uniform sampler2D u_texture;

// The outgoing image of a pixel cross-fade. Slot 2 rather than 1 because the
// block below already owns binding 1, which Vulkan forbids two resources of a
// set from sharing.
layout(binding = 2) uniform sampler2D u_previous;

layout(binding = 1, std140) uniform manotete_fragment_data {
    vec4 u_clip_rect;
    vec4 u_text_params;
    vec4 u_crossfade_previous;
    vec4 u_crossfade_current;
    vec4 u_crossfade_previous_uv;
    vec4 u_crossfade_current_uv;

    // Last so the four rectangles the sides remap through stay one contiguous run.
    vec4 u_crossfade;
};

float rounded_box_distance(vec2 point, vec2 half_size, vec4 radius) {
    float corner = point.x < 0.0 ? (point.y < 0.0 ? radius.x : radius.w)
                                 : (point.y < 0.0 ? radius.y : radius.z);

    corner = min(corner, min(half_size.x, half_size.y));

    vec2 offset = abs(point) - half_size + corner;

    return min(max(offset.x, offset.y), 0.0) + length(max(offset, 0.0)) -
           corner;
}

/** How much of a cross-fade side reaches this pixel: its box is a rectangle of
    device pixels and the side owns only the pixels inside it, feathered by one
    pixel so two sides of different sizes leave no hard seam where they disagree. */
float crossfade_coverage(vec2 local) {
    vec2 span = max(fwidth(local), vec2(0.0001));
    vec2 outside = max(-local, local - vec2(1.0));
    return clamp(0.5 - max(outside.x, outside.y) / max(span.x, span.y), 0.0, 1.0);
}

/** One premultiplied side of a cross-fade, sampled through the affine map from
    the geometry's box onto the side's own rectangle of its texture. */
vec4 crossfade_face(sampler2D source, vec4 box, vec4 rectangle) {
    vec2 size = max(box.zw, vec2(0.0001));
    vec2 local = (v_position - box.xy) / size;
    vec2 uv = mix(rectangle.xy, rectangle.zw, local);

    return v_color * crossfade_coverage(local) * texture(source, uv);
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

    // A uniform branch, so the derivatives the sides take stay well defined; the
    // blend of two premultiplied sides keeps the weighted mean of their alphas,
    // which is opaque wherever both images are.
    if (u_crossfade.x > 0.5) {
        pixel = mix(crossfade_face(u_previous, u_crossfade_previous,
                                   u_crossfade_previous_uv),
                    crossfade_face(u_texture, u_crossfade_current,
                                   u_crossfade_current_uv),
                    clamp(u_crossfade.y, 0.0, 1.0));
    }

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
