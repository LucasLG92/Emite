# Run in a clean Windows CI environment with the portable bundle staged in windows/build.
param([Parameter(Mandatory)][ValidatePattern('^\d+\.\d+\.\d+$')][string]$Version)
$ErrorActionPreference = 'Stop'
Set-Location (Join-Path $PSScriptRoot '..')
if (!$env:RUNNER_TEMP) { throw 'The installer test requires an isolated CI runner' }
$iscc = "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe"
if (!(Test-Path $iscc)) { choco install innosetup -y --no-progress }
& $iscc /Qp "/DAppVersion=$Version" windows/installer.iss
if ($LASTEXITCODE) { throw 'Compilation failed' }

$setup = "windows/build/Emite-$Version-Windows-x64-Setup.exe"
# Inno Setup pads the version strings with spaces. Check the numeric PE fields.
$info = (Get-Item $setup).VersionInfo
$expected = [version]"$Version.0"
if ($info.FileVersionRaw -ne $expected -or $info.ProductVersionRaw -ne $expected) {
    throw "Expected $expected, got file $($info.FileVersionRaw) and product $($info.ProductVersionRaw)"
}
$dir = "$env:RUNNER_TEMP\Emite Test"
$flags = '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART'
$install = Start-Process $setup -Wait -PassThru -WindowStyle Hidden -ArgumentList "$flags /LANG=spanish /DIR=""$dir"""
if ($install.ExitCode) { throw "Install failed ($($install.ExitCode))" }
if ((Get-FileHash "$dir\Emite.exe").Hash -ne (Get-FileHash 'windows/build/Emite/Emite.exe').Hash) {
    throw 'Installed binary differs from the portable build'
}
$shortcut = Join-Path ([Environment]::GetFolderPath('Programs')) 'Emite.lnk'
if (!(Test-Path $shortcut)) { throw 'Missing Start menu shortcut' }
& "$dir\Emite.exe" --test | Out-Host
if ($LASTEXITCODE) { throw 'Installed application failed tests' }
$remove = Start-Process "$dir\unins000.exe" -Wait -PassThru -WindowStyle Hidden -ArgumentList $flags
if ($remove.ExitCode -or (Test-Path "$dir\Emite.exe") -or (Test-Path $shortcut)) { throw 'Removal failed' }
