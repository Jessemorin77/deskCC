# Gets WCH's CH340 USB-serial driver from the Microsoft Update Catalog into windows/ch340/, where
# hooks.nsh picks it up. Run on Windows before `npx tauri build`.
$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"
$version = "3.9.2024.9"
$out = Join-Path $PSScriptRoot "ch340"
$cab = Join-Path ([IO.Path]::GetTempPath()) "ch340.cab"

$base = "https://www.catalog.update.microsoft.com"
$html = (Invoke-WebRequest "$base/Search.aspx?q=CH340" -UseBasicParsing).Content
$hit = [regex]::Matches($html, "(?s)<a\s[^>]*id=['""]([0-9a-f-]{36})_link['""][^>]*>\s*(.*?)\s*</a>") |
  Where-Object { $_.Groups[2].Value -like "*$version*" } | Select-Object -First 1
if (-not $hit) { throw "CH340 driver $version not found in the Microsoft Update Catalog" }
$id = $hit.Groups[1].Value
$body = @{ updateIDs = "[{`"size`":0,`"languages`":`"`",`"uidInfo`":`"$id`",`"updateID`":`"$id`"}]" }
$dialog = (Invoke-WebRequest "$base/DownloadDialog.aspx" -Method Post -Body $body -UseBasicParsing).Content
$url = [regex]::Match($dialog, "https?://[^'""]+\.cab").Value
if (-not $url) { throw "the catalog gave no download link for $id" }
Write-Host "Downloading $url"
Invoke-WebRequest $url -OutFile $cab -UseBasicParsing
Write-Host "SHA256 $((Get-FileHash $cab -Algorithm SHA256).Hash)"

Remove-Item $out -Recurse -Force -ErrorAction SilentlyContinue
New-Item $out -ItemType Directory | Out-Null
expand.exe $cab -F:* $out | Out-Null
Get-ChildItem $out -Recurse | Format-Table Name, Length | Out-Host

# Only ship a package that Microsoft signed and that is for the board's chip (USB ID 1A86:7523).
$inf = Join-Path $out "CH341SER.INF"
if (-not (Select-String -Path $inf -Pattern "VID_1A86&PID_7523" -Quiet)) { throw "this driver is not for the CH340" }
$cats = @(Get-ChildItem $out -Filter *.cat)
if (-not $cats) { throw "the driver package has no signature file" }
foreach ($c in $cats) {
  $sig = Get-AuthenticodeSignature $c.FullName
  Write-Host "$($c.Name): $($sig.Status), $($sig.SignerCertificate.Subject)"
  if ($sig.Status -ne "Valid" -or $sig.SignerCertificate.Subject -notmatch "O=Microsoft Corporation") {
    throw "$($c.Name) is not signed by Microsoft"
  }
}
