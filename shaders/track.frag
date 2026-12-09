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

layout(binding = 1) uniform sampler2D metalTex;
layout(binding = 2) uniform samplerCube skyTex;
layout(binding = 3) uniform sampler2D shadowTex;
layout(binding = 4) uniform sampler2D occlusionTex;

layout(location = 0) in vec4 bPosition;
layout(location = 1) in vec3 bNormal;
layout(location = 2) in vec3 color;
layout(location = 3) in vec2 bUv;
layout(location = 4) in vec4 screenCoord;

layout(location = 0) out vec4 oFragColor;

void main(void)
{
    vec3 lightDir = u.lightDir.xyz;
    vec2 screenUv = 0.5*(screenCoord.xy/screenCoord.w+vec2(1., 1.));
    vec3 bump = texture(metalTex, bUv).xyz-vec3(0.5, 0.5, 0.5);
    vec3 m_color = color+0.75*bump.xxx;
    vec3 normal = normalize(bNormal+6.*cross(bNormal, vec3(1., 0., 0.))*bump.y + 6.*cross(bNormal, vec3(0., 0., 1.))*bump.z);
    vec3 h = normalize(normalize(-bPosition.xyz) - lightDir);
    float specular = max(dot(h, normal), 0.);
    vec3 reflection = -normalize(reflect(vec3(bPosition), normal));
    specular = (0.5*pow(specular, 120.) + 0.5*pow(specular, 12.));
    reflection = texture(skyTex, reflection).xyz;
    float diffusal = max(dot(normal, -lightDir), 0.);
    float visible = texture(shadowTex, screenUv).x;
    float ambient = 0.4-0.3*texture(occlusionTex, screenUv).x;
    m_color = (1.-0.1*diffusal)*m_color + 0.1*diffusal*reflection;
    oFragColor = vec4(ambient*m_color, u.styleColor.a);
    oFragColor.xyz += visible*(0.5*diffusal*m_color + 0.5*specular*reflection);
    oFragColor.xyz = pow(clamp(oFragColor.xyz, 0., 1.), vec3(1./2.2, 1./2.2, 1./2.2));
}
