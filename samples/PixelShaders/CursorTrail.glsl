// Copyright (c) Microsoft Corporation.
// Licensed under the MIT license.
//
// A light that runs after the cursor when it jumps.

const float Duration = 0.3; // in seconds
const float Strength = 0.75;

void mainImage(out vec4 fragColor, in vec2 fragCoord)
{
    fragColor = texture(iChannel0, fragCoord / iResolution.xy);

    // xy is the left and the lower edge, zw the size.
    vec2 from = iPreviousCursor.xy + iPreviousCursor.zw * vec2(0.5, -0.5);
    vec2 to = iCurrentCursor.xy + iCurrentCursor.zw * vec2(0.5, -0.5);
    float cell = max(iCurrentCursor.w, 16.0);

    float progress = clamp((iTime - iTimeCursorChange) / Duration, 0.0, 1.0);
    // Typing moves the cursor too, but not far enough.
    if (progress >= 1.0 || distance(from, to) < cell * 1.5)
    {
        return;
    }

    // The end of the light catches up with the cursor, fast at first.
    vec2 tail = mix(from, to, 1.0 - pow(1.0 - progress, 3.0));
    vec2 path = to - tail;
    float along = clamp(dot(fragCoord - tail, path) / max(dot(path, path), 0.001), 0.0, 1.0);
    float width = mix(0.1, 0.5, along) * cell;
    float light = 1.0 - smoothstep(width * 0.4, width, distance(fragCoord, tail + path * along));

    fragColor = mix(fragColor, vec4(iCurrentCursorColor.rgb, 1.0), light * along * (1.0 - progress) * Strength);
}
