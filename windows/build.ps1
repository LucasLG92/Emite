$ErrorActionPreference = 'Stop'
Set-Location -LiteralPath $PSScriptRoot
$compiler = Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
$root = Join-Path $PSScriptRoot 'build'
$dist = Join-Path $root 'Emite'
New-Item -ItemType Directory -Force $dist | Out-Null
$zip = Join-Path $root 'qrcoder.zip'
if (!(Test-Path $zip)) {
    Invoke-WebRequest -UseBasicParsing 'https://api.nuget.org/v3-flatcontainer/qrcoder/1.6.0/qrcoder.1.6.0.nupkg' -OutFile $zip
}
if ((Get-FileHash $zip -Algorithm SHA256).Hash -ne 'D84BFFE9DECF1FA2B8755610407959F998209029C3B6B95A1B282CEB9983A36F') {
    throw 'QRCoder checksum mismatch'
}
Expand-Archive $zip -DestinationPath "$root/qr" -Force
Copy-Item "$root/qr/lib/net40/QRCoder.dll", 'QRCoder-LICENSE.txt', '../COPYING', 'README.md' -Destination $dist -Force
$flags = @('/nologo','/optimize+','/platform:x64','/codepage:65001',"/reference:$dist/QRCoder.dll",'/reference:System.Windows.Forms.dll','/reference:System.Drawing.dll')
$sources = @('Capture.cs','Session.cs','Main.cs','Tests.cs')
& $compiler @flags /target:winexe "/out:$dist/Emite.exe" @sources
if ($LASTEXITCODE) {throw 'Build failed'}
& "$dist/Emite.exe" --test | Out-Host
if ($LASTEXITCODE) {throw 'Windows tests failed'}
Compress-Archive -Path $dist -DestinationPath "$root/Emite-Windows-x64.zip" -Force
Get-FileHash "$root/Emite-Windows-x64.zip" -Algorithm SHA256 | Format-List
