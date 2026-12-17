layout(std140, set=0, binding=1) uniform FigureSettings {
    vec4 rotation;
    vec4 position;
    vec4 scale;

    vec4 camera_position;
    vec4 camera_rotation;
    float camera_fov;

    int perspective;
} settings;

layout(std140, set=0, binding=0) uniform LightingSettings {
    vec4 direction;
    vec4 color;
    vec4 ambient;
    vec4 specular;
    vec4 material;
    float shadowWidth;
} lighting;

mat3 modelRotation() {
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

    return rotation_z * rotation_x * rotation_y;
}

vec3 toWorld(vec3 position, mat3 rotation) {
    return rotation * (position * settings.scale.xyz) + settings.position.xyz;
}

mat4 lookAt(vec3 eye, vec3 target, vec3 up) {
    vec3 back = normalize(eye - target);
    vec3 right = normalize(cross(up, back));
    vec3 top = cross(back, right);
    return mat4(vec4(right.x, top.x, back.x, 0),
                vec4(right.y, top.y, back.y, 0),
                vec4(right.z, top.z, back.z, 0),
                vec4(-dot(right, eye), -dot(top, eye), -dot(back, eye), 1));
}

mat4 lightMatrix() {
    vec3 dir = lighting.direction.xyz;
    dir = length(dir) > 0.0001 ? normalize(dir) : vec3(0, -1, 0);
    vec3 up = abs(dir.y) > 0.99 ? vec3(0, 0, 1) : vec3(0, 1, 0);
    mat4 view = lookAt(-12.0 * dir, vec3(0), up);

    // Orthographic projection: depth from 0 to 24 maps to Vulkan Z in [0, 1].
    float k = 2.0 / lighting.shadowWidth;
    mat4 ortho = mat4(k,0,0,0, 0,-k,0,0, 0,0,-1.0/24.0,0, 0,0,0,1);
    return ortho * view;
}
