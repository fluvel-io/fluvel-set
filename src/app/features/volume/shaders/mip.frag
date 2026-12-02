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
    vec4 view;      // x: half height of the view, y: aspect ratio (w / h),
                    // z: sign of the vertical axis of the normalized device coordinates,
                    // w: number of samples along a ray
} params;

layout(binding = 1) uniform sampler3D volumeTex;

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

    for (int i = 0; i < count; ++i)
    {
        vec3 p = origin + direction * (tNear + (float(i) + 0.5) * step);

        // The index x follows X, y follows D and z follows V.
        vec3 coordinates = vec3(0.5 + params.signs.x * p.x / (2.0 * params.halfExtent.x),
                                0.5 + params.signs.y * p.z / (2.0 * params.halfExtent.z),
                                0.5 + params.signs.z * p.y / (2.0 * params.halfExtent.y));

        maximum = max(maximum, textureLod(volumeTex, coordinates, 0.0).r);
    }

    float level = clamp((maximum - params.window.x) / max(params.window.y - params.window.x, 1e-6),
                        0.0, 1.0);

    fragColor = vec4(vec3(level), 1.0);
}
