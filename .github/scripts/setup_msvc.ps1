# Loads the MSVC x64 environment (vcvars64.bat) into the following steps of a
# GitHub Actions job. Our own script because ilammy/msvc-dev-cmd has no
# release that runs on Node.js 24.
$ErrorActionPreference = 'Stop'

$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -latest -products '*' -property installationPath `
  -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64
if (-not $vs) { throw 'No Visual Studio with the x64 C++ tools found' }

$before = @{}
Get-ChildItem env: | ForEach-Object { $before[$_.Name] = $_.Value }

$vcvars = "$vs\VC\Auxiliary\Build\vcvars64.bat"
$lines = cmd /c "call `"$vcvars`" >nul && set"
if ($LASTEXITCODE -ne 0) { throw "$vcvars failed with $LASTEXITCODE" }

$changed = foreach ($line in $lines) {
  # Skips cmd's hidden variables such as "=C:=C:\dir".
  if ($line -match '^([^=]+)=(.*)$' -and $before[$Matches[1]] -cne $Matches[2]) {
    $line
  }
}
if (-not ($changed -match '^VCToolsInstallDir=')) {
  throw "$vcvars did not set up the C++ tools"
}
# No BOM, whichever PowerShell runs this: the runner would read it as part of
# the first name.
[IO.File]::AppendAllLines($env:GITHUB_ENV, [string[]]$changed)
Write-Host "MSVC environment loaded from $vs"
