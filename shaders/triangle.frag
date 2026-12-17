#version 450
#extension GL_GOOGLE_include_directive : require
#include "scene.glsl"


layout(location = 0) flat in vec3 world_normal;
layout(location = 1) in vec3 world_position;

layout(location = 0) out vec4 out_color;

layout(location = 2) in vec2 f_uv;
layout(set=0, binding=2) uniform sampler2D albedo_map;
layout(set=0, binding=3) uniform sampler2D specular_map;
layout(set=0, binding=4) uniform sampler2D emissive_map;

layout(push_constant) uniform Effect {
    float time;
    int enabled;
} effect;

layout(location = 3) in vec4 shadow_position;
layout(set=0, binding=5) uniform sampler2DShadow shadow_map;

float visibility() {
    vec3 p = shadow_position.xyz / shadow_position.w;
    vec2 uv = p.xy * 0.5 + 0.5;
    if (p.z < 0.0 || p.z > 1.0 || any(lessThan(uv, vec2(0))) || any(greaterThan(uv, vec2(1))))
        return 1.0;
    return texture(shadow_map, vec3(uv, p.z));
}

void main() {
    vec3 N = normalize(world_normal);

    vec3 light_direction = lighting.direction.xyz;
    vec3 L = -light_direction / max(length(light_direction), 0.0001);

    vec3 light_color = lighting.color.rgb;
    float light_intensity = lighting.color.a;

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

    vec3 albedo = texture(albedo_map, f_uv).rgb;
    if (effect.enabled != 0) {
        float t = effect.time;
        vec2 shift = 0.08 * vec2(cos(t), sin(t));
        vec3 second = texture(albedo_map, f_uv + shift).rgb;
        vec3 tint = 1.0 + 0.35 * cos(t + vec3(0.0, 2.1, 4.2));
        albedo = mix(albedo, second, 0.35) * tint;
    }

    float diffuse_factor = max(dot(N, L), 0.0);
    float specular_factor = 0.0;

    if (diffuse_factor > 0.0 && dot(N, V) > 0.0) {
        vec3 H = normalize(L + V);
        specular_factor = pow(max(dot(N, H), 0.0), lighting.material.x);
    }

    vec3 ambient = lighting.ambient.rgb * lighting.ambient.a * albedo;

    vec3 diffuse = diffuse_factor * albedo;

    vec3 specular = lighting.specular.rgb * lighting.material.y * specular_factor
                  * texture(specular_map, f_uv).rgb;

    vec3 result =
        ambient +
        visibility() * light_color * light_intensity * (diffuse + specular);

    result += texture(emissive_map, f_uv).rgb;
    out_color = vec4(result, 1.0);
}