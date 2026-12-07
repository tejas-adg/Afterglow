# Reproduce the master SVG in its 64-unit coordinate space using Windows GDI+.
Add-Type -AssemblyName System.Drawing
$entries = @()
foreach ($n in 16,20,24,32,40,48,64,128,256) {
    $hi = [Drawing.Bitmap]::new($n*4,$n*4)
    $g = [Drawing.Graphics]::FromImage($hi)
    $g.SmoothingMode = 'AntiAlias'
    $g.ScaleTransform($n/16,$n/16)
    $box = [Drawing.Drawing2D.GraphicsPath]::new()
    $box.AddArc(0,0,28,28,180,90)
    $box.AddArc(36,0,28,28,270,90)
    $box.AddArc(36,36,28,28,0,90)
    $box.AddArc(0,36,28,28,90,90)
    $box.CloseFigure()
    $bg = [Drawing.SolidBrush]::new([Drawing.ColorTranslator]::FromHtml('#211433'))
    $g.FillPath($bg,$box)
    $g.TranslateTransform(31,33)
    $g.RotateTransform(-34)
    $g.TranslateTransform(-31,-33)
    $pink = [Drawing.Pen]::new([Drawing.ColorTranslator]::FromHtml('#ff72bd'),5.2)
    $g.DrawEllipse($pink,[single]11.3,[single]17.2,[single]39.4,[single]31.6)
    $cap = [Drawing.Drawing2D.GraphicsPath]::new()
    $cap.AddBezier([single]50,[single]28,[single]53.1,[single]28.7,[single]56.6,[single]30.1,[single]59.1,[single]31.7)
    # The master uses a clockwise 1.5-unit circular arc with a 2.6-unit vertical chord.
    $cx = 59.1-[Math]::Sqrt(1.5*1.5-1.3*1.3)
    $angle = [Math]::Asin(1.3/1.5)*180/[Math]::PI
    $cap.AddArc([single]($cx-1.5),[single]31.5,[single]3,[single]3,[single](-$angle),[single](2*$angle))
    $cap.AddBezier([single]59.1,[single]34.3,[single]56.6,[single]35.9,[single]53.1,[single]37.3,[single]50,[single]38)
    $cap.CloseFigure()
    $gold = [Drawing.SolidBrush]::new([Drawing.ColorTranslator]::FromHtml('#ffdf96'))
    $g.FillPath($gold,$cap)
    $bmp = [Drawing.Bitmap]::new($n,$n)
    $out = [Drawing.Graphics]::FromImage($bmp)
    $out.InterpolationMode = 'HighQualityBicubic'
    $out.PixelOffsetMode = 'Half'
    $out.DrawImage($hi,0,0,$n,$n)
    $png = [IO.MemoryStream]::new()
    $bmp.Save($png,[Drawing.Imaging.ImageFormat]::Png)
    $entries += [pscustomobject]@{Size=$n; Data=$png.ToArray()}
    foreach ($obj in $png,$out,$bmp,$gold,$cap,$pink,$bg,$box,$g,$hi) { $obj.Dispose() }
}
$writer = [IO.BinaryWriter]::new([IO.File]::Create((Join-Path $PSScriptRoot 'afterglow.ico')))
try {
    $writer.Write([uint16]0)
    $writer.Write([uint16]1)
    $writer.Write([uint16]$entries.Count)
    $offset = 6+16*$entries.Count
    foreach ($entry in $entries) {
        $writer.Write([byte]($entry.Size % 256))
        $writer.Write([byte]($entry.Size % 256))
        $writer.Write([uint16]0)
        $writer.Write([uint16]1)
        $writer.Write([uint16]32)
        $writer.Write([int]$entry.Data.Length)
        $writer.Write([int]$offset)
        $offset += $entry.Data.Length
    }
    foreach ($entry in $entries) { $writer.Write([byte[]]$entry.Data) }
} finally { $writer.Dispose() }
