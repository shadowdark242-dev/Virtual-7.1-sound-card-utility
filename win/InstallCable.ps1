# Run only on explicit request. Only the verified vendor installer needs elevation.
$ErrorActionPreference = 'Stop'
$dir = Join-Path ([IO.Path]::GetTempPath()) ('Virtual71-' + [guid]::NewGuid())
try {
    if (Get-CimInstance Win32_SoundDevice | Where-Object Name -eq 'VB-Audio Virtual Cable') {
        Write-Host 'VB-Cable is already installed.'
        exit 10
    }
    New-Item -ItemType Directory -Path $dir | Out-Null
    $zip = Join-Path $dir 'cable.zip'
    [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
    Invoke-WebRequest -UseBasicParsing -Uri 'https://download.vb-audio.com/Download_CABLE/VBCABLE_Driver_Pack46.zip' -OutFile $zip
    if ((Get-FileHash -LiteralPath $zip).Hash -ne 'BC44E8974191A5A2427D6C979E2DAB08DBB09925F3F435DFA2F0BA3E45B6EB90') {
        throw 'Unexpected VB-Cable archive. Update the package pin before proceeding.'
    }
    Expand-Archive -LiteralPath $zip -DestinationPath $dir
    $setup = Join-Path $dir 'VBCABLE_Setup_x64.exe'
    $signature = Get-AuthenticodeSignature -FilePath $setup
    if ($signature.Status -ne 'Valid' -or $signature.SignerCertificate.Subject -notmatch 'BUREL VINCENT') {
        throw 'Invalid setup signature.'
    }
    $process = Start-Process -FilePath $setup -WorkingDirectory $dir -Verb RunAs -Wait -PassThru
    if ($process.ExitCode -notin @(0,3010)) { throw "Setup returned $($process.ExitCode)" }
    if (Get-CimInstance Win32_SoundDevice | Where-Object Name -eq 'VB-Audio Virtual Cable') { exit 0 }
    exit 11
} catch {
    Write-Warning $_
    exit 1
} finally {
    if ((Split-Path $dir -Parent) -eq ([IO.Path]::GetTempPath()).TrimEnd('\') -and
        (Split-Path $dir -Leaf) -match '^Virtual71-[0-9a-f-]{36}$' -and (Test-Path -LiteralPath $dir)) {
        Remove-Item -LiteralPath $dir -Recurse -Force -ErrorAction SilentlyContinue
    }
}
