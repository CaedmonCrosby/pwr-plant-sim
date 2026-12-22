# Generates ultra-crisp 2K vector-rendered automotive backlit display textures using .NET System.Drawing
# + Bahnschrift DIN automotive TrueType typography:
#   1. auto_gauge_cluster_2k.png  (2048x768)  - Twin circular Tachometer (0-8k RPM) + Speedometer (0-160 MPH) + Center OLED MID
#   2. auto_infotainment_2k.png   (2048x1152) - Dark-mode San Onofre Coastal CarPlay / GPS Navigation + Audio + Climate Bar
#   3. auto_hvac_panel_2k.png     (1024x384)  - Backlit Dual-Zone Climate Control & Center Switch Bank
#   4. auto_prndl_gate_2k.png     (512x1024)  - Illuminated P-R-N-D-S Shifter Gate Bezel
#   5. auto_cart_dash_2k.png      (1024x512)  - Industrial Electric Plant Utility Cart Digital LCD Cluster

Add-Type -AssemblyName System.Drawing

$outDir = Join-Path (Split-Path -Parent $MyInvocation.MyCommand.Path) "tex\car_pbr"
New-Item -ItemType Directory -Force $outDir | Out-Null

function New-Canvas([int]$W, [int]$H) {
    $bmp = New-Object System.Drawing.Bitmap($W, $H, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
    $g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
    $g.TextRenderingHint = [System.Drawing.Text.TextRenderingHint]::AntiAliasGridFit
    $g.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
    return @{ Bmp = $bmp; G = $g }
}

function Draw-CenteredText($g, [string]$text, $font, $brush, [float]$cx, [float]$cy) {
    $sf = New-Object System.Drawing.StringFormat
    $sf.Alignment = [System.Drawing.StringAlignment]::Center
    $sf.LineAlignment = [System.Drawing.StringAlignment]::Center
    $g.DrawString($text, $font, $brush, $cx, $cy, $sf)
    $sf.Dispose()
}

function Fill-RoundedRect($g, $brush, [float]$x, [float]$y, [float]$w, [float]$h, [float]$r) {
    $path = New-Object System.Drawing.Drawing2D.GraphicsPath
    $d = $r * 2
    $path.AddArc($x, $y, $d, $d, 180, 90)
    $path.AddArc($x + $w - $d, $y, $d, $d, 270, 90)
    $path.AddArc($x + $w - $d, $y + $h - $d, $d, $d, 0, 90)
    $path.AddArc($x, $y + $h - $d, $d, $d, 90, 90)
    $path.CloseFigure()
    $g.FillPath($brush, $path)
    $path.Dispose()
}

function Draw-RoundedRect($g, $pen, [float]$x, [float]$y, [float]$w, [float]$h, [float]$r) {
    $path = New-Object System.Drawing.Drawing2D.GraphicsPath
    $d = $r * 2
    $path.AddArc($x, $y, $d, $d, 180, 90)
    $path.AddArc($x + $w - $d, $y, $d, $d, 270, 90)
    $path.AddArc($x + $w - $d, $y + $h - $d, $d, $d, 0, 90)
    $path.AddArc($x, $y + $h - $d, $d, $d, 90, 90)
    $path.CloseFigure()
    $g.DrawPath($pen, $path)
    $path.Dispose()
}

function C([int]$a, [int]$r, [int]$g, [int]$b) { [System.Drawing.Color]::FromArgb($a, $r, $g, $b) }
function Pt([float]$x, [float]$y) { [System.Drawing.Point]::new([int]$x, [int]$y) }

# ============================================================================
# 1. 2K TWIN-DIAL AUTOMOTIVE INSTRUMENT GAUGE CLUSTER (2048 x 768)
#    Dial centers at EXACT U = 0.235 (Tachometer, left) and U = 0.765 (Speedometer, right), V = 0.50!
#    (C++ live 3D rotating SpeedNeedle & RpmNeedle pivot at these exact normalized positions!)
# ============================================================================
function Gen-GaugeCluster {
    $W = 2048; $H = 768
    $c = New-Canvas $W $H; $bmp = $c.Bmp; $g = $c.G

    # Deep luxury dark slate-carbon binnacle background with subtle radial vignette
    $bgBrush = New-Object System.Drawing.Drawing2D.LinearGradientBrush(
        (New-Object System.Drawing.Point(0, 0)),
        (New-Object System.Drawing.Point(0, $H)),
        (C 255 9 11 15), (C 255 4 5 8)
    )
    $g.FillRectangle($bgBrush, 0, 0, $W, $H)

    # Subtle micro carbon grid texture across backing plate
    $gridPen = New-Object System.Drawing.Pen((C 18 140 165 200), 1)
    for ($x = 0; $x -lt $W; $x += 12) { $g.DrawLine($gridPen, $x, 0, $x, $H) }
    for ($y = 0; $y -lt $H; $y += 12) { $g.DrawLine($gridPen, 0, $y, $W, $y) }

    $fontBig   = New-Object System.Drawing.Font("Bahnschrift", 42, [System.Drawing.FontStyle]::Bold)
    $fontMed   = New-Object System.Drawing.Font("Bahnschrift", 28, [System.Drawing.FontStyle]::Bold)
    $fontSm    = New-Object System.Drawing.Font("Bahnschrift", 18, [System.Drawing.FontStyle]::Regular)
    $fontXs    = New-Object System.Drawing.Font("Bahnschrift", 15, [System.Drawing.FontStyle]::Bold)
    $fontOled  = New-Object System.Drawing.Font("Bahnschrift", 54, [System.Drawing.FontStyle]::Bold)
    $fontOledS = New-Object System.Drawing.Font("Bahnschrift", 20, [System.Drawing.FontStyle]::Regular)

    $brWhite  = New-Object System.Drawing.SolidBrush((C 255 242 246 252))
    $brSilver = New-Object System.Drawing.SolidBrush((C 255 155 170 190))
    $brCyan   = New-Object System.Drawing.SolidBrush((C 255 88 210 255))
    $brRed    = New-Object System.Drawing.SolidBrush((C 255 255 58 46))
    $brAmber  = New-Object System.Drawing.SolidBrush((C 255 255 172 42))
    $brGreen  = New-Object System.Drawing.SolidBrush((C 255 58 232 130))

    # Helper to draw one precision analog automotive dial (angle 0 = 12 o'clock, sweep -130..+130 deg)
    function Draw-Dial([float]$cx, [float]$cy, [float]$R, [bool]$isTach) {
        # Outer dark recessed bezel + satin chrome metallic ring
        $outerPath = New-Object System.Drawing.Drawing2D.GraphicsPath
        $outerPath.AddEllipse($cx - $R, $cy - $R, $R * 2, $R * 2)
        $dialGrad = New-Object System.Drawing.Drawing2D.PathGradientBrush($outerPath)
        $dialGrad.CenterColor = (C 255 18 22 30)
        $dialGrad.SurroundColors = @((C 255 6 8 12))
        $g.FillPath($dialGrad, $outerPath)

        # Subtle concentric machined dial grooves
        $groovePen = New-Object System.Drawing.Pen((C 22 180 205 240), 1.5)
        foreach ($frac in @(0.92, 0.85, 0.72, 0.56, 0.36)) {
            $rr = $R * $frac
            $g.DrawEllipse($groovePen, $cx - $rr, $cy - $rr, $rr * 2, $rr * 2)
        }

        # Outer precision chrome + glowing ice-blue accent ring
        $penChrome = New-Object System.Drawing.Pen((C 235 190 200 214), 8)
        $penChromeIn = New-Object System.Drawing.Pen((C 180 70 82 98), 3)
        $penGlowArc = New-Object System.Drawing.Pen((C 135 72 190 255), 4)
        $g.DrawEllipse($penChrome, $cx - $R, $cy - $R, $R * 2, $R * 2)
        $g.DrawEllipse($penChromeIn, $cx - ($R - 7), $cy - ($R - 7), ($R - 7) * 2, ($R - 7) * 2)
        # GDI+ 0 deg = 3 o'clock, clockwise. -130 deg from 12 o'clock = 140 deg in GDI+, sweep +260 deg!
        $g.DrawArc($penGlowArc, $cx - ($R - 14), $cy - ($R - 14), ($R - 14) * 2, ($R - 14) * 2, 140, 260)

        # Redline arc on tachometer (6.5 to 8.0 out of 8.0)
        if ($isTach) {
            $aStart = 140 + (6.5 / 8.0) * 260
            $aSweep = (1.5 / 8.0) * 260
            $penRedArc = New-Object System.Drawing.Pen((C 235 245 42 36), 14)
            $g.DrawArc($penRedArc, $cx - ($R - 24), $cy - ($R - 24), ($R - 24) * 2, ($R - 24) * 2, $aStart, $aSweep)
            $penAmberArc = New-Object System.Drawing.Pen((C 190 255 155 24), 10)
            $g.DrawArc($penAmberArc, $cx - ($R - 24), $cy - ($R - 24), ($R - 24) * 2, ($R - 24) * 2, 140 + (5.8 / 8.0) * 260, (0.7 / 8.0) * 260)
        }

        $penMajW = New-Object System.Drawing.Pen((C 255 245 248 255), 5.0)
        $penMajR = New-Object System.Drawing.Pen((C 255 255 58 46), 5.5)
        $penMinW = New-Object System.Drawing.Pen((C 210 175 190 210), 2.4)
        $penMinR = New-Object System.Drawing.Pen((C 220 255 70 55), 2.6)

        $totalSub = if ($isTach) { 40 } else { 32 } # 8 major * 5 sub OR 16 major (0..160 by 10) * 2 sub
        for ($i = 0; $i -le $totalSub; $i++) {
            $frac = $i / [double]$totalSub
            $deg = 140.0 + $frac * 260.0
            $rad = $deg * [Math]::PI / 180.0
            $ca = [Math]::Cos($rad); $sa = [Math]::Sin($rad)
            $isMajor = if ($isTach) { ($i % 5) -eq 0 } else { ($i % 4) -eq 0 }
            $isHalf  = if ($isTach) { $false } else { ($i % 2) -eq 0 -and -not $isMajor }
            $inRed = $isTach -and ($frac -ge (6.5 / 8.0) - 0.001)

            $rOut = $R - 18
            $rIn = if ($isMajor) { $R - 52 } elseif ($isHalf) { $R - 40 } else { $R - 32 }
            $pen = if ($isMajor) { if ($inRed) { $penMajR } else { $penMajW } } else { if ($inRed) { $penMinR } else { $penMinW } }
            $g.DrawLine($pen, [float]($cx + $ca * $rIn), [float]($cy + $sa * $rIn), [float]($cx + $ca * $rOut), [float]($cy + $sa * $rOut))

            if ($isMajor) {
                $rLbl = $R - 86
                $lx = [float]($cx + $ca * $rLbl)
                $ly = [float]($cy + $sa * $rLbl)
                $lbl = if ($isTach) { [string]([int]($i / 5)) } else { [string]([int]($i * 5)) }
                $fnt = if ($isTach) { $fontBig } else { $fontMed }
                $br  = if ($inRed) { $brRed } else { $brWhite }
                Draw-CenteredText $g $lbl $fnt $br $lx $ly
            }
        }

        # Inner km/h micro-scale on speedometer
        if (-not $isTach) {
            for ($km = 0; $km -le 260; $km += 20) {
                $mph = $km * 0.621371
                if ($mph -gt 160) { continue }
                $deg = 140.0 + ($mph / 160.0) * 260.0
                $rad = $deg * [Math]::PI / 180.0
                $rKm = $R - 126
                if (($km % 40) -eq 0) {
                    Draw-CenteredText $g ([string]$km) $fontXs $brSilver ([float]($cx + [Math]::Cos($rad) * $rKm)) ([float]($cy + [Math]::Sin($rad) * $rKm))
                }
            }
        }

        # Dial unit caption & bottom sub-gauge (Fuel on left dial, Coolant Temp on right dial!)
        if ($isTach) {
            Draw-CenteredText $g "x1000 RPM" $fontSm $brSilver $cx ($cy - 88)
            # Bottom Fuel Gauge Arc (E ---- F, E=left at 145 deg, F=right at 35 deg)
            $penSubBg = New-Object System.Drawing.Pen((C 140 50 60 76), 10)
            $penSubFg = New-Object System.Drawing.Pen((C 245 240 246 255), 10)
            $g.DrawArc($penSubBg, $cx - 120, $cy + 40, 240, 170, 35, 110)
            $g.DrawArc($penSubFg, $cx - 120, $cy + 40, 240, 170, 58, 87)
            Draw-CenteredText $g "E" $fontXs $brRed ($cx - 98) ($cy + 178)
            Draw-CenteredText $g "FUEL" $fontXs $brSilver $cx ($cy + 168)
            Draw-CenteredText $g "F" $fontXs $brWhite ($cx + 98) ($cy + 178)
        } else {
            Draw-CenteredText $g "MPH" $fontSm $brWhite $cx ($cy - 88)
            Draw-CenteredText $g "km/h" $fontXs $brSilver $cx ($cy - 62)
            # Bottom Coolant Temp Arc (C=left at 145 deg -> normal midpoint at 90 deg)
            $penSubBg = New-Object System.Drawing.Pen((C 140 50 60 76), 10)
            $penSubFg = New-Object System.Drawing.Pen((C 245 88 205 255), 10)
            $g.DrawArc($penSubBg, $cx - 120, $cy + 40, 240, 170, 35, 110)
            $g.DrawArc($penSubFg, $cx - 120, $cy + 40, 240, 170, 90, 55)
            Draw-CenteredText $g "C" $fontXs $brCyan ($cx - 98) ($cy + 178)
            Draw-CenteredText $g "TEMP" $fontXs $brSilver $cx ($cy + 168)
            Draw-CenteredText $g "H" $fontXs $brRed ($cx + 98) ($cy + 178)
        }

        # Precision center hub cap shadow (C++ 3D needle sits right over this!)
        $hubR = 30
        $g.FillEllipse((New-Object System.Drawing.SolidBrush((C 255 12 15 20))), $cx - $hubR, $cy - $hubR, $hubR * 2, $hubR * 2)
        $g.DrawEllipse((New-Object System.Drawing.Pen((C 230 175 186 202), 3)), $cx - $hubR, $cy - $hubR, $hubR * 2, $hubR * 2)
    }

    # Left Tachometer (U = 0.235) & Right Speedometer (U = 0.765)
    Draw-Dial ([float]($W * 0.235)) ([float]($H * 0.50)) 336 $true
    Draw-Dial ([float]($W * 0.765)) ([float]($H * 0.50)) 336 $false

    # Center High-Contrast OLED Multi-Information Display (MID)
    $mx = 824; $my = 96; $mw = 400; $mh = 576
    Fill-RoundedRect $g (New-Object System.Drawing.SolidBrush((C 255 10 15 24))) $mx $my $mw $mh 22
    Draw-RoundedRect $g (New-Object System.Drawing.Pen((C 170 72 155 215), 3)) $mx $my $mw $mh 22

    # Top status bar in MID
    Draw-CenteredText $g "SONGS FLEET  |  68 F" $fontXs $brSilver ($mx + $mw * 0.5) ($my + 36)
    $g.DrawLine((New-Object System.Drawing.Pen((C 90 95 130 165), 2)), $mx + 26, $my + 62, $mx + $mw - 26, $my + 62)

    # Stylized top-down lane-assist vehicle silhouette graphic in upper MID
    $carCx = $mx + $mw * 0.5
    $lanePen = New-Object System.Drawing.Pen((C 180 65 198 255), 4)
    $g.DrawLine($lanePen, $carCx - 85, $my + 90, $carCx - 125, $my + 295)
    $g.DrawLine($lanePen, $carCx + 85, $my + 90, $carCx + 125, $my + 295)
    Fill-RoundedRect $g (New-Object System.Drawing.SolidBrush((C 255 168 182 204))) ($carCx - 38) ($my + 135) 76 138 18
    Fill-RoundedRect $g (New-Object System.Drawing.SolidBrush((C 255 22 36 56))) ($carCx - 29) ($my + 162) 58 34 6
    Fill-RoundedRect $g (New-Object System.Drawing.SolidBrush((C 255 22 36 56))) ($carCx - 27) ($my + 220) 54 24 5
    # Green radar arc ahead of car
    $g.DrawArc((New-Object System.Drawing.Pen((C 200 62 232 140), 4)), $carCx - 46, $my + 92, 92, 40, 200, 140)

    # Drive mode & Gear pill
    $fontGear = New-Object System.Drawing.Font("Bahnschrift", 40, [System.Drawing.FontStyle]::Bold)
    Fill-RoundedRect $g (New-Object System.Drawing.SolidBrush((C 255 18 42 68))) ($carCx - 156) ($my + 322) 312 86 14
    Draw-RoundedRect $g (New-Object System.Drawing.Pen((C 190 85 195 255), 2.5)) ($carCx - 156) ($my + 322) 312 86 14
    Draw-CenteredText $g "DRIVE   D" $fontGear $brCyan $carCx ($my + 367)

    # Odometer & Trip Telemetry
    $g.DrawLine((New-Object System.Drawing.Pen((C 90 95 130 165), 2)), $mx + 26, $my + 436, $mx + $mw - 26, $my + 436)
    Draw-CenteredText $g "RANGE  318 MI" $fontOledS $brWhite $carCx ($my + 474)
    Draw-CenteredText $g "ODO  042,819 MI" $fontSm $brSilver $carCx ($my + 514)

    # Telltale indicator icons across bottom of MID
    Draw-CenteredText $g "LIGHTS" $fontXs $brGreen ($mx + 82) ($my + 552)
    Draw-CenteredText $g "CRUISE" $fontXs $brCyan ($mx + 200) ($my + 552)
    Draw-CenteredText $g "TPMS OK" $fontXs $brGreen ($mx + 318) ($my + 552)

    $bmp.Save((Join-Path $outDir "auto_gauge_cluster_2k.png"), [System.Drawing.Imaging.ImageFormat]::Png)
    $g.Dispose(); $bmp.Dispose()
    Write-Host "  [OK] auto_gauge_cluster_2k.png (2048x768)"
}

# ============================================================================
# 2. 2K CARPLAY / SAN ONOFRE COASTAL GPS INFOTAINMENT DISPLAY (2048 x 1152)
# ============================================================================
function Gen-Infotainment {
    $W = 2048; $H = 1152
    $c = New-Canvas $W $H; $bmp = $c.Bmp; $g = $c.G

    $g.Clear((C 255 12 16 24))

    $fTitle = New-Object System.Drawing.Font("Bahnschrift", 38, [System.Drawing.FontStyle]::Bold)
    $fMed   = New-Object System.Drawing.Font("Bahnschrift", 28, [System.Drawing.FontStyle]::Bold)
    $fSm    = New-Object System.Drawing.Font("Bahnschrift", 22, [System.Drawing.FontStyle]::Regular)
    $fXs    = New-Object System.Drawing.Font("Bahnschrift", 18, [System.Drawing.FontStyle]::Bold)
    $fHuge  = New-Object System.Drawing.Font("Bahnschrift", 52, [System.Drawing.FontStyle]::Bold)

    $brW = New-Object System.Drawing.SolidBrush((C 255 242 246 252))
    $brG = New-Object System.Drawing.SolidBrush((C 255 148 164 186))
    $brC = New-Object System.Drawing.SolidBrush((C 255 68 205 255))
    $brA = New-Object System.Drawing.SolidBrush((C 255 255 178 46))
    $brGrn = New-Object System.Drawing.SolidBrush((C 255 62 228 134))

    # Left vertical CarPlay quick-dock (0..176)
    $g.FillRectangle((New-Object System.Drawing.SolidBrush((C 255 16 22 32))), 0, 0, 176, $H)
    $g.DrawLine((New-Object System.Drawing.Pen((C 120 55 72 98), 2)), 176, 0, 176, $H)
    Draw-CenteredText $g "2:45" $fTitle $brW 88 74
    Draw-CenteredText $g "5G" $fXs $brC 88 122

    $dockSpecs = @(
        @{ y = 215; lbl = "NAV";   col = (C 255 34 150 235) },
        @{ y = 395; lbl = "MEDIA"; col = (C 255 215 58 88) },
        @{ y = 575; lbl = "PHONE"; col = (C 255 46 188 102) },
        @{ y = 755; lbl = "PLANT"; col = (C 255 225 146 32) },
        @{ y = 935; lbl = "CAR";   col = (C 255 74 88 112) }
    )
    foreach ($d in $dockSpecs) {
        Fill-RoundedRect $g (New-Object System.Drawing.SolidBrush($d.col)) 34 ($d.y - 54) 108 108 24
        Draw-CenteredText $g $d.lbl $fXs $brW 88 $d.y
    }

    # Main GPS Navigation Map Card (196..1350, 24..986)
    $mx = 200; $my = 26; $mw = 1140; $mh = 954
    Fill-RoundedRect $g (New-Object System.Drawing.SolidBrush((C 255 22 30 42))) $mx $my $mw $mh 28
    $g.SetClip((New-Object System.Drawing.Rectangle($mx, $my, $mw, $mh)))

    # Pacific Ocean southwest coast polygon (authentic San Onofre coastal map!)
    [System.Drawing.Point[]]$oceanPts = @(
        (Pt $mx ($my + 360)),
        (Pt ($mx + 220) ($my + 520)),
        (Pt ($mx + 480) ($my + 700)),
        (Pt ($mx + 760) ($my + 860)),
        (Pt ($mx + 920) ($my + $mh)),
        (Pt $mx ($my + $mh))
    )
    $g.FillPolygon((New-Object System.Drawing.SolidBrush((C 255 15 44 74))), $oceanPts)
    # Sandy coastal beach strip along shoreline
    $beachPen = New-Object System.Drawing.Pen((C 180 86 92 84), 22)
    [System.Drawing.Point[]]$shorePts = $oceanPts[0..4]
    $g.DrawLines($beachPen, $shorePts)

    # Topographic hillside contour lines inland (NE)
    $topoPen = New-Object System.Drawing.Pen((C 55 82 112 132), 2)
    for ($k = 0; $k -lt 6; $k++) {
        $off = $k * 75
        $g.DrawBezier($topoPen, $mx + 260 + $off, $my - 20, $mx + 480 + $off, $my + 190, $mx + 780 + $off, $my + 260, $mx + $mw + 40, $my + 460 + $off * 0.5)
    }

    # SONGS Twin Containment Domes footprints on map!
    $domeBr = New-Object System.Drawing.SolidBrush((C 255 48 62 82))
    $domePen = New-Object System.Drawing.Pen((C 200 110 142 178), 3)
    $g.FillEllipse($domeBr, $mx + 390, $my + 480, 96, 96); $g.DrawEllipse($domePen, $mx + 390, $my + 480, 96, 96)
    $g.FillEllipse($domeBr, $mx + 515, $my + 565, 96, 96); $g.DrawEllipse($domePen, $mx + 515, $my + 565, 96, 96)
    Draw-CenteredText $g "UNIT 2" $fXs $brG ($mx + 438) ($my + 528)
    Draw-CenteredText $g "UNIT 3" $fXs $brG ($mx + 563) ($my + 613)
    Draw-CenteredText $g "PACIFIC OCEAN" $fMed (New-Object System.Drawing.SolidBrush((C 150 96 168 228))) ($mx + 260) ($my + 840)

    # I-5 San Diego Freeway & Old Pacific Hwy
    $i5PenOut = New-Object System.Drawing.Pen((C 255 72 86 108), 24)
    $i5PenIn  = New-Object System.Drawing.Pen((C 255 186 138 56), 14)
    $g.DrawLine($i5PenOut, $mx + 80, $my + 120, $mx + $mw - 20, $my + 780)
    $g.DrawLine($i5PenIn,  $mx + 80, $my + 120, $mx + $mw - 20, $my + 780)
    # Plant Access Road Loop
    $roadPen = New-Object System.Drawing.Pen((C 255 76 92 114), 14)
    $g.DrawLine($roadPen, $mx + 470, $my + 360, $mx + 330, $my + 560)
    $g.DrawLine($roadPen, $mx + 330, $my + 560, $mx + 690, $my + 760)
    $g.DrawLine($roadPen, $mx + 690, $my + 760, $mx + 820, $my + 580)

    # Glowing Active Cyan GPS Navigation Route + Navigation Arrow!
    $routeGlow = New-Object System.Drawing.Pen((C 110 38 202 255), 24)
    $routeCore = New-Object System.Drawing.Pen((C 255 64 218 255), 11)
    [System.Drawing.Point[]]$routePts = @(
        (Pt ($mx + 560) ($my + 710)),
        (Pt ($mx + 685) ($my + 756)),
        (Pt ($mx + 818) ($my + 575)),
        (Pt ($mx + 470) ($my + 360)),
        (Pt ($mx + 140) ($my + 158))
    )
    $g.DrawLines($routeGlow, $routePts)
    $g.DrawLines($routeCore, $routePts)

    # Current Vehicle Position Chevron on Route
    [System.Drawing.Point[]]$chev = @(
        (Pt ($mx + 560) ($my + 668)),
        (Pt ($mx + 594) ($my + 734)),
        (Pt ($mx + 560) ($my + 716)),
        (Pt ($mx + 526) ($my + 734))
    )
    $g.FillPolygon($brW, $chev)
    $g.DrawPolygon((New-Object System.Drawing.Pen((C 255 24 148 232), 4)), $chev)

    # Top-left Turn-by-Turn Banner inside map
    Fill-RoundedRect $g (New-Object System.Drawing.SolidBrush((C 238 14 24 38))) ($mx + 26) ($my + 26) 690 132 20
    Draw-RoundedRect $g (New-Object System.Drawing.Pen((C 180 62 195 255), 2)) ($mx + 26) ($my + 26) 690 132 20
    Draw-CenteredText $g "0.4 mi" $fHuge $brC ($mx + 140) ($my + 92)
    $g.DrawLine((New-Object System.Drawing.Pen((C 100 72 125 165), 2)), $mx + 258, $my + 44, $mx + 258, $my + 140)
    Draw-CenteredText $g "San Onofre Access Rd" $fMed $brW ($mx + 482) ($my + 70)
    Draw-CenteredText $g "Toward I-5 North / Security Gate" $fSm $brG ($mx + 482) ($my + 118)

    # Map Highway Shield Badge
    Fill-RoundedRect $g (New-Object System.Drawing.SolidBrush((C 255 22 86 168))) ($mx + 860) ($my + 520) 86 64 12
    Draw-CenteredText $g "I-5" $fMed $brW ($mx + 903) ($my + 552)

    $g.ResetClip()
    Draw-RoundedRect $g (New-Object System.Drawing.Pen((C 130 72 95 128), 3)) $mx $my $mw $mh 28

    # Right Split-Screen Panel (1368..2020)
    $rx = 1368; $rw = 652
    # Card 1: Audio / Radio Widget
    Fill-RoundedRect $g (New-Object System.Drawing.SolidBrush((C 255 20 27 40))) $rx 26 $rw 458 28
    Draw-RoundedRect $g (New-Object System.Drawing.Pen((C 110 72 95 128), 2)) $rx 26 $rw 458 28
    # Album art gradient tile
    $albBr = [System.Drawing.Drawing2D.LinearGradientBrush]::new(
        (Pt ($rx + 32) 62),
        (Pt ($rx + 202) 232),
        (C 255 32 145 225), (C 255 178 48 118)
    )
    Fill-RoundedRect $g $albBr ($rx + 32) 62 170 170 22
    Draw-CenteredText $g "FM" $fHuge $brW ($rx + 117) 147
    Draw-CenteredText $g "SONGS COAST 104.7" $fMed $brW ($rx + 422) 108
    Draw-CenteredText $g "San Onofre Shift Mix" $fSm $brG ($rx + 422) 156
    Draw-CenteredText $g "HD RADIO  •  STEREO" $fXs $brC ($rx + 422) 202
    # Progress bar & Transport buttons
    Fill-RoundedRect $g (New-Object System.Drawing.SolidBrush((C 255 44 56 76))) ($rx + 36) 278 ($rw - 72) 12 6
    Fill-RoundedRect $g $brC ($rx + 36) 278 360 12 6
    Draw-CenteredText $g "|<        ||        >|" $fHuge $brW ($rx + $rw * 0.5) 382

    # Card 2: Vehicle Telemetry / Plant Fleet Status
    Fill-RoundedRect $g (New-Object System.Drawing.SolidBrush((C 255 20 27 40))) $rx 512 $rw 468 28
    Draw-RoundedRect $g (New-Object System.Drawing.Pen((C 110 72 95 128), 2)) $rx 512 $rw 468 28
    Draw-CenteredText $g "VEHICLE STATUS" $fMed $brC ($rx + $rw * 0.5) 564
    $g.DrawLine((New-Object System.Drawing.Pen((C 80 86 112 144), 2)), $rx + 34, 602, $rx + $rw - 34, 602)
    Draw-CenteredText $g "TIRE PRESSURES:  35  35  35  35 PSI" $fSm $brGrn ($rx + $rw * 0.5) 666
    Draw-CenteredText $g "AVG ECONOMY:  31.4 MPG   •   ECO ON" $fSm $brW ($rx + $rw * 0.5) 736
    Draw-CenteredText $g "OUTSIDE:  68 F  •  COASTAL BREEZE" $fSm $brG ($rx + $rw * 0.5) 806
    Fill-RoundedRect $g (New-Object System.Drawing.SolidBrush((C 255 24 62 46))) ($rx + 48) 862 ($rw - 96) 80 16
    Draw-CenteredText $g "FLEET UNIT READY  •  ALL SYSTEMS NOMINAL" $fXs $brGrn ($rx + $rw * 0.5) 902

    # Bottom Persistent Dual-Zone Climate Control Bar (176..2048, 1008..1152)
    $g.FillRectangle((New-Object System.Drawing.SolidBrush((C 255 14 18 28))), 176, 1008, $W - 176, 144)
    $g.DrawLine((New-Object System.Drawing.Pen((C 130 62 82 112), 2)), 176, 1008, $W, 1008)
    Draw-CenteredText $g "68 F" $fHuge $brC 330 1082
    Draw-CenteredText $g "AUTO" $fMed $brW 620 1082
    Draw-CenteredText $g "A/C" $fMed $brC 840 1082
    Draw-CenteredText $g "FAN  |||.." $fMed $brW 1120 1082
    Draw-CenteredText $g "SYNC" $fMed $brG 1420 1082
    Draw-CenteredText $g "DEFROST" $fMed $brA 1660 1082
    Draw-CenteredText $g "70 F" $fHuge $brA 1910 1082

    $bmp.Save((Join-Path $outDir "auto_infotainment_2k.png"), [System.Drawing.Imaging.ImageFormat]::Png)
    $g.Dispose(); $bmp.Dispose()
    Write-Host "  [OK] auto_infotainment_2k.png (2048x1152)"
}

# ============================================================================
# 3. BACKLIT DUAL-ZONE HVAC & CENTER SWITCH PANEL (1024 x 384)
# ============================================================================
function Gen-HvacPanel {
    $W = 1024; $H = 384
    $c = New-Canvas $W $H; $bmp = $c.Bmp; $g = $c.G
    $g.Clear((C 255 14 16 20))

    $fBig = New-Object System.Drawing.Font("Bahnschrift", 44, [System.Drawing.FontStyle]::Bold)
    $fSm  = New-Object System.Drawing.Font("Bahnschrift", 22, [System.Drawing.FontStyle]::Bold)
    $brW  = New-Object System.Drawing.SolidBrush((C 255 236 242 250))
    $brC  = New-Object System.Drawing.SolidBrush((C 255 72 208 255))
    $brA  = New-Object System.Drawing.SolidBrush((C 255 255 174 44))
    $brR  = New-Object System.Drawing.SolidBrush((C 255 245 48 42))

    # Top row: backlit tactile buttons with crisp divider seams
    $btns = @("FRONT", "REAR", "A/C", "HAZARD", "AUTO", "SYNC", "RECIRC")
    $bw = $W / $btns.Count
    for ($i = 0; $i -lt $btns.Count; $i++) {
        $bx = $i * $bw + 8
        $isHaz = ($btns[$i] -eq "HAZARD")
        $fill = if ($isHaz) { (C 255 58 14 16) } else { (C 255 22 26 34) }
        $edge = if ($isHaz) { (C 255 245 56 48) } else { (C 180 76 90 112) }
        Fill-RoundedRect $g (New-Object System.Drawing.SolidBrush($fill)) $bx 22 ($bw - 16) 118 14
        Draw-RoundedRect $g (New-Object System.Drawing.Pen($edge, 2.5)) $bx 22 ($bw - 16) 118 14
        if ($isHaz) {
            # Crisp red hazard triangle
            $cx = $bx + ($bw - 16) * 0.5
            [System.Drawing.Point[]]$tri = @(
                (Pt $cx 44),
                (Pt ($cx + 34) 114),
                (Pt ($cx - 34) 114)
            )
            $g.DrawPolygon((New-Object System.Drawing.Pen((C 255 255 62 52), 5)), $tri)
        } else {
            $br = if ($btns[$i] -in @("A/C", "AUTO")) { $brC } else { $brW }
            Draw-CenteredText $g $btns[$i] $fSm $br ($bx + ($bw - 16) * 0.5) 78
            # Small amber/cyan active LED bar under button label
            if ($btns[$i] -in @("A/C", "AUTO")) {
                $g.FillRectangle($brC, $bx + 34, 114, $bw - 84, 7)
            }
        }
    }

    # Lower row: Dual-zone digital temp OLED readouts & fan bars (flanked by 3D rotary knobs!)
    Fill-RoundedRect $g (New-Object System.Drawing.SolidBrush((C 255 8 12 18))) 46 178 240 164 16
    Draw-RoundedRect $g (New-Object System.Drawing.Pen((C 140 72 185 245), 2)) 46 178 240 164 16
    Draw-CenteredText $g "68 F" $fBig $brC 166 254

    Fill-RoundedRect $g (New-Object System.Drawing.SolidBrush((C 255 8 12 18))) 340 178 344 164 16
    Draw-RoundedRect $g (New-Object System.Drawing.Pen((C 120 90 108 134), 2)) 340 178 344 164 16
    Draw-CenteredText $g "CLIMATE  AUTO" $fSm $brW 512 224
    for ($b = 0; $b -lt 7; $b++) {
        $brBar = if ($b -lt 4) { $brC } else { (New-Object System.Drawing.SolidBrush((C 255 38 48 62))) }
        $g.FillRectangle($brBar, 386 + $b * 38, 272, 26, 38)
    }

    Fill-RoundedRect $g (New-Object System.Drawing.SolidBrush((C 255 8 12 18))) 738 178 240 164 16
    Draw-RoundedRect $g (New-Object System.Drawing.Pen((C 140 245 162 48), 2)) 738 178 240 164 16
    Draw-CenteredText $g "70 F" $fBig $brA 858 254

    $bmp.Save((Join-Path $outDir "auto_hvac_panel_2k.png"), [System.Drawing.Imaging.ImageFormat]::Png)
    $g.Dispose(); $bmp.Dispose()
    Write-Host "  [OK] auto_hvac_panel_2k.png (1024x384)"
}

# ============================================================================
# 4. ILLUMINATED PRNDL SHIFTER GATE BEZEL (512 x 1024)
# ============================================================================
function Gen-PrndlGate {
    $W = 512; $H = 1024
    $c = New-Canvas $W $H; $bmp = $c.Bmp; $g = $c.G
    $g.Clear((C 255 12 14 18))

    # Brushed metallic frame border
    Draw-RoundedRect $g (New-Object System.Drawing.Pen((C 220 156 168 184), 10)) 22 22 ($W - 44) ($H - 44) 36

    $fG = New-Object System.Drawing.Font("Bahnschrift", 68, [System.Drawing.FontStyle]::Bold)
    $brDim = New-Object System.Drawing.SolidBrush((C 255 180 192 208))
    $brAct = New-Object System.Drawing.SolidBrush((C 255 255 166 36))
    $brRed = New-Object System.Drawing.SolidBrush((C 255 245 64 52))

    # Dark center shifter slot + illuminated letters on driver side
    Fill-RoundedRect $g (New-Object System.Drawing.SolidBrush((C 255 5 6 8))) 260 110 168 804 28
    Draw-RoundedRect $g (New-Object System.Drawing.Pen((C 180 120 132 148), 4)) 260 110 168 804 28

    $gears = @("P", "R", "N", "D", "S")
    for ($i = 0; $i -lt $gears.Count; $i++) {
        $gy = 175 + $i * 168
        $br = if ($gears[$i] -eq "D") { $brAct } elseif ($gears[$i] -eq "P") { $brRed } else { $brDim }
        if ($gears[$i] -eq "D") {
            Fill-RoundedRect $g (New-Object System.Drawing.SolidBrush((C 255 54 34 10))) 66 ($gy - 54) 144 108 18
            Draw-RoundedRect $g (New-Object System.Drawing.Pen((C 235 255 166 36), 3)) 66 ($gy - 54) 144 108 18
        }
        Draw-CenteredText $g $gears[$i] $fG $br 138 $gy
    }

    $bmp.Save((Join-Path $outDir "auto_prndl_gate_2k.png"), [System.Drawing.Imaging.ImageFormat]::Png)
    $g.Dispose(); $bmp.Dispose()
    Write-Host "  [OK] auto_prndl_gate_2k.png (512x1024)"
}

# ============================================================================
# 5. INDUSTRIAL ELECTRIC UTILITY CART DIGITAL LCD DASH (1024 x 512)
# ============================================================================
function Gen-CartDash {
    $W = 1024; $H = 512
    $c = New-Canvas $W $H; $bmp = $c.Bmp; $g = $c.G
    $g.Clear((C 255 10 15 20))

    Draw-RoundedRect $g (New-Object System.Drawing.Pen((C 220 96 124 148), 8)) 16 16 ($W - 32) ($H - 32) 24

    $fHuge = New-Object System.Drawing.Font("Bahnschrift", 96, [System.Drawing.FontStyle]::Bold)
    $fMed  = New-Object System.Drawing.Font("Bahnschrift", 34, [System.Drawing.FontStyle]::Bold)
    $fSm   = New-Object System.Drawing.Font("Bahnschrift", 24, [System.Drawing.FontStyle]::Bold)
    $brW   = New-Object System.Drawing.SolidBrush((C 255 236 244 252))
    $brC   = New-Object System.Drawing.SolidBrush((C 255 72 214 255))
    $brG   = New-Object System.Drawing.SolidBrush((C 255 62 232 128))
    $brA   = New-Object System.Drawing.SolidBrush((C 255 255 186 42))

    Draw-CenteredText $g "SAN ONOFRE PLANT FLEET  •  48V EV" $fSm $brC ($W * 0.5) 58
    $g.DrawLine((New-Object System.Drawing.Pen((C 120 72 162 212), 2)), 44, 92, $W - 44, 92)

    # Battery State of Charge segmented bar (left)
    Draw-CenteredText $g "BATTERY  88%" $fMed $brG 240 152
    Draw-RoundedRect $g (New-Object System.Drawing.Pen((C 220 180 198 214), 5)) 68 196 344 126 14
    for ($i = 0; $i -lt 8; $i++) {
        $br = if ($i -lt 7) { $brG } else { (New-Object System.Drawing.SolidBrush((C 255 34 46 56))) }
        $g.FillRectangle($br, 86 + $i * 39, 214, 30, 90)
    }
    Draw-CenteredText $g "48.6V DC   •   REGEN OK" $fSm $brW 240 374

    # Speed & Mode readout (right)
    Fill-RoundedRect $g (New-Object System.Drawing.SolidBrush((C 255 14 24 34))) 468 122 504 294 18
    Draw-RoundedRect $g (New-Object System.Drawing.Pen((C 160 72 190 245), 3)) 468 122 504 294 18
    Draw-CenteredText $g "EV READY" $fMed $brG 720 176
    Draw-CenteredText $g "FWD" $fHuge $brC 720 286
    Draw-CenteredText $g "MAX 28 MPH   •   TURTLE OFF" $fSm $brA 720 376

    Draw-CenteredText $g "UNIT 2 / 3 SITE OPS   •   BEACON READY   •   BRAKE RELEASED" $fSm $brW ($W * 0.5) 458

    $bmp.Save((Join-Path $outDir "auto_cart_dash_2k.png"), [System.Drawing.Imaging.ImageFormat]::Png)
    $g.Dispose(); $bmp.Dispose()
    Write-Host "  [OK] auto_cart_dash_2k.png (1024x512)"
}

Write-Host "Generating 2K vector automotive backlit displays -> $outDir"
Gen-GaugeCluster
Gen-Infotainment
Gen-HvacPanel
Gen-PrndlGate
Gen-CartDash
Write-Host "All 5 automotive display textures ready!"
