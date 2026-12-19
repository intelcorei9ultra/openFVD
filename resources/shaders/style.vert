#version 440

// Custom track styles (.fvdtrack): a mesh repeated along the track and bent to
// follow it. Same outputs as track.vert, so it is used with track.frag and
// normals.frag. Spline warping follows openFVeiD's track_instanced.vert
// (Copyright (C) 2026 Veia, GPL v3).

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

// Track sampled every 0.1 m, see stylesample_t in renderer/trackmesh.h.
struct Sample {
    vec4 pos;       // xyz: track center, w: velocity
    vec4 lat;       // xyz: lateral, w: selection state
    vec4 norm;      // xyz: normal, w: roll speed
    vec4 dir;       // xyz: direction, w: flexion
    vec4 forces;    // x: normal force, y: lateral force
};
layout(std430, binding = 5) readonly buffer SplineData {
    Sample samples[];
};

layout(location = 0) in vec3 aPosition;
layout(location = 7) in vec3 aNormal;
layout(location = 8) in vec2 aUv;
layout(location = 9) in float aFaceRefZ;
layout(location = 10) in float aStartDist;     // per instance

layout(location = 0) out vec4 bPosition;
layout(location = 1) out vec3 bNormal;
layout(location = 2) out vec3 color;
layout(location = 3) out vec2 bUv;
layout(location = 4) out vec4 screenCoord;

const float STEP = 0.1;

vec3 getColor(float aselected, float aVel, float aRoll, float aNForce, float aLForce, float aFlex)
{
    if(u.flags.w != 0 && u.flags.x == 0 && aselected < 0.5) return u.styleColor.rgb;
    switch(u.flags.x) {
        case 0: // nothing
            if(aselected < 0.5) return u.defaultColor.rgb;
            else if(aselected < 1.5) return u.sectionColor.rgb;
            else return u.transitionColor.rgb;
        case 1: // velocity
            if(aVel > 60.)
            return vec3(1., 0., 1.);
            else if(aVel >= 40.)
            return vec3(1., 0., (aVel-40.)/20.);
            else if(aVel >= 30.)
            return vec3(1., (40.-aVel)/10., 0.);
            else if(aVel >= 20.)
            return vec3((aVel-20.)/10., 1., 0.);
            else if(aVel >= 10.)
            return vec3(0., 1., (20.-aVel)/10.);
            else if(aVel >= 1.)
            return vec3(0., (aVel-1.)/9., 1.);
            else
            return vec3(0., 0., 0.);
        case 2: // rollspeed
            if(aRoll > 240.)
            return vec3(0., 0., 0.);
            else if(aRoll >= 160.)
            return vec3((240.-aRoll)/80., 0., (240.-aRoll)/80.);
            else if(aRoll >= 80.)
            return vec3(1., 0., (aRoll-80.)/80.);
            else if(aRoll >= 40.)
            return vec3(1., (80.-aRoll)/40., 0.);
            else if(aRoll >= 20.)
            return vec3((aRoll-20.)/20., 1., 0.);
            else if(aRoll >= 10.)
            return vec3(0., 1., (20.-aRoll)/10.);
            else
            return vec3(0., aRoll/10., 1.);
        case 3: // normal force
            if(aNForce > 6.5)
            return vec3(0., 0., 0.);
            else if(aNForce > 5.)
            return vec3((6.5-aNForce)/1.5, 0., (6.5-aNForce)/1.5);
            else if(aNForce >= 3.5)
            return vec3(1., 0., (aNForce-3.5)/1.5);
            else if(aNForce >= 2.)
            return vec3(1., (3.5-aNForce)/1.5, 0.);
            else if(aNForce >= 1.)
            return vec3(aNForce-1., 1., 0.);
            else if(aNForce >= 0.)
            return vec3(0., 1., 1.-aNForce);
            else if(aNForce >= -1.)
            return vec3(0., aNForce+1., 1.);
            else if(aNForce >= -2.5)
            return vec3(0., 0., (aNForce+2.5)/(1.5));
            else
            return vec3(0., 0., 0.);
        case 4: // lateral force
            if(aLForce > 2.)
            return vec3(0., 0., 0.);
            else if(aLForce >= 1.5)
            return vec3((2.-aLForce)/0.5, 0., (2.-aLForce)/0.5);
            else if(aLForce >= 1.)
            return vec3(1., 0., (aLForce-1.0)/0.5);
            else if(aLForce >= 0.5)
            return vec3(1., (1.0-aLForce)/0.5, 0.);
            else if(aLForce >= 0.25)
            return vec3((aLForce-0.25)/0.25, 1., 0.);
            else if(aLForce >= 0.1)
            return vec3(0., 1., (0.25-aLForce)/0.15);
            else
            return vec3(0., aLForce*10., 1.);
        case 5: // flexion
            if(aFlex > 30.)
            return vec3(0., 0., 0.);
            else if(aFlex >= 6.)
            return vec3((30.-aFlex)/24., 0., (30.-aFlex)/24.);
            else if(aFlex >= 4.5)
            return vec3(1., 0., (aFlex-4.5)/1.5);
            else if(aFlex >= 3.5)
            return vec3(1., (4.5-aFlex)/1., 0.);
            else if(aFlex >= 2.5)
            return vec3((aFlex-2.5)/1., 1., 0.);
            else if(aFlex >= 1.0)
            return vec3(0., 1., (2.5-aFlex)/1.5);
            else
            return vec3(0., aFlex, 1.);
    }
    return u.defaultColor.rgb;
}

void lookup(float dist, out int i0, out int i1, out float t)
{
    float f = clamp(dist, 0., u.styleParams.z)/STEP;
    int last = int(samples.length()) - 1;
    i0 = min(int(floor(f)), last);
    i1 = min(i0 + 1, last);
    t = fract(f);
}

void main(void)
{
    float minZ = u.styleParams.x;
    int i0, i1;
    float t;
    lookup(aStartDist + (aPosition.z - minZ), i0, i1, t);
    Sample s0 = samples[i0];
    Sample s1 = samples[i1];

    vec3 iPos = mix(s0.pos.xyz, s1.pos.xyz, t);
    vec3 iLat = normalize(mix(s0.lat.xyz, s1.lat.xyz, t));
    vec3 iNorm = normalize(mix(s0.norm.xyz, s1.norm.xyz, t));

    // Flat-shaded styles take the frame of the triangle center for normals.
    int n0, n1;
    float nt;
    lookup(aStartDist + ((u.styleParams.w > 0.5 ? aPosition.z : aFaceRefZ) - minZ), n0, n1, nt);
    vec3 nLat = normalize(mix(samples[n0].lat.xyz, samples[n1].lat.xyz, nt));
    vec3 nNorm = normalize(mix(samples[n0].norm.xyz, samples[n1].norm.xyz, nt));
    vec3 nDir = normalize(mix(samples[n0].dir.xyz, samples[n1].dir.xyz, nt));

    Sample near = t < 0.5 ? s0 : s1;
    color = getColor(near.lat.w, near.pos.w, near.norm.w, near.forces.x, near.forces.y, near.dir.w);

    // Styles are modeled for sitting coasters; flip them for inverted heartlines.
    float side = u.styleParams.y < 0. ? -1. : 1.;
    float x = side*(aPosition.x*u.styleShape.x + u.styleShape.z);
    float y = side*(aPosition.y*u.styleShape.y + u.styleShape.w);

    vec3 warped = iPos - iLat*x - iNorm*y;
    bPosition = u.anchorBase * vec4(warped, 1.);
    if(u.sunParams.x > 1.5)
    {
        // Ground shadow pass (simpleSM.frag): flatten onto the floor along the light.
        vec4 ground = bPosition;
        ground.xyz -= ground.y*u.lightDir.xyz/u.lightDir.y;
        gl_Position = u.projectionMatrix * u.modelMatrix * ground;
    }
    else if(u.sunParams.x > 0.5)
    {
        // Sun shadow map pass (sunDepth.frag).
        gl_Position = u.sunMatrix * bPosition;
    }
    else
    {
        gl_Position = u.projectionMatrix * u.modelMatrix * bPosition;
        bPosition -= vec4(u.eyePos.xyz, 0.);
    }

    vec3 n = side*normalize(aNormal / max(abs(vec3(u.styleShape.xy, 1.)), vec3(0.0001)));
    vec3 warpedNormal = normalize(-(nLat*n.x) - (nNorm*n.y) + (nDir*n.z));
    bNormal = mat3(u.anchorBase) * warpedNormal;
    bUv = aUv;
    screenCoord = gl_Position;
}
