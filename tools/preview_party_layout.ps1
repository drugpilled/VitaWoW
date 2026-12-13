Add-Type -AssemblyName System.Drawing
$outDir = Join-Path $PSScriptRoot 'previews'
New-Item -ItemType Directory -Path $outDir -Force | Out-Null

function New-Canvas([int]$w, [int]$h) {
    $script:bmp = [Drawing.Bitmap]::new($w * 2, $h * 2)
    $script:g = [Drawing.Graphics]::FromImage($bmp)
    $g.ScaleTransform(2, 2)
    $g.SmoothingMode = [Drawing.Drawing2D.SmoothingMode]::AntiAlias
    $g.Clear([Drawing.Color]::FromArgb(18, 23, 34))
}
function C([int]$r,[int]$g,[int]$b) { return [Drawing.Color]::FromArgb($r,$g,$b) }
function Box([int]$x,[int]$y,[int]$w,[int]$h,[Drawing.Color]$fill,[Drawing.Color]$edge) {
    $brush=[Drawing.SolidBrush]::new($fill); $pen=[Drawing.Pen]::new($edge)
    $script:g.FillRectangle($brush,$x,$y,$w,$h); $script:g.DrawRectangle($pen,$x,$y,$w,$h)
    $brush.Dispose(); $pen.Dispose()
}
function Txt([int]$x,[int]$y,[string]$s,[int]$size=8,[Drawing.Color]$color=[Drawing.Color]::White) {
    $font=[Drawing.Font]::new('Arial',$size,[Drawing.FontStyle]::Regular,[Drawing.GraphicsUnit]::Pixel)
    $brush=[Drawing.SolidBrush]::new($color)
    $script:g.DrawString($s,$font,$brush,$x,$y)
    $font.Dispose(); $brush.Dispose()
}
function Bar([int]$x,[int]$y,[int]$w,[int]$h,[double]$fraction,[Drawing.Color]$color) {
    Box $x $y $w $h (C 11 13 18) (C 65 70 79)
    $fill=[Drawing.SolidBrush]::new($color)
    $script:g.FillRectangle($fill,$x+1,$y+1,[int](($w-2)*$fraction),[Math]::Max(1,$h-2))
    $fill.Dispose()
}
function Portrait([int]$x,[int]$y,[string]$letter) {
    $brush=[Drawing.SolidBrush]::new((C 45 77 119)); $pen=[Drawing.Pen]::new((C 241 191 80),1)
    $script:g.FillEllipse($brush,$x,$y,13,13); $script:g.DrawEllipse($pen,$x,$y,13,13)
    $brush.Dispose();$pen.Dispose(); Txt ($x+3) ($y+2) $letter 7 (C 242 240 215)
}
function SmallPortrait([int]$x,[int]$y,[string]$letter) {
    $brush=[Drawing.SolidBrush]::new((C 45 77 119)); $pen=[Drawing.Pen]::new((C 241 191 80),1)
    $script:g.FillEllipse($brush,$x,$y,11,11); $script:g.DrawEllipse($pen,$x,$y,11,11)
    $brush.Dispose();$pen.Dispose(); Txt ($x+2) ($y+1) $letter 7 (C 242 240 215)
}
function Save-Canvas([string]$name) {
    $p=Join-Path $outDir $name
    $script:bmp.Save($p,[Drawing.Imaging.ImageFormat]::Png)
    $script:g.Dispose();$script:bmp.Dispose()
    Write-Output $p
}

# HUD: exact 400x240 logical canvas; party panel is x6..124, y100..163 with a pet.
New-Canvas 400 240
Box 0 0 400 240 (C 28 43 54) (C 65 77 88)
Box 0 0 129 53 (C 20 24 36) (C 180 142 62)
Portrait 3 10 'P'; Txt 22 5 'Player  L60' 10 (C 245 204 91)
Bar 22 24 98 8 0.82 (C 44 206 75);Bar 22 35 98 5 0.66 (C 39 91 221)
Box 124 0 129 53 (C 20 24 36) (C 180 142 62)
Txt 130 5 'Target  L60' 10 (C 245 204 91); Portrait 232 10 'T'
Bar 130 24 98 8 0.63 (C 44 206 75);Bar 130 35 98 5 0.44 (C 39 91 221)
Box 335 2 58 58 (C 29 61 70) (C 204 171 82); Txt 342 23 'Map' 11
Box 271 65 119 63 (C 18 25 31) (C 64 75 84);Txt 276 70 'Quest tracker' 9 (C 244 212 110)
Txt 276 88 '0/5 objectives' 8;Txt 276 102 'Collect supplies' 8
Box 6 74 118 24 (C 10 13 21) (C 181 146 68)
Txt 10 75 'Pet  L60' 8 (C 245 210 105);Bar 9 86 112 6 0.73 (C 44 206 75);Bar 9 93 112 3 0.59 (C 39 91 221)
Box 6 100 118 63 (C 11 14 22) (C 181 146 68)
Box 6 100 118 15 (C 20 25 38) (C 181 146 68)
Txt 10 102 'v Party' 8 (C 245 210 105);Txt 95 102 '1/5 >' 8 (C 245 210 105)
$names=@('Brom','Elara','Mira','Rik');$hp=@(.86,.55,.72,1.0);$power=@(.45,.78,.34,.62)
for($i=0;$i -lt 4;$i++) {
    $y=115+$i*12
    SmallPortrait 9 $y $names[$i][0]
    Txt 24 ($y-1) ($names[$i]+'  L60') 7 (C 238 236 225)
    Bar 24 ($y+7) 96 3 $hp[$i] (C 44 206 75)
    Bar 24 ($y+10) 96 2 $power[$i] (C 39 91 221)
}
Txt 128 155 'L: target   R: attack' 7 (C 198 202 210)
Box 2 187 70 48 (C 13 17 26) (C 151 124 69);Txt 14 202 'Action bar' 9
Box 328 187 70 48 (C 13 17 26) (C 151 124 69);Txt 338 202 'Action bar' 9
Box 22 165 30 30 (C 22 26 38) (C 151 124 69);Txt 29 174 'Up' 8
Txt 76 167 '2 px gap above button ring' 7 (C 244 212 110)
Save-Canvas 'hud-party-pet.png'

# Same HUD with the party folded to its header.
New-Canvas 400 240
Box 0 0 400 240 (C 28 43 54) (C 65 77 88)
Box 0 0 129 53 (C 20 24 36) (C 180 142 62);Txt 20 7 'Player frame' 10 (C 245 204 91)
Box 124 0 129 53 (C 20 24 36) (C 180 142 62);Txt 151 7 'Target frame' 10 (C 245 204 91)
Box 335 2 58 58 (C 29 61 70) (C 204 171 82);Txt 342 23 'Map' 11
Box 6 74 118 24 (C 10 13 21) (C 181 146 68);Txt 10 75 'Pet  L60' 8 (C 245 210 105)
Bar 9 86 112 6 0.73 (C 44 206 75)
Box 6 100 118 15 (C 20 25 38) (C 181 146 68);Txt 10 102 '> Party' 8 (C 245 210 105);Txt 110 102 '4' 8
Box 2 187 70 48 (C 13 17 26) (C 151 124 69);Txt 14 202 'Action bar' 9
Box 328 187 70 48 (C 13 17 26) (C 151 124 69);Txt 338 202 'Action bar' 9
Save-Canvas 'hud-party-collapsed.png'

# Social > Group uses five 20-pixel raid rows, page buttons, and the 44-pixel bottom tab bar.
New-Canvas 320 240
Box 0 0 320 240 (C 22 27 37) (C 90 80 60)
Txt 8 2 'Social' 12 (C 245 210 105)
$tabs=@('Group','Guild','Friends','Ignore','Allies')
for($i=0;$i -lt 5;$i++) {Box (2+$i*63) 22 61 18 (C 43 52 67) (C 164 136 75);Txt (8+$i*63) 26 $tabs[$i] 8}
for($i=0;$i -lt 5;$i++) {$y=44+$i*20;Box 2 $y 316 18 (C 31 38 52) (C 65 73 86);Txt 7 ($y+3) (@('Brom','Elara','Mira','Rik','Nessa')[$i]) 9;Txt 170 ($y+3) 'L60' 8 (C 245 210 105);Bar 200 ($y+8) 110 5 (.9-$i*.13) (C 44 206 75)}
Txt 8 150 'Group 1/4' 8;Box 200 146 56 20 (C 41 50 68) (C 164 136 75);Txt 210 151 '< Prev' 8
Box 260 146 56 20 (C 41 50 68) (C 164 136 75);Txt 270 151 'Next >' 8
Box 2 172 84 22 (C 41 50 68) (C 164 136 75);Txt 24 178 'Invite' 8
Box 88 172 70 22 (C 62 38 42) (C 164 136 75);Txt 108 178 'Leave' 8
Box 160 172 96 22 (C 41 50 68) (C 164 136 75);Txt 171 178 'Reset dungeons' 8
Box 0 196 320 44 (C 12 15 23) (C 147 118 59);Txt 27 211 'Fight       Map       Bags       Spells       Quests       Chat       Social       Setup' 8
Save-Canvas 'social-group.png'

# Social > Allies > Gear uses a 14-pixel equipment grid and controls above the bottom tabs.
New-Canvas 320 240
Box 0 0 320 240 (C 22 27 37) (C 90 80 60)
Txt 8 2 'Social / Allies / Gear' 12 (C 245 210 105)
for($i=0;$i -lt 5;$i++) {Box (2+$i*63) 22 61 18 (C 43 52 67) (C 164 136 75);Txt (8+$i*63) 26 $tabs[$i] 8}
$chips=@('Orders','Hire','Marks','Gear')
for($i=0;$i -lt 4;$i++) {Box (2+$i*64) 44 62 20 (C 43 52 67) (C 164 136 75);Txt (10+$i*64) 50 $chips[$i] 8}
Txt 268 50 'raid 20' 8
for($i=0;$i -lt 4;$i++) {Box (2+$i*78) 68 76 20 (C 43 52 67) (C 164 136 75);Txt (9+$i*78) 73 $names[$i] 8}
Box 2 92 80 16 (C 43 52 67) (C 164 136 75);Txt 10 96 'Inventory' 8
Txt 88 95 'Brom   L60  Warrior' 8 (C 245 210 105)
$items=@('Head','Neck','Shoulder','Shirt','Chest','Waist','Legs','Feet','Wrist','Hands','Ring','Ring','Trinket','Trinket','Back','Main','Off','Ranged','Tabard')
for($i=0;$i -lt 19;$i++) {$x=2+($i%5)*63;$y=110+[int][Math]::Floor($i/5)*14;Box $x $y 62 13 (C 31 38 52) (C 65 73 86);Txt ($x+2) ($y+2) $items[$i] 7}
Txt 4 166 'Selected: Worn Shortsword' 7 (C 245 210 105)
$acts=@('Auto-equip','Give','Take','Lock slot');$ax=@(2,78,136,194);$aw=@(74,56,56,80)
for($i=0;$i -lt 4;$i++) {Box $ax[$i] 174 $aw[$i] 20 (C 43 52 67) (C 164 136 75);Txt ($ax[$i]+4) 180 $acts[$i] 7}
Box 0 196 320 44 (C 12 15 23) (C 147 118 59);Txt 27 211 'Fight       Map       Bags       Spells       Quests       Chat       Social       Setup' 8
Save-Canvas 'companion-gear.png'

# Social > Allies > Orders, using the same compact page chips.
New-Canvas 320 240
Box 0 0 320 240 (C 22 27 37) (C 90 80 60)
Txt 8 2 'Social / Allies / Orders' 12 (C 245 210 105)
for($i=0;$i -lt 5;$i++) {Box (2+$i*63) 22 61 18 (C 43 52 67) (C 164 136 75);Txt (8+$i*63) 26 $tabs[$i] 8}
for($i=0;$i -lt 4;$i++) {Box (2+$i*64) 44 62 20 (C 43 52 67) (C 164 136 75);Txt (10+$i*64) 50 $chips[$i] 8}
Txt 268 50 'raid 20' 8
$rows=@(@('Who','All','Tank','Heal','DPS 1','DPS 2'),@('Fight','Attack','Pull','Assist','Stop'),@('Move','Come','Stay','Move','Follow'),@('Hold','Pause','Resume','Defend','Clear'))
for($r=0;$r -lt 4;$r++) {$y=68+$r*25;Txt 4 ($y+5) $rows[$r][0] 8 (C 245 210 105);$n=$rows[$r].Length-1;$w=[int](268/$n);for($i=0;$i -lt $n;$i++) {Box (50+$i*$w) $y ($w-2) 22 (C 43 52 67) (C 164 136 75);Txt (54+$i*$w) ($y+7) $rows[$r][$i+1] 7}}
Txt 6 173 'Commands apply to selected active companions.' 7 (C 184 193 207)
Box 0 196 320 44 (C 12 15 23) (C 147 118 59);Txt 27 211 'Fight       Map       Bags       Spells       Quests       Chat       Social       Setup' 8
Save-Canvas 'companion-orders.png'
