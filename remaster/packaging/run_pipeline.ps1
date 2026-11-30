[CmdletBinding()]
param(
  [Parameter(Mandatory=$true, Position=0)][string]$GameDir,
  [Parameter(Mandatory=$true, Position=1)][string]$OutDir,
  [Parameter(ValueFromRemainingArguments=$true)][string[]]$ExtraArgs
)
$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $MyInvocation.MyCommand.Path
$Venv = Join-Path $Root 'venv'
$Python = Join-Path $Venv 'Scripts\python.exe'
if (-not (Test-Path -LiteralPath $Python)) {
  & py -3-64 -m venv $Venv
  if ($LASTEXITCODE) { throw "64-bit Python 3.10+ venv creation failed ($LASTEXITCODE)" }
  & $Python -m pip install --upgrade pip numpy pillow
  if ($LASTEXITCODE) { throw "Python dependency installation failed ($LASTEXITCODE)" }
}
$check = & $Python -c 'import struct,sys; raise SystemExit("Python 3.10+ 64-bit is required" if sys.version_info -lt (3,10) or struct.calcsize("P") -ne 8 else 0)'
if ($LASTEXITCODE) { throw $check }
$env:PYTHONPATH = @('sapipe','satools','satex','samesh','saseams','saanim' | ForEach-Object { Join-Path $Root $_ }) -join [IO.Path]::PathSeparator
$args = @('-m','sapipe','build','--game',$GameDir,'--out',$OutDir) + $ExtraArgs
& $Python @args
exit $LASTEXITCODE
