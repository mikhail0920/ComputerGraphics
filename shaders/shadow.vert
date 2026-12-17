#version 450
#extension GL_GOOGLE_include_directive : require
#include "scene.glsl"

layout(location = 0) in vec3 position;

void main() {
    vec3 world = toWorld(position, modelRotation());
    gl_Position = lightMatrix() * vec4(world, 1.0);
}
