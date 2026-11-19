#version 450

layout(location = 0) flat out float face_shade;

layout(push_constant) uniform FigureSettings {
    vec4 rgba;
    vec4 rotation;
    vec4 position;
    vec4 scale;
    int perspective;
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

    // Камера находится в точке (0, 0, 5) и смотрит вдоль -Z.
    point.z -= 5.0;

    float near_plane = 0.1;
    float far_plane = 20.0;

    mat4 projection = mat4(
        0.45, 0.0, 0.0, 0.0,
        0.0, -0.45, 0.0, 0.0,
        0.0, 0.0, 1.0 / (near_plane - far_plane), 0.0,
        0.0, 0.0, near_plane / (near_plane - far_plane), 1.0
    );

    if (settings.perspective != 0) {
        float f = 1.0 / tan(radians(25.0));

        projection = mat4(
            f, 0.0, 0.0, 0.0,
            0.0, -f, 0.0, 0.0,
            0.0, 0.0, far_plane / (near_plane - far_plane), -1.0,
            0.0, 0.0, near_plane * far_plane / (near_plane - far_plane), 0.0
        );
    }

    gl_Position = projection * vec4(point, 1.0);
    face_shade = 0.35 + 0.05 * float(face_id);
}