#version 330 core

in vec2 v_uv;
out vec4 frag_color;
uniform sampler2D u_texture;
uniform int u_crt;

vec2 curve(vec2 uv) {
    vec2 p = uv * 2.0 - 1.0;
    float r2 = dot(p, p);
    p *= 1.0 + 0.035 * r2;
    return p * 0.5 + 0.5;
}

void main() {
    vec2 uv = v_uv;
    if (u_crt != 0) {
        uv = curve(uv);
        if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) {
            frag_color = vec4(0.0, 0.0, 0.0, 1.0);
            return;
        }
    }

    vec4 color = texture(u_texture, uv);
    if (u_crt != 0) {
        float scanline = 0.94 + 0.06 * cos(uv.y * 240.0 * 3.14159265);
        int mask = int(gl_FragCoord.x) % 3;
        vec3 rgb_mask = mask == 0 ? vec3(1.0, 0.88, 0.88) :
                        mask == 1 ? vec3(0.88, 1.0, 0.88) :
                                    vec3(0.88, 0.88, 1.0);
        float vignette = 1.0 - 0.12 * dot(uv - 0.5, uv - 0.5);
        color.rgb *= scanline * rgb_mask * vignette;
    }
    frag_color = vec4(color.rgb, 1.0);
}
