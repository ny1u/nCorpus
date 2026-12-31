$ErrorActionPreference = 'Stop'
$root = (Resolve-Path "$PSScriptRoot\..").Path
$work = Join-Path $root 'build\windows-installer'
New-Item -ItemType Directory -Force -Path $work | Out-Null
$compiler = @("$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe", "C:\Program Files (x86)\Inno Setup 6\ISCC.exe") | Where-Object {Test-Path -LiteralPath $_} | Select-Object -First 1
if (!$compiler) {throw 'Inno Setup 6 required'}
& "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo "/out:$work\artwork.exe" "$PSScriptRoot\Artwork.cs"
if ($LASTEXITCODE) {throw 'Artwork compiler failed'}
& "$work\artwork.exe" $work
if ($LASTEXITCODE) {throw 'Artwork rendering failed'}
& $compiler /Qp "$PSScriptRoot\nCorpus.iss"
if ($LASTEXITCODE) {throw 'Inno Setup failed'}
