#version 450

layout(location = 0) in vec2 inPosition;
layout(location = 1) in vec2 inUV;

layout(push_constant) uniform Push {
    mat4 viewProjection;
} push;

layout(location = 0) out vec2 vUV;

void main() {
    vUV = inUV;
    gl_Position = push.viewProjection * vec4(inPosition, 0.0, 1.0);
}
