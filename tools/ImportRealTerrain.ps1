[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [ValidatePattern('^\s*[+-]?\d+(?:\.\d+)?\s*,\s*[+-]?\d+(?:\.\d+)?\s*$')]
    [string] $Coordinates,

    [Parameter(Mandatory = $true)]
    [ValidatePattern('^[a-z0-9_-]{1,48}\z', Options = 'None')]
    [string] $Name,

    [ValidateRange(100, 2000)]
    [int] $WidthMeters = 200,

    [ValidateRange(-100, 4000)]
    [double] $MissingElevationMeters
)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
Add-Type -AssemblyName System.Net.Http

$culture = [Globalization.CultureInfo]::InvariantCulture
$latitude, $longitude = $Coordinates.Split(',') | ForEach-Object { [double]::Parse($_, $culture) }
if ($latitude -lt 20 -or $latitude -gt 46 -or $longitude -lt 122 -or $longitude -gt 154) {
    throw '日本国内の緯度・経度をこの順番で入力してください。'
}
$fillMissing = $PSBoundParameters.ContainsKey('MissingElevationMeters')
$variantDirectory = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../asset/maps/rural-town/variants'))
$mapPath = Join-Path $variantDirectory "map-$Name.txt"
$creditsPath = Join-Path $variantDirectory "map-$Name.credits.md"
if ([IO.File]::Exists($mapPath) -or [IO.File]::Exists($creditsPath)) {
    throw "'$Name' は使用済みです。別のマップ名を入力してください。"
}

# Match MeshField::worldGrid: X grows east, Z grows north, and rows run south.
$gridSize = 101
$gameWidth = 200.0
$maximumHeight = 30.0
$tileSize = 256
$earthCircumference = 2 * [Math]::PI * 6378137.0
$latitudeRadians = $latitude * [Math]::PI / 180.0
$centerX = ($longitude + 180.0) / 360.0
$centerY = (1.0 - [Math]::Log([Math]::Tan($latitudeRadians) + 1.0 / [Math]::Cos($latitudeRadians)) / [Math]::PI) / 2.0
$worldWidth = $WidthMeters / ($earthCircumference * [Math]::Cos($latitudeRadians))
$layers = @(
    @{ Id = 'DEM1A'; Folder = 'dem1a_png'; Zoom = 17 },
    @{ Id = 'DEM5A'; Folder = 'dem5a_png'; Zoom = 15 },
    @{ Id = 'DEM5B'; Folder = 'dem5b_png'; Zoom = 15 },
    @{ Id = 'DEM5C'; Folder = 'dem5c_png'; Zoom = 15 },
    @{ Id = 'DEM10B'; Folder = 'dem_png'; Zoom = 14 }
)
# A vertex samples every WidthMeters/100 metres. Skip 1 m imagery for wide crops.
if ($WidthMeters -gt 400) { $layers = $layers[1..4] }

$http = [Net.Http.HttpClient]::new()
$http.Timeout = [TimeSpan]::FromSeconds(15)
$tileCache = @{}
$usedLayers = [Collections.Generic.HashSet[string]]::new()

function Read-ElevationPixel($Layer, [int] $X, [int] $Y) {
    $tileX = [int][Math]::Floor($X / $tileSize)
    $tileY = [int][Math]::Floor($Y / $tileSize)
    $key = "$($Layer.Folder)/$($Layer.Zoom)/$tileX/$tileY"
    if (!$tileCache.ContainsKey($key)) {
        $response = $http.GetAsync("https://cyberjapandata.gsi.go.jp/xyz/$key.png").GetAwaiter().GetResult()
        try {
            if ($response.StatusCode -eq [Net.HttpStatusCode]::NotFound) {
                $tileCache[$key] = $null
            } else {
                $null = $response.EnsureSuccessStatusCode()
                $stream = $response.Content.ReadAsStreamAsync().GetAwaiter().GetResult()
                try {
                    $bitmap = [Drawing.Bitmap]::new($stream)
                    try {
                        if ($bitmap.Width -ne $tileSize -or $bitmap.Height -ne $tileSize) {
                            throw "標高タイルのサイズが不正です。 $key"
                        }
                        $bounds = [Drawing.Rectangle]::new(0, 0, $tileSize, $tileSize)
                        $tileCache[$key] = $bitmap.Clone($bounds, $bitmap.PixelFormat)
                    } finally { $bitmap.Dispose() }
                } finally { $stream.Dispose() }
            }
        } finally { $response.Dispose() }
    }

    $tile = $tileCache[$key]
    if ($null -eq $tile) { return [double]::NaN }
    $pixel = $tile.GetPixel(($X % $tileSize), ($Y % $tileSize))
    $encoded = $pixel.R * 65536 + $pixel.G * 256 + $pixel.B
    if ($encoded -eq 8388608) { return [double]::NaN }
    if ($encoded -gt 8388608) { $encoded -= 16777216 }
    return $encoded * 0.01
}

function Get-Elevation([double] $MapX, [double] $MapY) {
    foreach ($layer in $layers) {
        # GSI stores elevations at pixel centers. Interpolate across tile edges too.
        $pixels = $tileSize * [Math]::Pow(2, $layer.Zoom)
        $pixelX = $MapX * $pixels - 0.5
        $pixelY = $MapY * $pixels - 0.5
        $left = [int][Math]::Floor($pixelX)
        $top = [int][Math]::Floor($pixelY)
        $u = $pixelX - $left
        $v = $pixelY - $top
        $northWest = Read-ElevationPixel $layer $left $top
        if ([double]::IsNaN($northWest)) { continue }
        $northEast = Read-ElevationPixel $layer ($left + 1) $top
        $southWest = Read-ElevationPixel $layer $left ($top + 1)
        $southEast = Read-ElevationPixel $layer ($left + 1) ($top + 1)
        if ([double]::IsNaN($northEast + $southWest + $southEast)) { continue }
        $null = $usedLayers.Add($layer.Id)
        return (1.0 - $v) * ((1.0 - $u) * $northWest + $u * $northEast) +
            $v * ((1.0 - $u) * $southWest + $u * $southEast)
    }
    return [double]::NaN
}

$elevations = [double[]]::new($gridSize * $gridSize)
$missingCount = 0
try {
    $originElevation = Get-Elevation $centerX $centerY
    if ([double]::IsNaN($originElevation)) {
        throw '中心地点の標高を取得できません。プレイヤーの開始地点を陸側に移してください。'
    }

    $maxDelta = 0.0
    for ($row = 0; $row -lt $gridSize; ++$row) {
        Write-Progress -Activity '国土地理院の標高から地形を生成' -PercentComplete ($row * 100 / $gridSize)
        $mapY = $centerY + ($row / ($gridSize - 1) - 0.5) * $worldWidth
        for ($column = 0; $column -lt $gridSize; ++$column) {
            $mapX = $centerX + ($column / ($gridSize - 1) - 0.5) * $worldWidth
            $elevation = Get-Elevation $mapX $mapY
            if ([double]::IsNaN($elevation)) {
                if (!$fillMissing) {
                    throw '範囲内に標高データの欠損があります。範囲を狭めるか、海などの欠損を埋める高さを -MissingElevationMeters で指定してください。'
                }
                $elevation = $MissingElevationMeters
                ++$missingCount
            }
            $delta = $elevation - $originElevation
            $elevations[$row * $gridSize + $column] = $delta
            $maxDelta = [Math]::Max($maxDelta, [Math]::Abs($delta))
        }
    }
} finally {
    Write-Progress -Activity '国土地理院の標高から地形を生成' -Completed
    foreach ($bitmap in $tileCache.Values) { if ($null -ne $bitmap) { $bitmap.Dispose() } }
    $http.Dispose()
}

# Use the horizontal scale for elevations unless the layout's height limit requires compression.
$scale = $gameWidth / $WidthMeters
$heightScale = $scale
if ($maxDelta * $heightScale -gt $maximumHeight) {
    $heightScale = $maximumHeight / $maxDelta
    Write-Warning '既存の地形の高さ制限に合わせて起伏を圧縮しました。'
}

$lines = [Collections.Generic.List[string]]::new()
# SceneLayout 16 lets us disable the stock station road in the new map.
$lines.Add("SceneLayout 16 2 $gridSize")
$lines.Add('0 0 0 0 0 0 0 1 1 1 "" 0 0 0 0 1')
$companionHeight = ($elevations[50 * $gridSize + 51] * $heightScale).ToString('0.######', $culture)
$lines.Add('7 2 {0} 0 0 0 0 1 1 1 "" 0 0 0 "" 0 "" 0 "" 0 "" 0 0 1' -f $companionHeight)
for ($row = 0; $row -lt $gridSize; ++$row) {
    $values = for ($column = 0; $column -lt $gridSize; ++$column) {
        ($elevations[$row * $gridSize + $column] * $heightScale).ToString('0.######', $culture)
    }
    $lines.Add($values -join ' ')
}
$lines.AddRange([string[]]@('0', 'Water 5 0 0.72 1 0.4 1 1 0 0 0', 'TerrainPaint 512',
    '262144 0 0', 'AmbientZones 0', 'Vegetation 0', 'Roads 0 0'))

$layerNames = ($usedLayers | Sort-Object) -join ', '
$seaLevel = ((0.0 - $originElevation) * $heightScale).ToString('0.###', $culture)
$credits = @"
# $Name

地理院タイル（標高タイル・基盤地図情報数値標高モデル）を加工して作成。
出典 [国土地理院](https://maps.gsi.go.jp/development/ichiran.html)

- 中心（緯度・経度） $($latitude.ToString($culture)), $($longitude.ToString($culture))
- 取り込んだ範囲 $WidthMeters m 四方
- 使用した標高モデル $layerNames
- 中心の実標高 $($originElevation.ToString('0.###', $culture)) m
- 実距離 1 m あたりのゲーム内の水平距離 $($scale.ToString('0.######', $culture))、高低差 $($heightScale.ToString('0.######', $culture))
- ゲーム内での標高 0 m の高さ $seaLevel
- 欠損を指定値で埋めた頂点数 $missingCount
"@
if ($missingCount) {
    $credits += "`n- データが欠けた頂点に設定した実標高 $($MissingElevationMeters.ToString($culture)) m`n"
}

$null = [IO.Directory]::CreateDirectory($variantDirectory)
$temporaryId = [Guid]::NewGuid().ToString('N')
$tempMap = "$mapPath.$temporaryId.tmp"
$tempCredits = "$creditsPath.$temporaryId.tmp"
$utf8 = [Text.UTF8Encoding]::new($false)
$creditsPublished = $false
try {
    [IO.File]::WriteAllLines($tempMap, $lines, $utf8)
    [IO.File]::WriteAllText($tempCredits, $credits, $utf8)
    [IO.File]::Move($tempCredits, $creditsPath)
    $creditsPublished = $true
    [IO.File]::Move($tempMap, $mapPath)
} catch {
    if ($creditsPublished) { [IO.File]::Delete($creditsPath) }
    throw
} finally {
    [IO.File]::Delete($tempMap)
    [IO.File]::Delete($tempCredits)
}

Write-Host "作成しました。 F2 → マップ管理 → マップを切り替え → $Name"
Write-Host "出典と変換情報 $creditsPath"
