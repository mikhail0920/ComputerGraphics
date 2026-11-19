#version 450

layout(location = 0) flat in vec3 world_normal;
layout(location = 1) in vec3 world_position;

layout(location = 0) out vec4 out_color;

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

layout(std140, set=0, binding=0) uniform LightingSettings {
    vec4 direction;
    vec4 color;
    vec4 ambient;
    vec4 specular;
    vec4 material;
} lighting;

void main() {
    vec3 N = normalize(world_normal);
    vec3 V;

    if (settings.perspective != 0) {
        V = normalize(settings.camera_position.xyz - world_position);
    } else {
        float pitch = settings.camera_rotation.x;
        float yaw = settings.camera_rotation.y;

        V = -vec3(
            cos(pitch) * sin(yaw),
            sin(pitch),
            -cos(pitch) * cos(yaw)
        );
    }

    float facing = dot(N, V);

    if (settings.crystal_pass == 0 && facing >= 0.0) {
        discard;
    }

    if (settings.crystal_pass == 1 && facing < 0.0) {
        discard;
    }

    if (facing < 0.0) {
        N = -N;
    }

    vec3 light_direction = lighting.direction.xyz;
    vec3 L = -light_direction / max(length(light_direction), 0.0001);

    vec3 light_color = lighting.color.rgb;
    float light_intensity = lighting.color.a;
    vec3 albedo = settings.rgba.rgb;

    float diffuse_factor = max(dot(N, L), 0.0);
    float specular_factor = 0.0;

    if (diffuse_factor > 0.0 && dot(N, V) > 0.0) {
        vec3 H = normalize(L + V);

        specular_factor = pow(
            max(dot(N, H), 0.0),
            lighting.material.x
        );
    }

    vec3 ambient =
        lighting.ambient.rgb * lighting.ambient.a * albedo;

    vec3 diffuse = diffuse_factor * albedo;

    vec3 specular =
        lighting.specular.rgb *
        lighting.material.y *
        specular_factor;

    vec3 result =
        ambient +
        light_color * light_intensity * (diffuse + specular);

    float view_cos = clamp(abs(facing), 0.0, 1.0);
    float fresnel = 0.17 + 0.83 * pow(1.0 - view_cos, 5.0);

    vec3 reflected = reflect(-V, N);
    float sky = clamp(reflected.y * 0.5 + 0.5, 0.0, 1.0);

    vec3 environment = mix(
        vec3(0.04, 0.10, 0.20),
        vec3(0.80, 0.95, 1.0),
        sky
    );

    result = mix(result, environment, fresnel);

    float alpha = clamp(
        settings.rgba.a * (1.0 + 1.5 * fresnel),
        0.0,
        1.0
    );

    out_color = vec4(result, alpha);
}