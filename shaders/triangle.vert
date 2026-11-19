#version 450

layout(location = 0) flat out vec3 world_normal;
layout(location = 1) out vec3 world_position;

layout(push_constant) uniform FigureSettings {
    vec4 rgba;
    vec4 rotation;
    vec4 position;
    vec4 scale;

    vec4 camera_position;
    vec4 camera_rotation;
    float camera_fov;

    int perspective;
    int crystal_pass;
} settings;

const float t = (1.0 + sqrt(5.0)) / 2.0;
const float r = 1.0 / t;

const vec3 vertices[20] = vec3[](
    vec3(-1.0, -1.0, -1.0), vec3(-1.0, -1.0,  1.0),
    vec3(-1.0,  1.0, -1.0), vec3(-1.0,  1.0,  1.0),
    vec3( 1.0, -1.0, -1.0), vec3( 1.0, -1.0,  1.0),
    vec3( 1.0,  1.0, -1.0), vec3( 1.0,  1.0,  1.0),

    vec3(0.0, -r, -t), vec3(0.0, -r, t),
    vec3(0.0,  r, -t), vec3(0.0,  r, t),

    vec3(-r, -t, 0.0), vec3(-r, t, 0.0),
    vec3( r, -t, 0.0), vec3( r, t, 0.0),

    vec3(-t, 0.0, -r), vec3(t, 0.0, -r),
    vec3(-t, 0.0,  r), vec3(t, 0.0,  r)
);

const int face_vertices[60] = int[](
     3, 11,  7, 15, 13,
     7, 19, 17,  6, 15,
    17,  4,  8, 10,  6,
     8,  0, 16,  2, 10,
     0, 12,  1, 18, 16,
     6, 10,  2, 13, 15,
     2, 16, 18,  3, 13,
    18,  1,  9, 11,  3,
     4, 14, 12,  0,  8,
    11,  9,  5, 19,  7,
    19,  5, 14,  4, 17,
     1, 12, 14,  5,  9
);

const int face_triangles[9] = int[](
    0, 1, 2,
    0, 2, 3,
    0, 3, 4
);

void main() {
    int face_id = gl_VertexIndex / 9;
    int local_vertex = face_triangles[gl_VertexIndex % 9];
    int vertex_id = face_vertices[face_id * 5 + local_vertex];

    vec3 point = vertices[vertex_id] * settings.scale.xyz;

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
    
    int face_start = face_id * 5;

    vec3 a = vertices[face_vertices[face_start]];
    vec3 b = vertices[face_vertices[face_start + 1]];
    vec3 c = vertices[face_vertices[face_start + 2]];

    vec3 edge_ab = (b - a) * settings.scale.xyz;
    vec3 edge_ac = (c - a) * settings.scale.xyz;

    vec3 normal = normalize(cross(edge_ab, edge_ac));

    if (dot(normal, a * settings.scale.xyz) < 0.0) {
        normal = -normal;
    }

    world_normal = normalize(
        rotation_z * rotation_x * rotation_y * normal
    );
}