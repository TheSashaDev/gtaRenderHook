# Installs the renderer's vcpkg dependencies (same as upstream cmake.yml, with retries).
$ErrorActionPreference = 'Stop'
for ($attempt = 1; $attempt -le 3; $attempt++) {
  & "$env:VCPKG_ROOT\vcpkg.exe" install '--binarysource=clear' '@response_file.txt'
  if ($LASTEXITCODE -eq 0) { exit 0 }
  if ($attempt -lt 3) { Write-Warning "vcpkg install failed on attempt $attempt, retrying..."; Start-Sleep -Seconds ($attempt * 15) }
}
throw 'vcpkg install failed after 3 attempts.'
