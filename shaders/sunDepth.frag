#version 440

// Sun shadow map: stores the depth of the closest surface seen from the sun.
layout(location = 0) out vec4 depth;

void main(void)
{
    depth = vec4(gl_FragCoord.z, 0., 0., 1.);
}
