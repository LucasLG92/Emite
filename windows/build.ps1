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
$runtime = Join-Path $dist 'runtime'
$pythonZip = Join-Path $root 'py.zip'
if (!(Test-Path $pythonZip)) {
    Invoke-WebRequest -UseBasicParsing 'https://www.python.org/ftp/python/3.12.10/python-3.12.10-embed-amd64.zip' -OutFile $pythonZip
}
if ((Get-FileHash $pythonZip -Algorithm SHA256).Hash -ne '4ACBED6DD1C744B0376E3B1CF57CE906F9DC9E95E68824584C8099A63025A3C3') {
    throw 'Python checksum mismatch'
}
Expand-Archive $pythonZip -DestinationPath $runtime -Force
Add-Content "$runtime/python312._pth" 'libs' -Encoding ascii
python -m pip install --python-version 3.12 --platform win_amd64 --implementation cp --abi cp312 --only-binary=:all: --ignore-installed --no-compile --no-deps --upgrade --target "$runtime/libs" -r requirements.txt
if ($LASTEXITCODE) {throw 'Failed to install media dependencies'}
Copy-Item 'media.py','viewer.html','frames.html','requirements.txt','../data/airplay-video','../data/lan/hls.min.js','../data/lan/watch.js','../data/lan/player.css','../data/lan/join.css','../data/lan/LICENSE.hls.js' -Destination $runtime -Force
& "$runtime/python.exe" -B -X utf8 test_media.py
if ($LASTEXITCODE) {throw 'Codec and receiver tests failed'}
& "$runtime/python.exe" -B -X utf8 ../src/tests/test-airplay-video.py
if ($LASTEXITCODE) {throw 'AirPlay tests failed'}
$versionLine = Select-String -Path '../meson.build' -Pattern "^  version: '([0-9]+\.[0-9]+\.[0-9]+)',"
if (!$versionLine) { throw 'Missing project version' }
$version = $versionLine.Matches[0].Groups[1].Value
@"
using System.Reflection;
[assembly: AssemblyProduct("Emite")]
[assembly: AssemblyVersion("$version.0")]
[assembly: AssemblyFileVersion("$version.0")]
[assembly: AssemblyInformationalVersion("$version")]
"@ | Set-Content 'build\Version.cs' -Encoding ascii
$sources = @('build\Version.cs','Symbols.cs','Theme.cs','Capture.cs','Media.cs','Destinations.cs','Session.cs','Countdown.cs','Main.cs','Tests.cs')
& $compiler @flags /target:winexe "/out:$dist/Emite.exe" @sources
if ($LASTEXITCODE) {throw 'Build failed'}
& "$dist/Emite.exe" --test | Out-Host
if ($LASTEXITCODE) {throw 'Windows tests failed'}
Compress-Archive -Path $dist -DestinationPath "$root/Emite-Windows-x64.zip" -Force
Get-FileHash "$root/Emite-Windows-x64.zip" -Algorithm SHA256 | Format-List
