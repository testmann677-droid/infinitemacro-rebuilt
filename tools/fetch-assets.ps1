# Fetches the Inter fonts (Regular + Medium) and draws the app icon.
# The original app embeds Inter Regular/Medium (RCDATA 101/102) and a dark rounded icon with the accent infinity mark.
$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.Drawing

$root = Split-Path -Parent $PSScriptRoot
$assets = Join-Path $root "src\assets"
$fonts = Join-Path $assets "fonts"
New-Item -ItemType Directory -Force $fonts | Out-Null

$tmp = Join-Path $env:RUNNER_TEMP "inter-4.1"
if (-not (Test-Path (Join-Path $tmp "extras\ttf\Inter-Regular.ttf"))) {
    $zip = Join-Path $env:RUNNER_TEMP "inter-4.1.zip"
    Write-Host "Downloading Inter 4.1..."
    Invoke-WebRequest -Uri "https://github.com/rsms/inter/releases/download/v4.1/Inter-4.1.zip" -OutFile $zip -UseBasicParsing
    Expand-Archive -Path $zip -DestinationPath $tmp -Force
}
Copy-Item (Join-Path $tmp "extras\ttf\Inter-Regular.ttf") (Join-Path $fonts "Inter-Regular.ttf") -Force
Copy-Item (Join-Path $tmp "extras\ttf\Inter-Medium.ttf") (Join-Path $fonts "Inter-Medium.ttf") -Force
Write-Host "Fonts ready:"
Get-ChildItem $fonts | Select-Object Name, Length

function New-IconBitmap([int]$s) {
    $bmp = [System.Drawing.Bitmap]::new($s, $s, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
    $g.Clear([System.Drawing.Color]::Transparent)
    $pad = [float]($s * 0.05)
    $w = [float]($s - 2 * $pad)
    $r = [float]($s * 0.24)
    $d = $r * 2
    $path = [System.Drawing.Drawing2D.GraphicsPath]::new()
    $path.AddArc($pad, $pad, $d, $d, 180, 90)
    $path.AddArc($pad + $w - $d, $pad, $d, $d, 270, 90)
    $path.AddArc($pad + $w - $d, $pad + $w - $d, $d, $d, 0, 90)
    $path.AddArc($pad, $pad + $w - $d, $d, $d, 90, 90)
    $path.CloseFigure()
    $bg = [System.Drawing.SolidBrush]::new([System.Drawing.Color]::FromArgb(255, 16, 17, 21))
    $g.FillPath($bg, $path)
    $th = [float]([Math]::Max(1.15, $s * 0.072))
    $pen = [System.Drawing.Pen]::new([System.Drawing.Color]::FromArgb(255, 242, 169, 126), $th)
    $pen.StartCap = [System.Drawing.Drawing2D.LineCap]::Round
    $pen.EndCap = [System.Drawing.Drawing2D.LineCap]::Round
    $rr = [float]($s * 0.185)
    $dx = [float]($s * 0.150)
    $cx = [float]($s * 0.5)
    $cy = [float]($s * 0.5)
    $g.DrawEllipse($pen, $cx - $dx - $rr, $cy - $rr, 2 * $rr, 2 * $rr)
    $g.DrawEllipse($pen, $cx + $dx - $rr, $cy - $rr, 2 * $rr, 2 * $rr)
    $g.Dispose()
    return $bmp
}

$bmp = New-IconBitmap 256
$pms = [System.IO.MemoryStream]::new()
$bmp.Save($pms, [System.Drawing.Imaging.ImageFormat]::Png)
[System.IO.File]::WriteAllBytes((Join-Path $assets "app_icon.png"), $pms.ToArray())
$bmp.Dispose()

# Classic DIB icon entries (32 bpp BGRA pixels + AND mask) so rc.exe can embed it.
function New-IconDib([int]$s) {
    $bmp = New-IconBitmap $s
    $rect = [System.Drawing.Rectangle]::new(0, 0, $s, $s)
    $lock = $bmp.LockBits($rect, [System.Drawing.Imaging.ImageLockMode]::ReadOnly, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $stride = $lock.Stride
    $raw = New-Object byte[] ($stride * $s)
    [System.Runtime.InteropServices.Marshal]::Copy($lock.Scan0, $raw, 0, $raw.Length)
    $bmp.UnlockBits($lock)
    $bmp.Dispose()
    $ms = [System.IO.MemoryStream]::new()
    $bw = [System.IO.BinaryWriter]::new($ms)
    $bw.Write([uint32]40)
    $bw.Write([int32]$s)
    $bw.Write([int32](2 * $s))
    $bw.Write([uint16]1)
    $bw.Write([uint16]32)
    $bw.Write([uint32]0)
    $bw.Write([uint32]($s * $s * 4))
    $bw.Write([int32]0)
    $bw.Write([int32]0)
    $bw.Write([uint32]0)
    $bw.Write([uint32]0)
    for ($y = $s - 1; $y -ge 0; $y--) { $bw.Write($raw, $y * $stride, $s * 4) }
    $andRow = [int]([Math]::Floor(($s + 31) / 32) * 4)
    $bw.Write((New-Object byte[] ($andRow * $s)))
    $bw.Flush()
    $bytes = $ms.ToArray()
    $bw.Close()
    return $bytes
}

$sizes = 16, 24, 32, 48, 64, 128, 256
$imgs = @()
foreach ($sz in $sizes) { $imgs += , (New-IconDib $sz) }
$fs = [System.IO.File]::Create((Join-Path $assets "app.ico"))
$bw = [System.IO.BinaryWriter]::new($fs)
$bw.Write([uint16]0)
$bw.Write([uint16]1)
$bw.Write([uint16]$sizes.Count)
$offset = 6 + 16 * $sizes.Count
for ($i = 0; $i -lt $sizes.Count; $i++) {
    $sz = $sizes[$i]
    $data = [byte[]]$imgs[$i]
    $b = if ($sz -ge 256) { [byte]0 } else { [byte]$sz }
    $bw.Write($b); $bw.Write($b); $bw.Write([byte]0); $bw.Write([byte]0)
    $bw.Write([uint16]1); $bw.Write([uint16]32)
    $bw.Write([uint32]$data.Length); $bw.Write([uint32]$offset)
    $offset += $data.Length
}
for ($i = 0; $i -lt $sizes.Count; $i++) { $bw.Write([byte[]]$imgs[$i]) }
$bw.Close()
$fs.Close()
Write-Host "Icon written: $((Get-Item (Join-Path $assets 'app.ico')).Length) bytes"
