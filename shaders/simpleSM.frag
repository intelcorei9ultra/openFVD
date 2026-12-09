#version 440

layout(location = 0) in vec4 pos;

layout(location = 0) out vec4 visibility;

void main(void)
{
    visibility = clamp(vec4(-pos.y, -pos.y, -pos.y, 1.), 0., 1.);
}
