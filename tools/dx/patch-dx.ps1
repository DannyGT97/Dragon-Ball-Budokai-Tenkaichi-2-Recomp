<#
 Patches the official BT2 Recomp v0.2 release (oric212/BT2-Recomp) so it accepts the
 "Dragon Ball Z Budokai Tenkaichi 2 DX V1.04" disc. Run it from the unzipped release folder:
   powershell -ExecutionPolicy Bypass -File patch-dx.ps1 [-Exe bt2-entry-probe.exe]
 It replaces the retail SLUS_214.41 hash with the DX one and keeps a .bak copy.
#>
param([string]$Exe = "bt2-entry-probe.exe")
$old = [byte[]](0x7E,0x47,0x95,0xD1,0xE3,0xCF,0x52,0xC3)  # 0xC352CFE3D195477E little-endian
$new = [byte[]](0x4A,0xF5,0xC6,0x99,0x67,0x48,0x38,0x10)  # 0x1038486799C6F54A little-endian
$path = Resolve-Path $Exe -ErrorAction Stop
$data = [IO.File]::ReadAllBytes($path)
$hits = @()
for ($i = 0; $i -le $data.Length - 8; $i++) {
  if ($data[$i] -eq $old[0] -and $data[$i+7] -eq $old[7]) {
    $ok = $true; for ($j = 1; $j -lt 7; $j++) { if ($data[$i+$j] -ne $old[$j]) { $ok = $false; break } }
    if ($ok) { $hits += $i }
  }
}
if ($hits.Count -ne 1) { Write-Error "Expected exactly 1 retail hash in $Exe, found $($hits.Count). Already patched or a different version?"; exit 1 }
Copy-Item $path "$path.bak" -Force
[Array]::Copy($new, 0, $data, $hits[0], 8)
[IO.File]::WriteAllBytes($path, $data)
Write-Host "Patched $Exe (backup: $Exe.bak). Put the DX iso in the data folder and start bt2-launcher.exe."
