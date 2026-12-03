#version 440

// Rendering of a volume (3D texture) by following the rays of an orthographic camera:
// maximum intensity projection, with the voxels at the back darkened (depth), local maximum,
// lit surface and transparent volume (composition from the front to the back).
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
    vec4 render;     // x: mode (0 maximum, 1 depth, 2 local, 3 surface, 4 transparent),
                     // y: threshold (local, surface; 0 to 1 like the values of the volume),
                     // z: fade (depth) or opacity (transparent), from 0 to 1,
                     // w: 1 if the image of the volume is shown (0: the segmentation alone)
    vec4 planeAt;    // xyz: position of the three planes of the slice views, in texture
                     // coordinates (0 to 1) along x, y and z, w: 1 if they are drawn
    vec4 planeColors[3]; // color of the plane perpendicular to x, y and z
    vec4 view;      // x: half height of the view, y: aspect ratio (w / h),
                    // z: sign of the vertical axis of the normalized device coordinates,
                    // w: number of samples along a ray
    vec4 contour;   // x: layer of the segmentation surface shown (0, 1... counted from the viewer,
                    // -1, -2... from the back), y: number of colors of the palette (0: gray)
    vec4 palette[8]; // rgb: color of the palette, a: its place from 0 (black) to 1 (white)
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

// From the axes of a texture to the display axes (X, V, D), in the units of the box.
vec3 gradientInDisplay(vec3 gradient)
{
    return vec3(params.signs.x * gradient.x / (2.0 * params.halfExtent.x),
                params.signs.z * gradient.z / (2.0 * params.halfExtent.y),
                params.signs.y * gradient.y / (2.0 * params.halfExtent.z));
}

// Gradient of the values of the volume, in the display space (values per unit of the box).
vec3 volumeGradient(vec3 coordinates)
{
    vec3 e = 1.0 / vec3(textureSize(volumeTex, 0));

    return gradientInDisplay(vec3(
        textureLod(volumeTex, coordinates + vec3(e.x, 0.0, 0.0), 0.0).r -
            textureLod(volumeTex, coordinates - vec3(e.x, 0.0, 0.0), 0.0).r,
        textureLod(volumeTex, coordinates + vec3(0.0, e.y, 0.0), 0.0).r -
            textureLod(volumeTex, coordinates - vec3(0.0, e.y, 0.0), 0.0).r,
        textureLod(volumeTex, coordinates + vec3(0.0, 0.0, e.z), 0.0).r -
            textureLod(volumeTex, coordinates - vec3(0.0, 0.0, e.z), 0.0).r));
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

    vec3 inDisplay = gradientInDisplay(gradient);

    float length2 = dot(inDisplay, inDisplay);

    return length2 > 1e-12 ? -inDisplay * inversesqrt(length2) : -params.forward.xyz;
}

// The color of a brightness (0 to 1) in the palette: the colors are joined by straight lines.
vec3 tint(float level)
{
    int count = int(params.contour.y);

    if (count < 2)
        return vec3(level);

    vec4 previous = params.palette[0];

    if (level <= previous.a)
        return previous.rgb;

    for (int i = 1; i < 8; ++i)
    {
        if (i >= count)
            break;

        vec4 next = params.palette[i];

        if (level <= next.a)
            return mix(previous.rgb, next.rgb, (level - previous.a) / max(next.a - previous.a, 1e-5));

        previous = next;
    }

    return previous.rgb;
}

void main()
{
    // Size of a pixel in the units of the box, to draw lines of a given width.
    float pixel = fwidth(ndc.y) * params.view.x;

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

    int mode = int(params.render.x + 0.5);
    float threshold = params.render.y;
    float strength = params.render.z;

    // The window of the contrast control gives the black and the white of the values.
    float low = params.window.x;
    float range = max(params.window.y - params.window.x, 1e-6);

    float maximum = 0.0;

    // Depth: the largest value, the farther voxels being darkened.
    float faded = 0.0;

    // Local: the top of the first structure above the threshold.
    float top = 0.0;
    bool inStructure = false;
    bool structureEnded = false;

    // Surface: the first voxel above the threshold.
    bool surfaceHit = false;
    float surfaceT = 0.0;
    float previousValue = 0.0;

    // Transparent: color and opacity gathered from the front to the back.
    vec3 gathered = vec3(0.0);
    float opacity = 0.0;

    // The planes of the slice views, composed from the front like the voxels (the other modes
    // draw them over the image).
    vec3 planeGathered = vec3(0.0);
    float planeOpacity = 0.0;
    vec3 previousCoordinates = vec3(0.0);

    // Width of the border of the planes (1.5 pixel) in the texture coordinates.
    vec3 borderWidth = 1.5 * pixel /
                       (2.0 * vec3(params.halfExtent.x, params.halfExtent.z, params.halfExtent.y));

    // The surface of the segmentation shown: the layer asked for among the crossings of the
    // boundary along the ray (in and out), counted from the viewer or from the back (the last
    // four crossings are kept for that).
    int layer = int(params.contour.x);
    // Translucent, the surface is seen with the ones behind it: the crossings from the layer
    // asked for are kept (up to eight, or only the first when it is opaque).
    int kept = 0;
    int maxKept = params.shell.a >= 0.999 ? 1 : 8;
    float previousInside = 0.0;
    bool previousState = false;
    int crossings = 0;
    float crossingT[8];

    bool wantsShell = params.shell.a > 0.0;

    for (int i = 0; i < count; ++i)
    {
        float t = tNear + (float(i) + 0.5) * step;
        vec3 p = origin + direction * t;
        vec3 coordinates = textureCoordinates(p);

        float value = textureLod(volumeTex, coordinates, 0.0).r;

        // A plane is crossed between the previous sample and this one. The ones behind the
        // surface (mode Surface) or the structure (mode Local) that stops the ray are hidden.
        bool rayOpen = params.render.w < 0.5 ||
                       !((mode == 3 && surfaceHit) || (mode == 2 && structureEnded));

        if (params.planeAt.w > 0.5 && i > 0 && rayOpen)
        {
            for (int k = 0; k < 3; ++k)
            {
                float before = previousCoordinates[k] - params.planeAt[k];
                float after = coordinates[k] - params.planeAt[k];

                if (before * after <= 0.0 && before != after)
                {
                    vec3 crossing = mix(previousCoordinates, coordinates, before / (before - after));

                    int a = (k + 1) % 3;
                    int b = (k + 2) % 3;

                    bool border = min(crossing[a], 1.0 - crossing[a]) < borderWidth[a] ||
                                  min(crossing[b], 1.0 - crossing[b]) < borderWidth[b];

                    float alpha = border ? 0.9 : 0.11;
                    vec3 planeColor = params.planeColors[k].rgb;

                    if (mode == 4)
                    {
                        gathered += (1.0 - opacity) * alpha * planeColor;
                        opacity += (1.0 - opacity) * alpha;
                    }
                    else
                    {
                        planeGathered += (1.0 - planeOpacity) * alpha * planeColor;
                        planeOpacity += (1.0 - planeOpacity) * alpha;
                    }
                }
            }
        }

        previousCoordinates = coordinates;

        maximum = max(maximum, value);

        if (mode == 1)
        {
            faded = max(faded, value * (1.0 - strength * (float(i) + 0.5) / float(count)));
        }
        else if (mode == 2)
        {
            if (!structureEnded)
            {
                if (value >= threshold)
                {
                    inStructure = true;
                    top = max(top, value);
                }
                else if (inStructure)
                {
                    structureEnded = true;
                }
            }
        }
        else if (mode == 3)
        {
            if (!surfaceHit && value >= threshold)
            {
                float along = (threshold - previousValue) / max(value - previousValue, 1e-4);

                surfaceT = t - step * (1.0 - clamp(along, 0.0, 1.0));
                surfaceHit = true;
            }

            previousValue = value;
        }
        else if (mode == 4 && opacity < 0.98)
        {
            // The window is the transfer function: transparent below it, opaque above it.
            float level = clamp((value - low) / range, 0.0, 1.0);

            float alpha = 1.0 - exp(-strength * 24.0 * level * level * step);

            if (alpha > 0.002)
            {
                // The edges are shaded with the slope of the volume, the flat parts are not.
                vec3 slope = volumeGradient(coordinates);
                float edge = clamp(length(slope) * 0.15, 0.0, 1.0);
                float lit = 0.35 + 0.65 * abs(dot(normalize(slope + 1e-9), direction));

                vec3 color = tint(level) * mix(1.0, lit, edge);

                gathered += (1.0 - opacity) * alpha * color;
                opacity += (1.0 - opacity) * alpha;
            }
        }

        if (wantsShell && !(layer >= 0 && kept >= maxKept))
        {
            float inside = textureLod(insideTex, coordinates, 0.0).r;
            bool state = inside >= 0.5;

            if (state != previousState)
            {
                // Where the value crosses 0.5 between the two last samples.
                float change = inside - previousInside;
                float along = abs(change) > 1e-4 ? (0.5 - previousInside) / change : 1.0;
                float crossing = t - step * (1.0 - clamp(along, 0.0, 1.0));

                if (layer >= 0)
                {
                    if (crossings >= layer && kept < maxKept)
                    {
                        crossingT[kept] = crossing;
                        ++kept;
                    }
                }
                else
                {
                    crossingT[crossings & 3] = crossing;
                }

                ++crossings;
            }

            previousState = state;
            previousInside = inside;
        }

        // Nothing more to find on the ray (counted from the back, it is the whole ray).
        bool shellDone = !wantsShell || (layer >= 0 && kept >= maxKept);

        if (shellDone && ((mode == 3 && surfaceHit) || (mode == 2 && structureEnded) ||
                          (mode == 4 && opacity >= 0.98)))
            break;
    }

    vec3 color = vec3(0.0);

    if (mode == 3)
    {
        if (surfaceHit)
        {
            vec3 position = origin + direction * surfaceT;
            vec3 slope = volumeGradient(textureCoordinates(position));

            // The surface faces the viewer where the values grow toward the inside.
            vec3 normal = length(slope) > 1e-9 ? -normalize(slope) : -direction;

            float lit = 0.25 + 0.75 * max(dot(normal, -direction), 0.0);
            float fade = 1.0 - 0.3 * (surfaceT - tNear) / max(tFar - tNear, 1e-6);

            color = tint(clamp((threshold - low) / range, 0.0, 1.0)) * (lit * fade);
        }
    }
    else if (mode == 4)
    {
        color = gathered;
    }
    else
    {
        float best = mode == 1 ? faded : ((mode == 2 && inStructure) ? top : maximum);

        color = tint(clamp((best - low) / range, 0.0, 1.0));
    }

    // Counted from the back: the layer is known once the ray is over.
    int shown = 0;
    int first = 0;

    if (wantsShell)
    {
        if (layer >= 0)
        {
            shown = kept;
        }
        else if (crossings >= -layer)
        {
            shown = -layer;
            first = crossings + layer;
        }
    }

    // Without the image, only the segmentation (and the planes) remain.
    if (params.render.w < 0.5)
        color = vec3(0.0);

    // The surfaces, from the back to the front.
    for (int j = shown - 1; j >= 0; --j)
    {
        float surfaceAt = crossingT[layer >= 0 ? j : ((first + j) & 3)];
        vec3 normal = shellNormal(origin + direction * surfaceAt);

        // The back of the surface (where the ray leaves the segmentation) is lit as the front.
        if (dot(normal, direction) > 0.0)
            normal = -normal;

        // Light from the viewer, with some ambient light.
        float lit = 0.25 + 0.75 * max(dot(normal, -direction), 0.0);

        color = mix(color, params.shell.rgb * lit, params.shell.a);
    }

    // The planes are over the image.
    color = planeGathered + (1.0 - planeOpacity) * color;

    fragColor = vec4(color, 1.0);
}
