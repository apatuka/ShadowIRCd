# Repack the chosen PNG into a Windows icon. Builds use the checked-in ICO.
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName PresentationCore

$assets = Join-Path $PSScriptRoot '..\assets'
$source = [Uri]::new((Resolve-Path -LiteralPath (Join-Path $assets 'shadowircd.png')).Path)
$sizes = 16, 20, 24, 32, 40, 48, 64, 96, 128, 256
$frames = [Collections.Generic.List[byte[]]]::new()
foreach ($size in $sizes) {
    $bitmap = [Windows.Media.Imaging.BitmapImage]::new()
    $bitmap.BeginInit()
    $bitmap.CacheOption = [Windows.Media.Imaging.BitmapCacheOption]::OnLoad
    $bitmap.UriSource = $source
    $bitmap.DecodePixelWidth = $size
    $bitmap.EndInit()
    if ($bitmap.PixelHeight -ne $size) { throw 'Expected a square source image.' }
    $rgba = [Windows.Media.Imaging.FormatConvertedBitmap]::new(
        $bitmap, [Windows.Media.PixelFormats]::Bgra32, $null, 0)
    $encoder = [Windows.Media.Imaging.PngBitmapEncoder]::new()
    $encoder.Frames.Add([Windows.Media.Imaging.BitmapFrame]::Create($rgba))
    $stream = [IO.MemoryStream]::new()
    try {
        $encoder.Save($stream)
        $frames.Add($stream.ToArray())
    } finally { $stream.Dispose() }
}

# ICONDIR followed by one ICONDIRENTRY per PNG. Zero encodes 256 pixels.
$buffer = [IO.MemoryStream]::new()
$writer = [IO.BinaryWriter]::new($buffer)
try {
    $writer.Write([uint16]0)
    $writer.Write([uint16]1)
    $writer.Write([uint16]$frames.Count)
    $offset = 6 + 16 * $frames.Count
    for ($i = 0; $i -lt $frames.Count; $i++) {
        $side = [byte]($sizes[$i] % 256)
        $writer.Write($side)
        $writer.Write($side)
        $writer.Write([uint16]0)
        $writer.Write([uint16]1)
        $writer.Write([uint16]32)
        $writer.Write([uint32]$frames[$i].Length)
        $writer.Write([uint32]$offset)
        $offset += $frames[$i].Length
    }
    foreach ($frame in $frames) { $writer.Write($frame) }
    $writer.Flush()
    [IO.File]::WriteAllBytes((Join-Path $assets 'shadowircd.ico'), $buffer.ToArray())
} finally { $writer.Dispose() }
