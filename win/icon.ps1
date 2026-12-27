# Puts swapdeck.ico into a built swapdeck.exe, so Explorer, the taskbar and pins show it.
# Blood writes a program's resources itself. 0.0.25 has a `windows: Windows { icon }` package setting that
# could replace this script; not tried yet.
param([Parameter(Mandatory)][string]$Exe)
$ErrorActionPreference = 'Stop'

Add-Type -Namespace Swapdeck -Name Resource -MemberDefinition @'
[DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
public static extern IntPtr BeginUpdateResourceW(string file, bool deleteExisting);
[DllImport("kernel32.dll", SetLastError = true)]
public static extern bool UpdateResourceW(IntPtr update, IntPtr type, IntPtr name, ushort language, byte[] data, uint size);
[DllImport("kernel32.dll", SetLastError = true)]
public static extern bool EndUpdateResourceW(IntPtr update, bool discard);
'@

$ico = [IO.File]::ReadAllBytes((Join-Path $PSScriptRoot 'swapdeck.ico'))
$count = [BitConverter]::ToUInt16($ico, 4)
$file = (Resolve-Path $Exe).Path
$update = [Swapdeck.Resource]::BeginUpdateResourceW($file, $false)
if ($update -eq [IntPtr]::Zero) { throw "Can't open $file to change it" }

function Set-Resource([int]$Type, [int]$Name, [byte[]]$Data) {
    if (-not [Swapdeck.Resource]::UpdateResourceW($update, $Type, $Name, 1033, $Data, $Data.Length)) { throw 'Windows refused the icon' }
}

# The file lists each picture in 16 bytes, ending in its size and where it starts. The program's
# list has the picture's number in place of where it starts.
$group = [Collections.Generic.List[byte]]::new()
$group.AddRange([byte[]]$ico[0..5])
for ($i = 0; $i -lt $count; $i++) {
    $at = 6 + 16 * $i
    $size = [BitConverter]::ToInt32($ico, $at + 8)
    $start = [BitConverter]::ToInt32($ico, $at + 12)
    Set-Resource 3 ($i + 1) ([byte[]]$ico[$start..($start + $size - 1)])
    $group.AddRange([byte[]]$ico[$at..($at + 11)])
    $group.AddRange([BitConverter]::GetBytes([uint16]($i + 1)))
}
Set-Resource 14 1 $group.ToArray()
if (-not [Swapdeck.Resource]::EndUpdateResourceW($update, $false)) { throw "Can't save the icon in $file" }
