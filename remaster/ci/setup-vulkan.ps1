# Installs the latest Vulkan SDK on a GitHub Windows runner (same as upstream cmake.yml).
$ErrorActionPreference = 'Stop'
$installerPath = Join-Path $env:RUNNER_TEMP 'VulkanSDK.exe'
Invoke-WebRequest -Uri 'https://sdk.lunarg.com/sdk/download/latest/windows/vulkan_sdk.exe?Human=true' -OutFile $installerPath
$installer = Start-Process -FilePath $installerPath -Wait -PassThru -NoNewWindow -ArgumentList @('--accept-licenses', '--default-answer', '--confirm-command', 'install')
if ($installer.ExitCode -ne 0) { throw "Vulkan SDK installer failed with exit code $($installer.ExitCode)." }
$sdkPath = Get-ChildItem 'C:\VulkanSDK' -Directory | Sort-Object Name -Descending | Select-Object -First 1
if (-not $sdkPath) { throw 'Unable to locate installed Vulkan SDK under C:\VulkanSDK.' }
"VULKAN_SDK=$($sdkPath.FullName)" | Out-File -FilePath $env:GITHUB_ENV -Encoding utf8 -Append
"$($sdkPath.FullName)\Bin" | Out-File -FilePath $env:GITHUB_PATH -Encoding utf8 -Append
Write-Host "Vulkan SDK installed at $($sdkPath.FullName)"
