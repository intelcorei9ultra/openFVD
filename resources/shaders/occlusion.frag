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

layout(binding = 1) uniform sampler2D tex;

layout(location = 0) in vec2 texCoord;

layout(location = 0) out vec4 visibility;

const vec2 kernel[4] = vec2[] (vec2(-1., 0.), vec2(0., 1.), vec2(1., 0.), vec2(0., -1.));
const mat2 rot = mat2(0.707107, -0.707107, 0.707107, 0.707107);

// coord is a render-target uv; cornerBL/BR/TL were unprojected at
// ndc = 2*uv-1 for uv (0,0), (1,0) and (0,1).
vec3 getEyeDir(vec2 coord)
{
    vec3 eyeDir = u.cornerBL.xyz+coord.x*(u.cornerBR.xyz-u.cornerBL.xyz)+coord.y*(u.cornerTL.xyz-u.cornerBL.xyz);
    eyeDir *= -1.;
    return eyeDir;
}

float samplePixel(vec3 pos, vec3 normal, vec2 coord)
{
    vec3 eyeDir = getEyeDir(coord);
    vec4 dstNormal = texture(tex, coord).rgba;
    vec3 dstPosition = normalize(eyeDir.xyz)*dstNormal.w;
    if(dstNormal.w == 1.) return 0.;
    vec3 positionVec = dstPosition - pos;
    float inten2 = 2.*max(dot(normalize(positionVec.xyz), normal) - 0.4, 0.0);
    float attenuation = 1.0 / (2. + (15. * length(positionVec.xyz)));
    return inten2*attenuation;
}

void main(void)
{
    vec2 pixelSize = u.params.zw;
    vec3 eyeDir = getEyeDir(texCoord);
    vec4 normal = texture(tex, texCoord).rgba;
    vec4 position = vec4(normalize(eyeDir.xyz)*normal.w, 1.);
    if(normal.w == 1.)
    {
        visibility = vec4(0., 0., 0., 1.);
        return;
    }
    normal.xyz = normalize(normal.xyz);

    float occlusion = 0.;
    float radius = 80./normal.w;
    for(int i = 0; i < 4; ++i)
    {
        vec2 k1 = radius*kernel[i]*pixelSize;
        vec2 k2 = rot*k1;
        occlusion  += samplePixel(position.xyz, normal.xyz, texCoord+k1);
        occlusion  += samplePixel(position.xyz, normal.xyz, texCoord+k2);
        occlusion  += samplePixel(position.xyz, normal.xyz, texCoord+k1*0.6);
        occlusion  += samplePixel(position.xyz, normal.xyz, texCoord+k2*0.6);
        occlusion  += samplePixel(position.xyz, normal.xyz, texCoord+k1*0.4);
        occlusion  += samplePixel(position.xyz, normal.xyz, texCoord+k2*0.4);
        occlusion  += samplePixel(position.xyz, normal.xyz, texCoord+k1*0.2);
        occlusion  += samplePixel(position.xyz, normal.xyz, texCoord+k2*0.2);
    }
    occlusion /= 3.;
    visibility = vec4(occlusion, 0., 0., 1.);
}
