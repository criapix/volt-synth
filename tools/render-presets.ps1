# Renders every factory preset to build\render\*.wav and opens the listening page.
# Usage:  .\tools\render-presets.ps1            (WAVs + index.html)
#         .\tools\render-presets.ps1 -Stress    (CPU cost per preset, 16 notes held)
#         .\tools\render-presets.ps1 -Drums     (every drum kit playing the same groove -> build\render-drums)
#         .\tools\render-presets.ps1 -Ritmos    (every factory rhythm: intro, A, fill, B, fill, A, final -> build\render-ritmos)
#                                               -SkipExport reuses the .ritmo.txt files already in build\render-ritmos\in
#                                               (the rhythms also play the accompaniment: SPLIT with a left-hand progression)
#         .\tools\render-presets.ps1 -Harmonizador  (mode AUTO: simple melodies, one WAV each -> build\render-harmonizer;
#                                               uses the first rhythm of build\render-ritmos\in when it exists, else a plain 4/4)
param([switch]$Stress, [switch]$Drums, [switch]$Ritmos, [switch]$Harmonizador, [switch]$SkipExport, [switch]$NoOpen)
$ErrorActionPreference = "Stop"
. "$PSScriptRoot\env.ps1"
$root = Split-Path $PSScriptRoot -Parent
cmake -S "$root\engine" -B "$root\build\engine" -G Ninja -DCMAKE_BUILD_TYPE=Release -DVOLT_TESTS=ON
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
cmake --build "$root\build\engine" --target volt_render
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
if ($Ritmos) {
  $out = "$root\build\render-ritmos"
  $in = "$out\in"
  # 1. the app's Gradle test writes one <id>.ritmo.txt per factory rhythm (bpm, kit, style) when VOLT_RITMO_EXPORT is set
  $exportTest = Get-ChildItem "$root\app\src\test" -Recurse -Filter "RitmoExportTest.kt" -ErrorAction SilentlyContinue | Select-Object -First 1
  if (-not $SkipExport -and $exportTest) {
    if (Test-Path $in) { Remove-Item "$in\*.ritmo.txt" -ErrorAction SilentlyContinue }
    New-Item -ItemType Directory -Force $in | Out-Null
    $env:VOLT_RITMO_EXPORT = $in
    Push-Location $root
    # the env var is not a Gradle input: clean the test task so it really runs
    & "$root\gradlew.bat" :app:cleanTestDebugUnitTest :app:testDebugUnitTest --tests "*RitmoExportTest*" --console=plain
    $code = $LASTEXITCODE
    Pop-Location
    Remove-Item Env:\VOLT_RITMO_EXPORT
    if ($code -ne 0) { exit $code }
  } elseif (-not $SkipExport) {
    Write-Host "RitmoExportTest.kt does not exist yet: skipping the Gradle export, using what is in $in"
  }
  New-Item -ItemType Directory -Force $in | Out-Null
  if (-not (Get-ChildItem $in -Filter "*.ritmo.txt" -ErrorAction SilentlyContinue)) {
    Write-Host "No *.ritmo.txt in $in. Run the export (RitmoExportTest with VOLT_RITMO_EXPORT) or try: volt_render --make-sample-ritmo <file>"
    exit 1
  }
  # 2. build (done above), 3. render, 4. index.html (written by volt_render next to the WAVs)
  & "$root\build\engine\volt_render.exe" --ritmos $in $out
  if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
  if (-not $NoOpen) { Start-Process "$out\index.html" }
  exit 0
}
if ($Harmonizador) {
  $out = "$root\build\render-harmonizer"
  $in = "$root\build\render-ritmos\in"
  if (Get-ChildItem $in -Filter "*.ritmo.txt" -ErrorAction SilentlyContinue) { & "$root\build\engine\volt_render.exe" --harmonizer $out $in }
  else { & "$root\build\engine\volt_render.exe" --harmonizer $out }
  if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
  if (-not $NoOpen) { Start-Process "$out\index.html" }
  exit 0
}
if ($Drums) {
  $out = "$root\build\render-drums"
  & "$root\build\engine\volt_render.exe" --drums $out
  if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
  if (-not $NoOpen) { Start-Process "$out\index.html" }
  exit 0
}
$out = "$root\build\render"
if ($Stress) { & "$root\build\engine\volt_render.exe" $out --stress; exit $LASTEXITCODE }
& "$root\build\engine\volt_render.exe" $out
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
if (-not $NoOpen) { Start-Process "$out\index.html" }
