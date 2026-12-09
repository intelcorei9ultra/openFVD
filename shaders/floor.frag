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

layout(binding = 1) uniform sampler2D rasterTex;
layout(binding = 2) uniform sampler2D floorTex;
layout(binding = 3) uniform sampler2D shadowTex;

layout(location = 0) in vec2 rasterCoord;
layout(location = 1) in vec2 floorCoord;
layout(location = 2) in vec4 screenCoord;

layout(location = 0) out vec4 oFragColor;

void main(void)
{
    float opacity = u.params.x;
    oFragColor = texture(floorTex, floorCoord);
    oFragColor.w = opacity;
    if((floorCoord.x > 1. || floorCoord.y > 1. || floorCoord.x < 0. || floorCoord.y < 0.) && u.flags.y == 1)
    {
        oFragColor.xyz = vec3(0.5, 0.5, 0.5);
    }
    if(u.flags.z == 1) oFragColor.xyz *= (texture(rasterTex, rasterCoord).x);
    float visible = texture(shadowTex, 0.5*(screenCoord.xy/screenCoord.w+vec2(1., 1.))).x;
    if(visible > 0.) visible = 1.;
    else visible = 0.;
    oFragColor.xyz -= 0.5*(1.-visible);
    oFragColor.xyz /= opacity;
    oFragColor.xyz = pow(clamp(oFragColor.xyz, 0., 1.), vec3(1./2.2, 1./2.2, 1./2.2));
}
