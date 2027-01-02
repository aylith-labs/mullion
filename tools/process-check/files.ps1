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
Set-Content "$Folder\good.glsl" 'void mainImage(out vec4 c, in vec2 p) { c = vec4(0.0, 1.0, 0.0, 1.0); }'
# The terminal as it is, with a green edge.
Set-Content "$Folder\edge.glsl" 'void mainImage(out vec4 c, in vec2 p) { vec2 uv = p / iResolution.xy; c = uv.x > 0.8 ? vec4(0.0, 1.0, 0.0, 1.0) : texture(iChannel0, uv); }'
# Too much for any graphics card. Nothing of it can be left out.
Set-Content "$Folder\slow.glsl" @'
void mainImage(out vec4 c, in vec2 p)
{
    vec2 uv = p / iResolution.xy;
    float x = uv.x;
    for (int i = 0; i < 100000000; ++i) { x = fract(sin(x * 12.9898 + float(i)) * 43758.5453); }
    c = texture(iChannel0, uv) + vec4(x * 0.0001);
}
'@

# Two pictures in turn, blue and red.
$encoder = [Windows.Media.Imaging.GifBitmapEncoder]::new()
foreach ($color in ([Drawing.Color]::Red), ([Drawing.Color]::Blue))
{
    $encoder.Frames.Add([Windows.Media.Imaging.BitmapFrame]::Create([IO.MemoryStream]::new((New-Picture 400 300 $color))))
}
$stream = [IO.File]::Create("$Folder\moving.gif")
$encoder.Save($stream)
$stream.Dispose()
