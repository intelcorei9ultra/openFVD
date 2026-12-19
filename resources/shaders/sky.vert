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

layout(location = 0) out vec3 texCoord;

// aPosition is already in normalized device coordinates; the corner
// directions are unprojected on the CPU at the same NDC positions.
void main(void)
{
    gl_Position = vec4(aPosition, 1.);
    if(aPosition.x < -0.5)
    {//left
        if(aPosition.y < -0.5) texCoord = u.cornerBL.xyz;
        else texCoord = u.cornerTL.xyz;
    }
    else
    {//right
        if(aPosition.y < -0.5) texCoord = u.cornerBR.xyz;
        else texCoord = u.cornerTR.xyz;
    }
}
