#version 450
#extension GL_GOOGLE_include_directive : require
#include "scene.glsl"


layout(location = 0) flat out vec3 world_normal;
layout(location = 1) out vec3 world_position;

layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec2 uv;
layout(location = 2) out vec2 f_uv;

layout(location = 3) out vec4 shadow_position;

void main() {
    f_uv = uv;
    mat3 rotation = modelRotation();
    vec3 point = toWorld(position, rotation);
    shadow_position = lightMatrix() * vec4(point, 1.0);
    world_position = point;

    float pitch = settings.camera_rotation.x;
    float yaw = settings.camera_rotation.y;
    float roll = settings.camera_rotation.z;

    vec3 forward = vec3(
        cos(pitch) * sin(yaw),
        sin(pitch),
        -cos(pitch) * cos(yaw)
    );

    vec3 right = normalize(cross(forward, vec3(0.0, 1.0, 0.0)));
    vec3 up = cross(right, forward);

    vec3 camera_right = cos(roll) * right + sin(roll) * up;
    vec3 camera_up = -sin(roll) * right + cos(roll) * up;

    vec3 relative = point - settings.camera_position.xyz;

    point = vec3(
        dot(relative, camera_right),
        dot(relative, camera_up),
        -dot(relative, forward)
    );

    float near_plane = 0.1;
    float far_plane = 20.0;

    mat4 projection = mat4(
        0.45, 0.0, 0.0, 0.0,
        0.0, -0.45, 0.0, 0.0,
        0.0, 0.0, 1.0 / (near_plane - far_plane), 0.0,
        0.0, 0.0, near_plane / (near_plane - far_plane), 1.0
    );

    if (settings.perspective != 0) {
        float f = 1.0 / tan(radians(settings.camera_fov * 0.5));

        projection = mat4(
            f, 0.0, 0.0, 0.0,
            0.0, -f, 0.0, 0.0,
            0.0, 0.0, far_plane / (near_plane - far_plane), -1.0,
            0.0, 0.0, near_plane * far_plane / (near_plane - far_plane), 0.0
        );
    }

    gl_Position = projection * vec4(point, 1.0);

    // Inverse transpose of rotation * scale for a surface normal.
    world_normal = normalize(rotation *
                             (normal / settings.scale.xyz));
}
