# Shaders

A shader is a small program for the graphics card that gets the finished picture of a pane and
draws it differently: with a glow, as an old monitor, or with a trail behind the cursor. A pane can
have several. Each gets what the one before it has drawn.

1. Save a shader as a file. `.glsl` files made for Ghostty or
   [Shadertoy](https://www.shadertoy.com) work, and so do `.hlsl` files made for Windows Terminal
   and RetroArch presets (see below).
2. Open a profile, go to **Appearance → Shaders** and select **Add a shader**.
3. The arrows change the order.

To begin with, there is a cursor trail among
[Mullion's samples](https://github.com/aylith-labs/mullion/tree/main/samples/PixelShaders), next to
some in HLSL. Read a shader before you use it, or get it from somebody you trust: a bad one can
make a pane unreadable. The command **Toggle terminal visual effects** turns all of them off and on
again. It also reads the files again, for when you are writing one.

If a shader has a mistake, Mullion shows what is wrong and in which line, and leaves it out. The
others still run.

## RetroArch presets

[RetroArch](https://www.retroarch.com) imitates old screens and video tapes with several shaders in
a row. A `.slangp` file is such a preset, and Mullion can use it.

1. Download [all of them](https://github.com/libretro/slang-shaders/archive/refs/heads/master.zip)
   and extract the file. A preset needs the files around it, so keep the folders as they are.
2. Add a `.slangp` file under **Appearance → Shaders**, for example `crt\crt-royale.slangp` or
   `vhs\ntsc-vcr.slangp`.

The first time, a big preset can take several seconds to get ready. Until then the pane looks as it
does without it. Presets were made for the few pixels of old games, so some make small text hard to
read. A pane with a preset isn't transparent.

## Motion

A shader that moves is drawn anew for every frame, and keeps the graphics card busy.

- **In the focused pane** (the usual choice): the others stand still until they get the focus or new output.
- **Always**
- **Never**

## In settings.json

```json
{
    "name": "Ubuntu",
    "shaders": [
        "C:\\Shaders\\CursorTrail.glsl",
        "%USERPROFILE%\\Shaders\\crt.glsl"
    ],
    "shaderAnimation": "focused"
}
```

`shaderAnimation` is `focused`, `always` or `never`. Both settings can also be in
`unfocusedAppearance`, such as an empty list to have no shaders in panes without the focus. A shader
in `experimental.pixelShaderPath` runs before those in the list.

## Writing one

A GLSL shader has a function `mainImage`. This one turns the colors around:

```glsl
void mainImage(out vec4 fragColor, in vec2 fragCoord)
{
    vec4 color = texture(iChannel0, fragCoord / iResolution.xy);
    fragColor = vec4(color.a - color.rgb, color.a);
}
```

`fragCoord` counts pixels from the upper left corner. These are the values it can use:

| Name | What it is |
| --- | --- |
| `iChannel0` | The picture so far |
| `iResolution` | Its size in pixels |
| `iTime`, `iTimeDelta` | Seconds since the shader started, and since the last frame |
| `iFrame`, `iFrameRate` | The number of the frame, and how many there are in a second |
| `iDate` | Year, month from 0, day, and seconds since midnight |
| `iCurrentCursor`, `iPreviousCursor` | Where the cursor is and where it was: left edge, lower edge, width, height |
| `iCurrentCursorColor`, `iPreviousCursorColor` | Its colors |
| `iCurrentCursorStyle`, `iPreviousCursorStyle` | Its shape, one of `CURSORSTYLE_BLOCK`, `CURSORSTYLE_BLOCK_HOLLOW`, `CURSORSTYLE_BAR`, `CURSORSTYLE_UNDERLINE` |
| `iCursorVisible` | 0 while it is hidden or blinks |
| `iTimeCursorChange` | The `iTime` at which it moved or changed its color |
| `iFocus`, `iTimeFocus` | 1 in the focused pane, and the `iTime` at which it got the focus |
| `iPalette[256]` | The colors of the terminal |
| `iBackgroundColor`, `iForegroundColor`, `iCursorColor`, `iCursorText`, `iSelectionBackgroundColor`, `iSelectionForegroundColor` | More of its colors |

`iMouse`, `iChannelTime` and `iSampleRate` exist, so that shaders that mention them work, but are
always 0. `iChannel1` to `iChannel3` don't exist.
