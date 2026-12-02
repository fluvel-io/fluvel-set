#version 440

// Full screen triangle: the fragment shader casts one ray per pixel.

layout(location = 0) in vec2 position;
layout(location = 0) out vec2 ndc;

void main()
{
    ndc = position;
    gl_Position = vec4(position, 0.0, 1.0);
}
