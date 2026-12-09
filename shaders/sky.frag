#version 440

layout(binding = 1) uniform samplerCube skyTex;

layout(location = 0) in vec3 texCoord;

layout(location = 0) out vec4 oFragColor;

void main(void)
{
    oFragColor = vec4(texture(skyTex, normalize(texCoord)).rgb, 1.);
}
