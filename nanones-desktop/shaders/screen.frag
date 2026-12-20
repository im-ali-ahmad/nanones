#version 330 core

in vec2 v_uv;
out vec4 frag_color;

uniform sampler2D u_texture;
uniform int u_crt;
uniform vec2 u_input_size;
uniform vec2 u_output_size;

vec3 to_linear(vec3 c) {
    return pow(max(c, vec3(0.0)), vec3(2.4));
}

vec3 to_srgb(vec3 c) {
    return pow(max(c, vec3(0.0)), vec3(1.0 / 2.2));
}

vec3 crt_phosphor_colors(vec3 c) {
    mat3 ntsc_to_srgb = mat3(
        1.06, -0.04, -0.02,
       -0.03,  1.04, -0.01,
       -0.01, -0.03,  1.04
    );
    c = clamp(ntsc_to_srgb * c, 0.0, 1.0);
    c *= vec3(1.02, 1.00, 0.96);
    return c;
}

vec2 warp_uv(vec2 uv) {
    vec2 dc = uv * 2.0 - 1.0;
    vec2 offset = dc.yx / vec2(4.5, 3.5);
    dc = dc + dc * offset * offset;
    return dc * 0.5 + 0.5;
}

float corner_mask(vec2 uv) {
    vec2 d = abs(uv * 2.0 - 1.0) - vec2(1.0 - 0.025);
    float dist = length(max(d, 0.0)) + min(max(d.x, d.y), 0.0);
    return 1.0 - smoothstep(0.015, 0.025, dist);
}

vec3 sample_horizontal(vec2 uv, float texel_y) {
    float x = uv.x * u_input_size.x - 0.5;
    float base_x = floor(x);
    float fx = x - base_x;

    vec3 sum = vec3(0.0);
    float weight_sum = 0.0;

    for (int i = -2; i <= 2; i++) {
        float offset = float(i) - fx;
        float w = exp2(-2.2 * offset * offset);

        float u_r = (base_x + float(i) + 0.5 + 0.08) / u_input_size.x;
        float u_g = (base_x + float(i) + 0.5)        / u_input_size.x;
        float u_b = (base_x + float(i) + 0.5 - 0.08) / u_input_size.x;

        vec3 sample_rgb = vec3(
            texture(u_texture, vec2(clamp(u_r, 0.0, 1.0), texel_y)).r,
            texture(u_texture, vec2(clamp(u_g, 0.0, 1.0), texel_y)).g,
            texture(u_texture, vec2(clamp(u_b, 0.0, 1.0), texel_y)).b
        );

        sum += to_linear(sample_rgb) * w;
        weight_sum += w;
    }
    return sum / weight_sum;
}

vec3 scanline_weight(float dist, vec3 color) {
    vec3 beam_width = mix(vec3(2.8), vec3(1.55), sqrt(color));
    return exp2(-beam_width * dist * dist * 4.0);
}

vec3 phosphor_mask(vec2 screen_pos) {
    float x = mod(screen_pos.x, 3.0);
    vec3 mask = vec3(0.62);

    if (x < 1.0) {
        mask.r = 1.18;
    } else if (x < 2.0) {
        mask.g = 1.18;
    } else {
        mask.b = 1.18;
    }

    float slot = mod(floor(screen_pos.x / 3.0) + floor(screen_pos.y * 0.5), 2.0);
    if (slot > 0.5 && mod(screen_pos.y, 4.0) < 1.0) {
        mask *= 0.85;
    }

    return mask;
}

void main() {
    if (u_crt == 0) {
        frag_color = texture(u_texture, v_uv);
        return;
    }

    vec2 uv = warp_uv(v_uv);
    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) {
        frag_color = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }

    float y = uv.y * u_input_size.y - 0.5;
    float base_y = floor(y);
    float fy = y - base_y;

    float y0 = (base_y + 0.5) / u_input_size.y;
    float y1 = (base_y + 1.5) / u_input_size.y;

    vec3 row0 = sample_horizontal(uv, clamp(y0, 0.0, 1.0));
    vec3 row1 = sample_horizontal(uv, clamp(y1, 0.0, 1.0));

    vec3 w0 = scanline_weight(fy, row0);
    vec3 w1 = scanline_weight(1.0 - fy, row1);
    vec3 color = row0 * w0 + row1 * w1;

    vec3 bloom = (row0 + row1) * 0.5;
    color += bloom * bloom * 0.14;

    vec2 screen_pos = v_uv * u_output_size;
    color *= phosphor_mask(screen_pos);

    vec2 vig_uv = uv * (1.0 - uv.yx);
    float vignette = pow(vig_uv.x * vig_uv.y * 16.0, 0.18);
    color *= vignette;
    color *= corner_mask(uv);

    color = to_srgb(color);
    color = crt_phosphor_colors(color);

    frag_color = vec4(clamp(color, 0.0, 1.0), 1.0);
}
