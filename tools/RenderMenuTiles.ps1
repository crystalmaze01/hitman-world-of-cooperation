# Build both 16:9 textures from the supplied artwork using the menu layout.
# The resulting PNGs are checked in. Normal builds do not need a browser.
param(
    [string] $Python = 'python',
    [string] $Browser = "${env:ProgramFiles(x86)}\Microsoft\Edge\Application\msedge.exe"
)
$ErrorActionPreference = 'Stop'
$root = Join-Path ([System.IO.Path]::GetTempPath()) ("woc-tiles-" + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $root | Out-Null
$html = Join-Path $root 'tiles.html'
& $Python -B (Join-Path $PSScriptRoot 'PreviewNativeMenu.py') $html
if ($LASTEXITCODE) { throw 'Menu preview generation failed' }
foreach ($key in 'mission','controls') {
    $out = Join-Path $root "$key.png"
    $options = @('--headless','--disable-gpu','--disable-background-networking','--no-default-browser-check',
        '--no-first-run','--disable-extensions','--hide-scrollbars','--disable-sync','--disable-component-update',
        "--user-data-dir=`"$root\$key`"",'--window-size=1024,576','--force-device-scale-factor=1',
        "--screenshot=`"$out`"", (([uri]$html).AbsoluteUri + "#$key-icon"))
    $proc = Start-Process -FilePath $Browser -ArgumentList $options -WindowStyle Hidden -PassThru -RedirectStandardError "$out.log"
    if (-not $proc.WaitForExit(30000) -or $proc.ExitCode -ne 0 -or -not (Test-Path -LiteralPath $out)) {
        throw "Failed to render $key. See $out.log"
    }
    $png = [IO.File]::ReadAllBytes($out)
    if ([BitConverter]::ToString($png, 16, 8) -ne '00-00-04-00-00-00-02-40') { throw "Unexpected size for $key" }
}
foreach ($lang in 'auto','en','ru') {
    $dir = Join-Path $PSScriptRoot "..\NativeMenu\$lang\SMF\WorldOfCooperationPause\blobs\images\woc"
    New-Item -ItemType Directory -Force -Path $dir | Out-Null
    foreach ($key in 'mission','controls') {
        Copy-Item -LiteralPath (Join-Path $root "$key.png") -Destination $dir -Force
    }
}
Write-Output "Rendered mission and controls for all languages. Temporary profile and logs in $root"
