#version 440

// Maximum intensity projection of a volume (3D texture), orthographic camera.
//
// The space of the ray is the display space of the volume (the one of the CPU rendering): X goes to
// the right of the screen, V to the bottom and D away from the viewer when the camera is at 0.
// The volume is a box centered on the origin whose half sizes along X, V and D are in halfExtent
// (the longest side is 1). The camera is described by its three axes expressed in that space.

layout(location = 0) in vec2 ndc;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform Params
{
    vec4 right;      // xyz: screen right axis
    vec4 up;         // xyz: screen up axis
    vec4 forward;    // xyz: viewing direction
    vec4 halfExtent; // xyz: half size of the box along X, V and D
    vec4 signs;      // xyz: sign of the index x, y and z of the voxels along X, D and V
    vec4 window;    // x: minimum shown as black, y: maximum shown as white (0 to 1)
    vec4 shell;      // rgb: color of the segmentation surface, a: its opacity (0: not drawn)
    vec4 view;      // x: half height of the view, y: aspect ratio (w / h),
                    // z: sign of the vertical axis of the normalized device coordinates,
                    // w: number of samples along a ray
} params;

layout(binding = 1) uniform sampler3D volumeTex;

// The inside of the segmentation: 1 inside, 0 outside, on a grid that may be coarser than the one
// of the volume (the segmentation of a downscaled volume). The surface lies at 0.5.
layout(binding = 2) uniform sampler3D insideTex;

// Coordinates in a texture of a point of the display space.
// The index x follows X, y follows D and z follows V.
vec3 textureCoordinates(vec3 p)
{
    return vec3(0.5 + params.signs.x * p.x / (2.0 * params.halfExtent.x),
                0.5 + params.signs.y * p.z / (2.0 * params.halfExtent.z),
                0.5 + params.signs.z * p.y / (2.0 * params.halfExtent.y));
}

// Normal of the segmentation surface (pointing outside) in the display space.
vec3 shellNormal(vec3 p)
{
    vec3 coordinates = textureCoordinates(p);
    vec3 e = 1.5 / vec3(textureSize(insideTex, 0));

    vec3 gradient = vec3(
        textureLod(insideTex, coordinates + vec3(e.x, 0.0, 0.0), 0.0).r -
            textureLod(insideTex, coordinates - vec3(e.x, 0.0, 0.0), 0.0).r,
        textureLod(insideTex, coordinates + vec3(0.0, e.y, 0.0), 0.0).r -
            textureLod(insideTex, coordinates - vec3(0.0, e.y, 0.0), 0.0).r,
        textureLod(insideTex, coordinates + vec3(0.0, 0.0, e.z), 0.0).r -
            textureLod(insideTex, coordinates - vec3(0.0, 0.0, e.z), 0.0).r);

    // From the axes of the texture to the display axes (X, V, D), in the units of the box.
    vec3 inDisplay = vec3(params.signs.x * gradient.x / (2.0 * params.halfExtent.x),
                          params.signs.z * gradient.z / (2.0 * params.halfExtent.y),
                          params.signs.y * gradient.y / (2.0 * params.halfExtent.z));

    float length2 = dot(inDisplay, inDisplay);

    return length2 > 1e-12 ? -inDisplay * inversesqrt(length2) : -params.forward.xyz;
}

void main()
{
    vec2 screen = vec2(ndc.x * params.view.y, ndc.y * params.view.z) * params.view.x;

    vec3 origin = params.right.xyz * screen.x + params.up.xyz * screen.y - params.forward.xyz * 2.0;
    vec3 direction = params.forward.xyz;

    // Entry and exit of the ray in the box (slab method).
    vec3 safe = mix(direction, vec3(1e-6), lessThan(abs(direction), vec3(1e-6)));
    vec3 inverse = 1.0 / safe;

    vec3 t0 = (-params.halfExtent.xyz - origin) * inverse;
    vec3 t1 = (params.halfExtent.xyz - origin) * inverse;

    vec3 tNear3 = min(t0, t1);
    vec3 tFar3 = max(t0, t1);

    float tNear = max(max(tNear3.x, tNear3.y), tNear3.z);
    float tFar = min(min(tFar3.x, tFar3.y), tFar3.z);

    if (tFar <= tNear)
    {
        fragColor = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }

    int count = int(params.view.w);
    float step = (tFar - tNear) / float(count);

    float maximum = 0.0;

    // First point of the segmentation met by the ray (the surface), if any.
    bool shellHit = false;
    float shellT = 0.0;
    float previousInside = 0.0;

    for (int i = 0; i < count; ++i)
    {
        float t = tNear + (float(i) + 0.5) * step;
        vec3 p = origin + direction * t;
        vec3 coordinates = textureCoordinates(p);

        maximum = max(maximum, textureLod(volumeTex, coordinates, 0.0).r);

        if (params.shell.a > 0.0 && !shellHit)
        {
            float inside = textureLod(insideTex, coordinates, 0.0).r;

            if (inside >= 0.5)
            {
                // Where the value crosses 0.5 between the two last samples.
                float along = (0.5 - previousInside) / max(inside - previousInside, 1e-4);

                shellT = t - step * (1.0 - clamp(along, 0.0, 1.0));
                shellHit = true;
            }

            previousInside = inside;
        }
    }

    float level = clamp((maximum - params.window.x) / max(params.window.y - params.window.x, 1e-6),
                        0.0, 1.0);

    vec3 color = vec3(level);

    if (shellHit)
    {
        vec3 normal = shellNormal(origin + direction * shellT);

        // Light from the viewer, with some ambient light.
        float lit = 0.25 + 0.75 * max(dot(normal, -direction), 0.0);

        color = mix(color, params.shell.rgb * lit, params.shell.a);
    }

    fragColor = vec4(color, 1.0);
}
