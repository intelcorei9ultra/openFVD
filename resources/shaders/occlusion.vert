#version 440

layout(location = 0) in vec3 aPosition;

layout(location = 0) out vec2 texCoord;

// aPosition is in normalized device coordinates. Render-target textures are
// addressed so that uv = 0.5*(ndc+1) on every backend.
void main(void)
{
    gl_Position = vec4(aPosition.xy, 0., 1.);
    texCoord = aPosition.xy*0.5+vec2(0.5, 0.5);
}
