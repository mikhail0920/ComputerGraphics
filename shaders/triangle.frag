#version 450

layout(location = 0) flat in float face_shade;
layout(location = 0) out vec4 out_color;

layout(push_constant) uniform FigureColor {
    vec4 rgba;
} settings;

void main() {
    out_color = vec4(
        settings.rgba.rgb * face_shade,
        settings.rgba.a
    );
}