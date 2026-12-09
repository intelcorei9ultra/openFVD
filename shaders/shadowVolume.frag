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
    vec4 params;    // x: floor opacity, y: shadow fill, z: 1/width, w: 1/height
    ivec4 flags;    // x: color mode, y: floor border, z: floor grid, w: style uses asset color
    vec4 styleShape;    // custom styles: xy scale, zw lateral/normal offset
    vec4 styleParams;   // x: model min z, y: heartline, z: track length, w: smooth along spline
    vec4 styleColor;    // rgb: asset color, a: opacity
} u;

layout(location = 0) in vec4 pos;

layout(location = 0) out vec4 visibility;

void main(void)
{
    float fill = u.params.y;
    if(fill > 0.5) visibility = vec4(fill, fill, fill, 1.);
    else visibility = vec4(pos.y/200., pos.y/200., pos.y/200., 1.);
}
