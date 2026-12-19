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

layout(binding = 1) uniform sampler2D metalTex;
layout(binding = 2) uniform samplerCube skyTex;
layout(binding = 3) uniform sampler2D sunTex;      // sun shadow map (sunDepth.frag)
layout(binding = 4) uniform sampler2D occlusionTex;

layout(location = 0) in vec4 bPosition;
layout(location = 1) in vec3 bNormal;
layout(location = 2) in vec3 color;
layout(location = 3) in vec2 bUv;
layout(location = 4) in vec4 screenCoord;

layout(location = 0) out vec4 oFragColor;

// How much sun reaches a world position: 1 lit, 0 in the shadow of other
// track parts. 4x4 filtered lookup for soft, stable edges.
float sunVisibility(vec3 world, vec3 normal)
{
    // Pushing the point off its surface keeps it from shadowing itself.
    vec4 p = u.sunMatrix * vec4(world + normal*(1.5*u.sunParams.w), 1.);
    vec2 uv = 0.5*(p.xy/p.w + vec2(1., 1.));
    if(any(lessThan(uv, vec2(0.))) || any(greaterThan(uv, vec2(1.)))) return 1.;
    float depth = p.z/p.w - u.params.y;
    float lit = 0.;
    for(int y = 0; y < 4; ++y)
    {
        for(int x = 0; x < 4; ++x)
        {
            vec2 offset = (vec2(x, y) - vec2(1.5, 1.5))*u.sunParams.z;
            lit += depth <= texture(sunTex, uv + offset).x ? 1. : 0.;
        }
    }
    return lit/16.;
}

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
    float visible = u.sunParams.y > 0.5 ? sunVisibility(bPosition.xyz + u.eyePos.xyz, normalize(bNormal)) : 1.;
    float ambient = 0.4-0.3*texture(occlusionTex, screenUv).x;
    m_color = (1.-0.1*diffusal)*m_color + 0.1*diffusal*reflection;
    oFragColor = vec4(ambient*m_color, u.styleColor.a);
    oFragColor.xyz += visible*(0.5*diffusal*m_color + 0.5*specular*reflection);
    oFragColor.xyz = pow(clamp(oFragColor.xyz, 0., 1.), vec3(1./2.2, 1./2.2, 1./2.2));
}
