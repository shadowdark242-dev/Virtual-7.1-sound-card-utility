param(
    [string]$Sdk = "$PSScriptRoot\..\build\sdk",
    [string]$Output = "$PSScriptRoot\..\out"
)
$ErrorActionPreference = 'Stop'
Set-Location "$PSScriptRoot\.."
function Get-CheckedFile([string]$Url,[string]$File,[string]$Sha) {
    if (!(Test-Path -LiteralPath $File)) { Invoke-WebRequest -UseBasicParsing -Uri $Url -OutFile $File }
    if ((Get-FileHash -LiteralPath $File).Hash -ne $Sha) { throw "Checksum mismatch for $File" }
}
function Assert-CommandSucceeded {
    if ($LASTEXITCODE -ne 0) { throw "Build command failed ($LASTEXITCODE)" }
}
New-Item -ItemType Directory -Force -Path $Sdk,$Output | Out-Null
$Sdk = (Resolve-Path $Sdk).Path
$Output = (Resolve-Path $Output).Path
Get-CheckedFile 'https://raw.githubusercontent.com/nlohmann/json/v3.11.3/single_include/nlohmann/json.hpp' "$Sdk\json.hpp" '9BEA4C8066EF4A1C206B2BE5A36302F8926F7FDC6087AF5D20B417D0CF103EA6'
Get-CheckedFile 'https://raw.githubusercontent.com/nothings/stb/033efa1bcb750136ac98e997d53833b758e0089b/stb_vorbis.c' "$Sdk\stb_vorbis.c" '97A8FEBC738E6A29FAFC8D8BC557C7F17AD3DB7BA6544485F59395CC6008B764'
Get-CheckedFile 'https://api.nuget.org/v3-flatcontainer/microsoft.web.webview2/1.0.2903.40/microsoft.web.webview2.1.0.2903.40.nupkg' "$Sdk\web.zip" 'EF128016DD1E51C59178C827ED5B8AA3322C57AFA8675D930F8109505542AD74'
if (!(Test-Path "$Sdk\web\build\native\include\WebView2.h")) { Expand-Archive "$Sdk\web.zip" "$Sdk\web" -Force }
cmake -S . -B build/app -G Ninja -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=Release "-DV71_SDK=$Sdk"
Assert-CommandSucceeded
cmake --build build/app
Assert-CommandSucceeded
ctest --test-dir build/app --output-on-failure
Assert-CommandSucceeded
$stage = Join-Path $PWD ("build\package-" + [guid]::NewGuid())
cmake --install build/app --prefix $stage
Assert-CommandSucceeded
$llvm = Split-Path (Split-Path (Get-Command clang++).Source)
Copy-Item -LiteralPath "$llvm\LICENSE.TXT" -Destination "$stage\LLVM-LICENSE.txt"
Copy-Item -LiteralPath 'win\JSON-LICENSE.txt' -Destination $stage
Copy-Item -LiteralPath 'win\STB-LICENSE.txt' -Destination $stage
$payload = Join-Path $Output 'Virtual71-portable.zip'
Compress-Archive -Path "$stage\*" -DestinationPath $payload -Force
& "$env:windir\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /target:winexe /platform:x64 /optimize+ "/out:$Output\Virtual71-Setup.exe" "/resource:$payload,payload.zip" /win32icon:win\Virtual71.ico /reference:System.IO.Compression.dll /reference:System.IO.Compression.FileSystem.dll /reference:Microsoft.CSharp.dll win\Setup.cs
Assert-CommandSucceeded
$verify = Join-Path $PWD ("build\verify-" + [guid]::NewGuid())
$process = Start-Process -FilePath "$Output\Virtual71-Setup.exe" -ArgumentList @('--verify',('"' + $verify + '"')) -WindowStyle Hidden -Wait -PassThru
if ($process.ExitCode -ne 0) { throw 'Setup extraction failed.' }
foreach ($file in Get-ChildItem $stage -File) {
    if ((Get-FileHash $file.FullName).Hash -ne (Get-FileHash (Join-Path $verify $file.Name)).Hash) { throw "Invalid payload: $file" }
}
