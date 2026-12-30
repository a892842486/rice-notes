# draws app.ico (sakura sticky note with a folded corner); build.bat runs this
Add-Type -AssemblyName System.Drawing
function Color($hex) { [System.Drawing.ColorTranslator]::FromHtml($hex) }

$sizes = 16, 20, 24, 32, 48, 64, 256
$images = @()
foreach ($s in $sizes) {
    $bmp = New-Object System.Drawing.Bitmap $s, $s
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = 'AntiAlias'
    $g.ScaleTransform($s / 256, $s / 256)

    $back = New-Object System.Drawing.Drawing2D.GraphicsPath
    $back.AddArc(8, 8, 112, 112, 180, 90)
    $back.AddArc(136, 8, 112, 112, 270, 90)
    $back.AddArc(136, 136, 112, 112, 0, 90)
    $back.AddArc(8, 136, 112, 112, 90, 90)
    $back.CloseFigure()
    $g.FillPath((New-Object System.Drawing.SolidBrush (Color '#1F171A')), $back)

    $note = New-Object System.Drawing.Drawing2D.GraphicsPath
    $note.AddArc(52, 52, 36, 36, 180, 90)
    $note.AddArc(168, 52, 36, 36, 270, 90)
    $note.AddLine(204, 154, 154, 204)
    $note.AddArc(52, 168, 36, 36, 90, 90)
    $note.CloseFigure()
    $g.FillPath((New-Object System.Drawing.SolidBrush (Color '#F7B7CC')), $note)

    [System.Drawing.Point[]]$fold = (New-Object System.Drawing.Point 204, 154), (New-Object System.Drawing.Point 154, 204), (New-Object System.Drawing.Point 154, 154)
    $g.FillPolygon((New-Object System.Drawing.SolidBrush (Color '#C46D8D')), $fold)

    $pen = New-Object System.Drawing.Pen (Color '#1F171A'), 14
    $pen.StartCap = 'Round'
    $pen.EndCap = 'Round'
    $g.DrawLine($pen, 86, 100, 170, 100)
    $g.DrawLine($pen, 86, 134, 138, 134)
    $g.Dispose()

    $ms = New-Object System.IO.MemoryStream
    $bmp.Save($ms, [System.Drawing.Imaging.ImageFormat]::Png)
    $images += , $ms.ToArray()
    $bmp.Dispose()
}

$out = New-Object System.IO.BinaryWriter ([System.IO.File]::Create((Join-Path $PSScriptRoot 'app.ico')))
$out.Write([uint16]0); $out.Write([uint16]1); $out.Write([uint16]$sizes.Count)
$offset = 6 + 16 * $sizes.Count
for ($i = 0; $i -lt $sizes.Count; $i++) {
    $side = [byte]($sizes[$i] % 256)
    $out.Write($side); $out.Write($side); $out.Write([byte]0); $out.Write([byte]0)
    $out.Write([uint16]1); $out.Write([uint16]32)
    $out.Write([uint32]$images[$i].Length); $out.Write([uint32]$offset)
    $offset += $images[$i].Length
}
foreach ($png in $images) { $out.Write([byte[]]$png) }
$out.Close()
