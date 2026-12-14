param([Parameter(Mandatory=$true)][string]$Binary)
$ErrorActionPreference='Stop'
$null=[Reflection.Assembly]::LoadFrom((Resolve-Path $Binary))
$dir=Join-Path ([IO.Path]::GetTempPath()) ('rdg-merge-'+[Guid]::NewGuid().ToString('N'))
$null=[IO.Directory]::CreateDirectory($dir)
$one=Join-Path $dir 'one.rdg'
$two=Join-Path $dir 'two.rdg'
$out=Join-Path $dir 'merged.rdg'
function Check($ok,$message){if(-not $ok){throw $message}}
try{
$template='<RDCMan schemaVersion="3" programVersion="2.93"><file><credentialsProfiles><credentialsProfile><profileName scope="File">Shared</profileName><password>opaque-ID</password></credentialsProfile></credentialsProfiles><properties><name>Lab</name></properties><connectionSettings inherit="None"><port>PORT</port></connectionSettings><group><properties><name>Nested</name></properties><server><properties><name>pc</name></properties><logonCredentials inherit="None"><profileName scope="File">Shared</profileName></logonCredentials><gatewaySettings inherit="None"><hostName>gateway</hostName></gatewaySettings></server></group><server><properties><name>pc</name></properties><logonCredentials><profileName scope="Global">Shared</profileName></logonCredentials></server></file><connected/><favorites/><recentlyUsed/></RDCMan>'
[IO.File]::WriteAllText($one,$template.Replace('PORT','3390').Replace('opaque-ID','opaque-A'))
[IO.File]::WriteAllText($two,$template.Replace('PORT','3391').Replace('opaque-ID','opaque-B').Replace('2.93','3.22'),[Text.Encoding]::Unicode)
$before=(Get-FileHash $one).Hash
Check ([RdgMerge]::SaveNew(@($one,$two),$out) -eq 4) 'server count'
$d=[Xml.XmlDocument]::new();$d.Load($out)
Check ($d.RDCMan.programVersion -eq '3.22') 'program version'
$groups=$d.SelectNodes('/RDCMan/file/group')
Check ($groups.Count -eq 2 -and $groups[1].properties.name -eq 'Lab (2)') 'unique source groups'
Check ($groups[0].connectionSettings.port -eq '3390' -and $groups[1].connectionSettings.port -eq '3391') 'inherited ports'
Check ($groups[1].group.server.gatewaySettings.hostName -eq 'gateway') 'nested server settings'
Check ($groups[1].group.server.logonCredentials.profileName.InnerText -eq 'Shared (2)' -and $groups[1].server.logonCredentials.profileName.InnerText -eq 'Shared') 'file versus global references'
Check ($d.SelectSingleNode('/RDCMan/file/credentialsProfiles/credentialsProfile[profileName="Shared (2)"]/password').InnerText -eq 'opaque-B') 'preserve credentials'
$blocked=$false;try{[RdgMerge]::SaveNew(@($one,$two),$one)}catch{$blocked=$true}
Check ($blocked -and (Get-FileHash $one).Hash -eq $before) 'overwrite protection'
[IO.File]::WriteAllText($two,'<!DOCTYPE x [<!ENTITY x "boom">]><RDCMan/>')
$bad=Join-Path $dir 'bad.rdg'
$blocked=$false;try{[RdgMerge]::SaveNew(@($one,$two),$bad)}catch{$blocked=$true}
Check ($blocked -and !(Test-Path $bad)) 'atomic rejection of invalid input'
'PASS nested groups, inherited settings, file/global profiles, repeated servers, UTF-16, new-file protection and DTD rejection'
}finally{foreach($path in @($one,$two,$out)){if([IO.File]::Exists($path)){[IO.File]::Delete($path)}};[IO.Directory]::Delete($dir)}
