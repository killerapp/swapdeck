$k = 'probe-key-123'; $dir = "$env:APPDATA\swapdeck"; $exe = "$PWD\swapdeck.exe"; $t = "$env:RUNNER_TEMP\probe"
New-Item -ItemType Directory -Force $dir, $t | Out-Null
Invoke-WebRequest https://github.com/mostlygeek/llama-swap/releases/download/v286/llama-swap_286_windows_amd64.zip -OutFile "$t\l.zip"; Expand-Archive "$t\l.zip" $t
Set-Content "$t\c.yaml" "apiKeys: [`"$k`"]`nmodels:`n  tiny:`n    cmd: llama-server --port `${PORT} --token hunter2 -c 4096`n"
Set-Content -NoNewline "$t\key" $k
$c = New-SelfSignedCertificate -DnsName localhost -CertStoreLocation Cert:\CurrentUser\My -KeyExportPolicy Exportable
Set-Content "$t\c.pem" $c.ExportCertificatePem()
Set-Content "$t\k.pem" ([Security.Cryptography.X509Certificates.RSACertificateExtensions]::GetRSAPrivateKey($c).ExportPkcs8PrivateKeyPem())
$ls = (Get-ChildItem $t -Recurse -Filter llama-swap.exe)[0].FullName
Start-Process $ls "-config $t\c.yaml -listen localhost:9943 -tls-cert-file $t\c.pem -tls-key-file $t\k.pem" -RedirectStandardError "$t\e1" -RedirectStandardOutput "$t\o1"
Start-Process $ls "-config $t\c.yaml -listen localhost:9980" -RedirectStandardError "$t\e2" -RedirectStandardOutput "$t\o2"
Start-Sleep 3
$curl = "$env:SystemRoot\System32\curl.exe"; & $curl --version | Select-Object -First 1
function ask($n, $x) { & $curl -q --silent --show-error --proto =https @x -H "Authorization: Bearer $k" -o NUL -w '%{http_code}' https://localhost:9943/v1/models; "$n : curl says $LASTEXITCODE" }
ask 'untrusted' @()
$s = [Security.Cryptography.X509Certificates.X509Store]::new('Root', 'LocalMachine'); $s.Open('ReadWrite'); $s.Add($c); $s.Close()
ask 'trusted' @(); ask 'trusted, best effort' @('--ssl-revoke-best-effort')
Add-Type 'using System;using System.Runtime.InteropServices;public class W{[DllImport("user32",CharSet=CharSet.Unicode)]public static extern IntPtr FindWindowW(string c,string t);[DllImport("user32")]public static extern bool PostMessageW(IntPtr h,uint m,IntPtr w,IntPtr l);}'
$cls = [regex]::Match((Get-Content win\overlay.c -Raw), 'CLASS_NAME\s*(?:\[\]\s*=\s*)?L"([^"]+)"').Groups[1].Value
function curls { @(Get-CimInstance Win32_Process -Filter "Name='curl.exe'") }
function run($name, $url, $argv, $c, $w, $kill) {
  $c = if ($c) { $c } else { [NullString]::Value }; $w = if ($w) { $w } else { [NullString]::Value }
  Set-Content "$dir\settings.json" (@{ url = $url; key_file = "$t\key" } | ConvertTo-Json)
  $p = Start-Process $exe $argv -PassThru; Start-Sleep 8; $p.Refresh()
  1..6 | ForEach-Object { "  now: " + ((curls | ForEach-Object { "$($_.ProcessId) under $($_.ParentProcessId) $($_.CommandLine.Substring(0, 60)) .. $($_.CommandLine.Substring($_.CommandLine.Length - 30))" }) -join ' | '); Start-Sleep -Milliseconds 300 }
  if ($p.HasExited) { "$name : ended by itself, $($p.ExitCode)"; return }
  $cpu = $p.TotalProcessorTime.TotalMilliseconds; Start-Sleep 10; $p.Refresh()
  "$name : private $([int]($p.PrivateMemorySize64/1KB)) KB, in RAM $([int]($p.WorkingSet64/1KB)) KB, processor $($p.TotalProcessorTime.TotalMilliseconds - $cpu) ms in 10 s"
  foreach ($q in curls) { $g = Get-Process -Id $q.ProcessId; "  curl: private $([int]($g.PrivateMemorySize64/1KB)) KB, in RAM $([int]($g.WorkingSet64/1KB)) KB, processor $($g.TotalProcessorTime.TotalMilliseconds) ms; key on its command line: $($q.CommandLine.Contains($k))" }
  if ($kill) { $p.Kill() } else { $h = $(if ($c) { [W]::FindWindowW($c, [NullString]::Value) } else { [W]::FindWindowW([NullString]::Value, $w) }); "  window $h"; [void][W]::PostMessageW($h, 16, 0, 0) }
  $left = $p.WaitForExit(4000); Start-Sleep 1; "  ended: $left, curls left: $((curls).Count)"
  if (!$left) { $p.Kill() }; curls | ForEach-Object { Stop-Process -Id $_.ProcessId -Force }
}
$a = '-q','--silent','--show-error','--include','--no-buffer','--globoff','--proto','=https','--noproxy','*','--connect-timeout','5','--user-agent','swapdeck','--request','GET','--config','-','--max-time','3','--url','https://localhost:9943/api/events'
"header = `"Authorization: Bearer $k`"`n" | & $curl @a | Select-Object -First 8; "same call by hand: curl says $LASTEXITCODE"
Format-Hex "$t\key"; Get-Content "$t\c.yaml"
foreach ($u in 'http://localhost:9980', 'https://localhost:9943') { foreach ($a in '--overlay', "--url $u --key-file $t\key") {
  Set-Content "$dir\settings.json" (@{ url = $u; key_file = "$t\key" } | ConvertTo-Json)
  $p = Start-Process $exe $a -PassThru -RedirectStandardError "$t\se" -RedirectStandardOutput "$t\so"
  Start-Sleep 4; "curls now: $(@(Get-Process curl -ErrorAction SilentlyContinue).Count)"
  $p.Kill(); $p.WaitForExit(); "== $u $a"; Get-Content "$t\se", "$t\so" | Select-Object -First 3
} }
foreach ($x in 'NUL', "$t\cfg") {
  "header = `"Authorization: Bearer $k`"`n" | Set-Content "$t\cfg"
  & $curl -q --silent --include --max-time 2 --config $x --url https://localhost:9943/api/events | Select-Object -First 1
}
exit 0
