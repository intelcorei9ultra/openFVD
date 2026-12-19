#version 440

// Shared by every shader; must match SceneUniforms in renderer/glviewwidget.h.
layout(std140, binding = 0) uniform SceneBlock {
    mat4 projectionMatrix;
    mat4 modelMatrix;
    mat4 anchorBase;
    vec4 eyePos;
    vec4 lightDir;
    vec4 defaultColor;
    vec4 sectionColor;
    vec4 transitionColor;
    vec4 cornerTL;
    vec4 cornerTR;
    vec4 cornerBL;
    vec4 cornerBR;
    vec4 params;    // x: floor opacity, y: unused, z: 1/width, w: 1/height
    ivec4 flags;    // x: color mode, y: floor border, z: floor grid, w: style uses asset color
    vec4 styleShape;    // custom styles: xy scale, zw lateral/normal offset
    vec4 styleParams;   // x: model min z, y: heartline, z: track length, w: smooth along spline
    vec4 styleColor;    // rgb: asset color, a: opacity
    mat4 sunMatrix;     // world -> sun shadow map clip space
    vec4 sunParams;     // x: pass (0 lit, 1 sun depth, 2 ground shadow), y: track shadows, z: map texel (uv), w: map texel (m)
} u;

layout(location = 0) in vec3 aPosition;

layout(location = 0) out vec4 pos;

void main(void)
{
    pos = u.anchorBase * vec4(aPosition, 1.);
    vec4 position = pos;
    position.xyz -= position.y*u.lightDir.xyz/u.lightDir.y;
    gl_Position = u.projectionMatrix * u.modelMatrix * position;
}
