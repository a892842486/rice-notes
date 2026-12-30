# splits main.cpp / panel.h / tools.h by moving whole line ranges into new headers (same compile order)
$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot
$plan = [ordered]@{
  'main.cpp' = @(
    @('storage.h', 80, 308, '// ---------- saving'),
    @('text.h', 348, 464, '// ---------- lists'),
    @('toolbar.h', 464, 578, '// icons shared'),
    @('draw.h', 578, 954, '// inside BeginDraw'),
    @('picture.h', 956, 1002, '// keep a copy'),
    @('hotkeys.h', 1002, 1068, '// ---------- system settings'),
    @('snap.h', 1070, 1169, '// ---------- snapping'),
    @('notewin.h', 1169, 1298, '// ---------- windows'),
    @('edit.h', 1301, 1526, '// a springy move'),
    @('noteproc.h', 1526, 2008, 'static LRESULT CALLBACK WndProc'),
    @('tray.h', 2025, 2290, '// ---------- first run'))
  'panel.h' = @(
    @('panel_layout.h', 115, 336, 'static std::wstring PanelFile'),
    @('panel_paint.h', 336, 909, '// one line of text'),
    @('panel_input.h', 909, 1342, 'static D2D1_POINT_2F PanelPoint'),
    @('panel_proc.h', 1342, 0, 'static LRESULT CALLBACK PanelProc'))
  'tools.h' = @(
    @('tools_draw.h', 137, 548, '// chip animation'),
    @('tools_actions.h', 548, 837, 'static void SavePresets'),
    @('tools_proc.h', 837, 0, 'static LRESULT CALLBACK ToolProc'))
}
# check everything first, so nothing is half done
foreach ($file in $plan.Keys) {
  $lines = [IO.File]::ReadAllLines("$PSScriptRoot\$file")
  foreach ($p in $plan[$file]) {
    if (Test-Path $p[0]) { throw "$($p[0]) already exists - already split?" }
    if (-not $lines[$p[1] - 1].StartsWith($p[3])) { throw "$file line $($p[1]) has changed, nothing was touched" }
  }
}
New-Item -ItemType Directory -Force before_split | Out-Null
foreach ($file in $plan.Keys) {
  Copy-Item $file before_split\
  $path = "$PSScriptRoot\$file"
  $head = [IO.File]::ReadAllBytes($path)
  $enc = New-Object Text.UTF8Encoding ($head[0] -eq 0xEF)
  $lines = [IO.File]::ReadAllLines($path)
  $keep = New-Object Collections.Generic.List[string]
  $next = 0
  foreach ($p in $plan[$file]) {
    $from = $p[1] - 1
    $to = if ($p[2]) { $p[2] - 1 } else { $lines.Count }
    for ($i = $next; $i -lt $from; $i++) { $keep.Add($lines[$i]) }
    [IO.File]::WriteAllLines("$PSScriptRoot\$($p[0])", [string[]]$lines[$from..($to - 1)], $enc)
    $keep.Add('#include "' + $p[0] + '"')
    $next = $to
  }
  for ($i = $next; $i -lt $lines.Count; $i++) { $keep.Add($lines[$i]) }
  [IO.File]::WriteAllLines($path, $keep, $enc)
  Write-Host "$file : $($lines.Count) -> $($keep.Count) lines"
}
Write-Host 'Done. Run build.bat now. Originals are in before_split\'
