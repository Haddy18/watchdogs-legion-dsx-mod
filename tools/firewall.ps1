# List firewall rules that mention the Watch Dogs Legion executable.
$path = "D:\Juegos\Watch Dogs Legion\bin\WatchDogsLegion.exe"
Get-NetFirewallApplicationFilter | Where-Object { $_.Program -like "*Legion*" } | ForEach-Object {
    $rule = $_ | Get-NetFirewallRule
    "{0} | {1} | {2} | {3}" -f $rule.DisplayName, $rule.Action, $rule.Direction, $rule.Enabled
}
"--- end ---"
