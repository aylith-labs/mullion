# The files that the test beside this file shows: good ones, and ones that mullion-reader.exe
# crashes or hangs on, because MULLION_READER_TEST is set.
param([Parameter(Mandatory)][string]$Folder)

[void](New-Item -ItemType Directory -Force $Folder)
Add-Type -AssemblyName System.Drawing, System.IO.Compression, PresentationCore, WindowsBase

function New-Picture([int]$Width, [int]$Height, [Drawing.Color]$Color, [int]$Noise = 0)
{
    $image = [Drawing.Bitmap]::new($Width, $Height)
    $graphics = [Drawing.Graphics]::FromImage($image)
    $graphics.Clear($Color)
    $random = [Random]::new(7)
    for ($i = 0; $i -lt $Noise; $i++)
    {
        $brush = [Drawing.SolidBrush]::new([Drawing.Color]::FromArgb($random.Next(256), $random.Next(256), $random.Next(256)))
        $graphics.FillRectangle($brush, $random.Next($Width), $random.Next($Height), 9, 9)
        $brush.Dispose()
    }
    $stream = [IO.MemoryStream]::new()
    $image.Save($stream, [Drawing.Imaging.ImageFormat]::Png)
    $graphics.Dispose()
    $image.Dispose()
    , $stream.ToArray()
}

# One page, blue at the lower left.
function New-Pdf([string]$Comment)
{
    $text = "%PDF-1.4`n"
    if ($Comment) { $text += "% $Comment`n" }
    $objects = '<</Type/Catalog/Pages 2 0 R>>', '<</Type/Pages/Kids[3 0 R]/Count 1>>',
        '<</Type/Page/Parent 2 0 R/MediaBox[0 0 300 200]/Contents 4 0 R/Resources<<>>>>',
        "<</Length 29>>stream`n0 0 1 rg 0 0 300 150 re f    `nendstream"
    $offsets = foreach ($i in 0..3) { $text.Length; $text += "$($i + 1) 0 obj$($objects[$i])endobj`n" }
    $table = $text.Length
    $text += "xref`n0 5`n0000000000 65535 f `n"
    foreach ($offset in $offsets) { $text += '{0:d10} 00000 n {1}' -f $offset, "`n" }
    $text + "trailer<</Size 5/Root 1 0 R>>`nstartxref`n$table`n%%EOF`n"
}

function New-Document([string]$Path, [string]$Words)
{
    Remove-Item $Path -ErrorAction SilentlyContinue
    $zip = [IO.Compression.ZipFile]::Open($Path, 'Create')
    $parts = [ordered]@{
        '[Content_Types].xml' = '<?xml version="1.0" encoding="UTF-8"?><Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types"><Default Extension="xml" ContentType="application/xml"/></Types>'
        'word/document.xml' = "<?xml version=`"1.0`" encoding=`"UTF-8`"?><w:document xmlns:w=`"http://schemas.openxmlformats.org/wordprocessingml/2006/main`"><w:body><w:p><w:r><w:t>$Words</w:t></w:r></w:p></w:body></w:document>"
    }
    foreach ($name in $parts.Keys)
    {
        # Not packed, so that the reader finds what it looks for.
        $writer = [IO.StreamWriter]::new($zip.CreateEntry($name, 'NoCompression').Open())
        $writer.Write($parts[$name])
        $writer.Dispose()
    }
    $zip.Dispose()
}

$red = New-Picture 400 300 ([Drawing.Color]::Red)
[IO.File]::WriteAllBytes("$Folder\good.png", $red)
[IO.File]::WriteAllBytes("$Folder\photo.png", (New-Picture 640 480 ([Drawing.Color]::Red) 400))
foreach ($what in 'crash', 'failfast', 'hang')
{
    $mark = "mullion-reader:$what"
    [IO.File]::WriteAllBytes("$Folder\$what.png", $red + [Text.Encoding]::ASCII.GetBytes($mark))
    [IO.File]::WriteAllText("$Folder\$what.pdf", (New-Pdf $mark), [Text.Encoding]::ASCII)
    New-Document "$Folder\$what.docx" "Words of $mark"
    Set-Content "$Folder\$what.glsl" "// $mark`nvoid mainImage(out vec4 c, in vec2 p) { c = vec4(0.0, 1.0, 0.0, 1.0); }"
    Set-Content "$Folder\mullion-reader-$what.hlsl" 'float4 main() : SV_Target { return float4(0, 1, 0, 1); }'
}
[IO.File]::WriteAllText("$Folder\good.pdf", (New-Pdf), [Text.Encoding]::ASCII)
New-Document "$Folder\good.docx" 'Words of a good document'
Set-Content "$Folder\pictures.md" "![one](crash.png)`n`n![two](good.png)`n`nText after the pictures"
Set-Content "$Folder\good.glsl" 'void mainImage(out vec4 c, in vec2 p) { c = vec4(0.0, 1.0, 0.0, 1.0); }'
# The terminal as it is, with a green edge.
Set-Content "$Folder\edge.glsl" 'void mainImage(out vec4 c, in vec2 p) { vec2 uv = p / iResolution.xy; c = uv.x > 0.8 ? vec4(0.0, 1.0, 0.0, 1.0) : texture(iChannel0, uv); }'

# A RetroArch preset with the same edge.
Set-Content "$Folder\edge.slang" @'
#version 450
layout(std140, set = 0, binding = 0) uniform UBO { mat4 MVP; } global;
#pragma stage vertex
layout(location = 0) in vec4 Position;
layout(location = 1) in vec2 TexCoord;
layout(location = 0) out vec2 vTexCoord;
void main() { gl_Position = global.MVP * Position; vTexCoord = TexCoord; }
#pragma stage fragment
layout(location = 0) in vec2 vTexCoord;
layout(location = 0) out vec4 FragColor;
layout(set = 0, binding = 2) uniform sampler2D Source;
void main() { FragColor = vTexCoord.x > 0.8 ? vec4(0.0, 1.0, 0.0, 1.0) : texture(Source, vTexCoord); }
'@
Set-Content "$Folder\edge.slangp" "shaders = 1`nshader0 = edge.slang"

# Red all over, 400x300, 256x256 and 64x64. Nothing here can write them.
$red = @{
    webp = 'UklGRiYAAABXRUJQVlA4TBoAAAAvj8FKAAcQ9Y/+BwQkSf//kxH9z/jPf/6fKQ=='
    avif = 'AAAAIGZ0eXBhdmlmAAAAAGF2aWZtaWYxbWlhZk1BMUIAAAD5bWV0YQAAAAAAAAAvaGRscgAAAAAAAAAAcGljdAAAAAAAAAAAAAAAAFBpY3R1cmVIYW5kbGVyAAAAAA5waXRtAAAAAAABAAAAHmlsb2MAAAAARAAAAQABAAAAAQAAASEAAAAmAAAAKGlpbmYAAAAAAAEAAAAaaW5mZQIAAAAAAQAAYXYwMUNvbG9yAAAAAGppcHJwAAAAS2lwY28AAAAUaXNwZQAAAAAAAAEAAAABAAAAABBwaXhpAAAAAAMICAgAAAAMYXYxQ4EADAAAAAATY29scm5jbHgAAgACAAIAAAAAF2lwbWEAAAAAAAAAAQABBAECgwQAAAAubWRhdAoHGB3//9sAgDIbEgAAABQAABABxXim/2135N2g8jYoOkd3ziaM'
    heic = 'AAAAIGZ0eXBoZWljAAAAAG1pZjFoZWljbWlhZk1pSEIAAAF6bWV0YQAAAAAAAAAhaGRscgAAAAAAAAAAcGljdAAAAAAAAAAAAAAAAAAAAAAOcGl0bQAAAAAAAQAAADhpaW5mAAAAAAACAAAAFWluZmUCAAAAAAEAAGh2YzEAAAAAFWluZmUCAAABAAIAAEV4aWYAAAAALGlsb2MAAAAARAAAAgABAAAAAQAAAeIAAAAiAAIAAAABAAACBAAAAEYAAADBaXBycAAAAKNpcGNvAAAAFGlzcGUAAAAAAAAAQAAAAEAAAAB3aHZjQwEBQAAAALAAAAAAAAPwAPz9+PgBAAsDoAABABhAAQwB//8BQAAAAwCwAAADAAADAAMqAkChAAEAKkIBAQFAAAADALAAAAMAAAMAA6AggQXKk7cuTcBDQIEAAAMAZAAAAwBkCKIAAQAHRAHAcYCbIAAAABBwaXhpAAAAAAMICAgAAAAWaXBtYQAAAAAAAAABAAEDAYIDAAAAGmlyZWYAAAAAAAAADmNkc2MAAgABAAEAAABAZnJlZQAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAcG1kYXQAAAAeKAGvC8Aapj/zif/+ofZe2v3Ow6weLXb0Re7BYAHNAAAAAElJKgAIAAAAAwAaAQUAAQAAADIAAAAbAQUAAQAAADoAAAAoAQMAAQAAAAIAAAAAAAAAYAAAAAEAAABgAAAAAQAAAA=='
}
foreach ($kind in $red.Keys) { [IO.File]::WriteAllBytes("$Folder\red.$kind", [Convert]::FromBase64String($red[$kind])) }

# Two pictures in turn, blue and red.
$encoder = [Windows.Media.Imaging.GifBitmapEncoder]::new()
foreach ($color in ([Drawing.Color]::Red), ([Drawing.Color]::Blue))
{
    $encoder.Frames.Add([Windows.Media.Imaging.BitmapFrame]::Create([IO.MemoryStream]::new((New-Picture 400 300 $color))))
}
$stream = [IO.File]::Create("$Folder\moving.gif")
$encoder.Save($stream)
$stream.Dispose()
