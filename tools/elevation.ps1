param([string[]]$Names = @("WatchDogsLegion", "DSX", "python"))

Add-Type -TypeDefinition @"
using System;
using System.Runtime.InteropServices;
public class Elev {
    [DllImport("advapi32.dll", SetLastError=true)]
    public static extern bool OpenProcessToken(IntPtr h, uint acc, out IntPtr tok);
    [DllImport("kernel32.dll", SetLastError=true)]
    public static extern IntPtr OpenProcess(uint acc, bool inherit, int pid);
    [DllImport("kernel32.dll", SetLastError=true)]
    public static extern bool CloseHandle(IntPtr h);
    [DllImport("advapi32.dll", SetLastError=true)]
    public static extern bool GetTokenInformation(IntPtr tok, int cls, out uint info, uint len, out uint ret);
}
"@

foreach ($name in $Names) {
    $procs = Get-Process -Name $name -ErrorAction SilentlyContinue
    foreach ($p in $procs) {
        $handle = [Elev]::OpenProcess(0x1000, $false, $p.Id)
        if ($handle -eq [IntPtr]::Zero) {
            "$name ($($p.Id)): cannot open process, error $([System.Runtime.InteropServices.Marshal]::GetLastWin32Error())"
            continue
        }
        $token = [IntPtr]::Zero
        if (-not [Elev]::OpenProcessToken($handle, 0x0008, [ref]$token)) {
            "$name ($($p.Id)): cannot open token"
            [Elev]::CloseHandle($handle) | Out-Null
            continue
        }
        $info = 0
        $size = 0
        [Elev]::GetTokenInformation($token, 20, [ref]$info, 4, [ref]$size) | Out-Null
        "$name ($($p.Id)): elevated=$($info -ne 0)"
        [Elev]::CloseHandle($token) | Out-Null
        [Elev]::CloseHandle($handle) | Out-Null
    }
}
