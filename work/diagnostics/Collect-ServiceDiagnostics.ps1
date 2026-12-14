param([switch]$Elevated, [switch]$SelfTest)
$ErrorActionPreference = 'Stop'
function Read-SharedLog([string]$Path) {
    $stream = New-Object IO.FileStream($Path,[IO.FileMode]::Open,[IO.FileAccess]::Read,[IO.FileShare]::ReadWrite)
    try {
        $limit = 98304
        $buffer = New-Object byte[] $limit
        $count = $stream.Read($buffer,0,[Math]::Min($limit,$stream.Length))
        $text = [Text.Encoding]::UTF8.GetString($buffer,0,$count)
        if ($stream.Length -gt $limit) {
            $null = $stream.Seek([Math]::Max($limit,$stream.Length-$limit),[IO.SeekOrigin]::Begin)
            $count = $stream.Read($buffer,0,$limit)
            $text += "`r`n[... middle omitted ...]`r`n" + [Text.Encoding]::UTF8.GetString($buffer,0,$count)
        }
        return $text
    } finally { $stream.Dispose() }
}
if ($SelfTest) {
    $testFile = Join-Path ([IO.Path]::GetTempPath()) ('whd-read-test-'+[Guid]::NewGuid().ToString('N')+'.txt')
    $writer = New-Object IO.FileStream($testFile,[IO.FileMode]::CreateNew,[IO.FileAccess]::Write,[IO.FileShare]::ReadWrite)
    try {
        $bytes=[Text.Encoding]::UTF8.GetBytes('한글 active writer test')
        $writer.Write($bytes,0,$bytes.Length);$writer.Flush()
        if ((Read-SharedLog $testFile) -ne '한글 active writer test') { throw 'Shared log read failed' }
    } finally { $writer.Dispose();[IO.File]::Delete($testFile) }
    Write-Output 'PASS shared log reading while writer remains open; no service changes';exit 0
}
$identity=[Security.Principal.WindowsIdentity]::GetCurrent()
$admin=(New-Object Security.Principal.WindowsPrincipal($identity)).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
$identity.Dispose()
if (-not $admin) {
    if ($Elevated) { throw '관리자 권한이 필요합니다. / Administrator permission is required.' }
    $arguments='-NoProfile -ExecutionPolicy Bypass -File "'+$PSCommandPath+'" -Elevated'
    $p=Start-Process -FilePath (Join-Path $env:SystemRoot 'System32\WindowsPowerShell\v1.0\powershell.exe') -Verb RunAs -WindowStyle Hidden -ArgumentList $arguments -Wait -PassThru
    if ($p.ExitCode -ne 0) { throw '진단 수집에 실패했습니다. / Diagnostic collection failed.' }
    Write-Host '완료: 이 폴더의 WinHomeDesk-service-diagnostic-*.txt 파일을 보내주세요.'
    Write-Host 'Done: send the WinHomeDesk-service-diagnostic-*.txt file in this folder.'
    exit 0
}
$report = New-Object Text.StringBuilder
function Section([string]$Title,[scriptblock]$Read) {
    $null=$report.AppendLine("`r`n=== "+$Title+' ===')
    try { $value=& $Read; $null=$report.AppendLine(($value | Out-String -Width 220).TrimEnd()) }
    catch { $null=$report.AppendLine('READ ERROR: '+$_.Exception.Message) }
}
$null=$report.AppendLine('WinHomeDesk read-only service diagnostics / 2026-11-05')
$null=$report.AppendLine('No service, firewall, registry or authentication settings were changed.')
$null=$report.AppendLine('Time: '+[DateTimeOffset]::Now.ToString('o'))
Section 'Windows / last boot' { Get-CimInstance Win32_OperatingSystem | Select-Object Caption,Version,BuildNumber,LastBootUpTime }
$service=Get-CimInstance Win32_Service -Filter "Name='WinHomeDeskService'"
Section 'Service registration' {
    if($null -eq $service){'NOT INSTALLED'}else{$service | Select-Object Name,State,StartMode,StartName,ProcessId,ExitCode,ServiceSpecificExitCode,PathName}
}
Section 'Installed binary' {
    $path=Join-Path $env:ProgramFiles 'WinHomeDeskService\WinHomeDesk.exe'
    $item=Get-Item -LiteralPath $path
    [pscustomobject]@{File=$item.FullName;Version=$item.VersionInfo.FileVersion;Modified=$item.LastWriteTime;SHA256=(Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash}
}
Section 'IPv4 addresses' { Get-NetIPAddress -AddressFamily IPv4 | Where-Object {$_.IPAddress -ne '127.0.0.1'} | Select-Object InterfaceAlias,IPAddress,PrefixLength,AddressState }
Section 'Network profiles' { Get-NetConnectionProfile | Select-Object InterfaceAlias,NetworkCategory,IPv4Connectivity }
Section 'WinHomeDesk firewall rule' {
    $rules=@(Get-NetFirewallRule -DisplayName 'WinHomeDesk Service (private LAN)' -ErrorAction SilentlyContinue)
    if($rules.Count -eq 0){'NO SERVICE FIREWALL RULE'}
    foreach($r in $rules){$r | Select-Object DisplayName,Enabled,Profile,Direction,Action
        $r | Get-NetFirewallPortFilter | Select-Object Protocol,LocalPort
        $r | Get-NetFirewallAddressFilter | Select-Object LocalAddress,RemoteAddress
        $r | Get-NetFirewallApplicationFilter | Select-Object Program}
}
for($sample=1;$sample -le 3;$sample++) {
    Section ('Processes/listeners sample '+$sample+' '+[DateTimeOffset]::Now.ToString('o')) {
        $processes=@(Get-CimInstance Win32_Process -Filter "Name='WinHomeDesk.exe' OR Name='WinHomeDesk-engine.exe'")
        $processes | Select-Object Name,ProcessId,ParentProcessId,SessionId,CreationDate
        $ids=@($processes | ForEach-Object {$_.ProcessId})
        $listeners=@(Get-NetTCPConnection -State Listen -ErrorAction SilentlyContinue | Where-Object {($_.OwningProcess -in $ids) -or ($_.LocalPort -in 3390,3391)})
        if($listeners.Count -eq 0){'NO MATCHING TCP LISTENER'}else{$listeners | Select-Object LocalAddress,LocalPort,OwningProcess}
    }
    if($sample -lt 3){Start-Sleep -Seconds 3}
}
foreach($name in @('service.log','service.log.old','engine.log','engine.log.old')) {
    Section $name { Read-SharedLog (Join-Path (Join-Path $env:ProgramData 'WinHomeDeskService') $name) }
}
Section 'Recent WinHomeDesk Windows events' {
    foreach($log in @('Application','System')){
        Get-WinEvent -FilterHashtable @{LogName=$log;StartTime=(Get-Date).AddHours(-24)} -MaxEvents 500 -ErrorAction SilentlyContinue |
            Where-Object {$_.Message -match 'WinHomeDesk'} | Select-Object -First 15 TimeCreated,ProviderName,Id,Message
    }
}
$destination=Join-Path $PSScriptRoot ('WinHomeDesk-service-diagnostic-'+(Get-Date -Format 'yyyyMMdd-HHmmss')+'-'+[Guid]::NewGuid().ToString('N').Substring(0,6)+'.txt')
[IO.File]::WriteAllText($destination,$report.ToString(),(New-Object Text.UTF8Encoding($true)))
