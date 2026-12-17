#version 450

layout(location = 0) flat out vec3 world_normal;
layout(location = 1) out vec3 world_position;

layout(std140, set=0, binding=1) uniform FigureSettings {
    vec4 rotation;
    vec4 position;
    vec4 scale;

    vec4 camera_position;
    vec4 camera_rotation;
    float camera_fov;

    int perspective;
} settings;

layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec2 uv;
layout(location = 2) out vec2 f_uv;

void main() {
    f_uv = uv;
    vec3 point = position * settings.scale.xyz;

    float ax = settings.rotation.x;
    float ay = settings.rotation.y;
    float az = settings.rotation.z;

    mat3 rotation_x = mat3(
        1.0, 0.0, 0.0,
        0.0, cos(ax), sin(ax),
        0.0, -sin(ax), cos(ax)
    );

    mat3 rotation_y = mat3(
        cos(ay), 0.0, -sin(ay),
        0.0, 1.0, 0.0,
        sin(ay), 0.0, cos(ay)
    );

    mat3 rotation_z = mat3(
        cos(az), sin(az), 0.0,
        -sin(az), cos(az), 0.0,
        0.0, 0.0, 1.0
    );

    point = rotation_z * rotation_x * rotation_y * point;
    point += settings.position.xyz;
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
    world_normal = normalize(rotation_z * rotation_x * rotation_y *
                             (normal / settings.scale.xyz));
}
