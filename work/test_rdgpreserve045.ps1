param([Parameter(Mandatory=$true)][string]$Binary)
$ErrorActionPreference='Stop'
$null=[Reflection.Assembly]::LoadFrom((Resolve-Path $Binary))
$dir=Join-Path ([IO.Path]::GetTempPath()) ('rdg-preserve-'+[Guid]::NewGuid().ToString('N'))
$null=[IO.Directory]::CreateDirectory($dir)
function Check($ok,$message){if(-not $ok){throw $message}}
try {
 $one=Join-Path $dir 'one.rdg';$two=Join-Path $dir 'two.rdg';$merged=Join-Path $dir 'merged.rdg'
 $template=@'
<RDCMan schemaVersion="3" programVersion="2.93"><file><credentialsProfiles/><properties><name>Source</name></properties>
<remoteDesktop inherit="None"><size><width>1440</width><height>900</height></size><colorDepth>24</colorDepth><fullScreen>False</fullScreen></remoteDesktop>
<displaySettings inherit="None"><smartSizeDockedWindows>None</smartSizeDockedWindows><smartSizeUndockedWindows>Reconnect</smartSizeUndockedWindows></displaySettings>
<connectionSettings inherit="None"><port>3391</port></connectionSettings>
<group><properties><name>Nested</name></properties><localResources inherit="None"><redirectClipboard>False</redirectClipboard><audioRedirection>Remote</audioRedirection></localResources>
<server><properties><name>pc.invalid</name><displayName>Original</displayName><comment>keep me</comment></properties><remoteDesktop inherit="FromParent"/><displaySettings inherit="FromParent"/><logonCredentials inherit="None"><profileName scope="Local">Custom</profileName><userName>test</userName><domain>lab</domain><password>opaque-not-real</password></logonCredentials><gatewaySettings inherit="None"><hostName>gateway.invalid</hostName></gatewaySettings><futureSettings attribute="preserve"><value>unknown</value></futureSettings></server>
<server><properties><name>other.invalid</name></properties><remoteDesktop inherit="None"><size><width>2880</width><height>1920</height></size><colorDepth>32</colorDepth><fullScreen>True</fullScreen></remoteDesktop><displaySettings inherit="None"><smartSizeDockedWindows>Scale</smartSizeDockedWindows><smartSizeUndockedWindows>Scale</smartSizeUndockedWindows></displaySettings></server>
</group></file><connected/><favorites/><recentlyUsed/></RDCMan>
'@
 [IO.File]::WriteAllText($one,$template)
 [IO.File]::WriteAllText($two,$template.Replace('1440','1920').Replace('900','1080').Replace('Source','Other').Replace('pc.invalid','second.invalid').Replace('other.invalid','third.invalid'))
 $hash=(Get-FileHash $one).Hash
 Check ([RdgMerge]::SaveNew(@($one,$two),$merged) -eq 4) 'merge count'
 $a=[xml](Get-Content $one -Raw);$b=[xml](Get-Content $merged -Raw)
 $ga=$b.SelectSingleNode('/RDCMan/file/group[1]')
 foreach($section in @('remoteDesktop','displaySettings','connectionSettings','group')) {
  Check ($a.RDCMan.file.SelectSingleNode($section).OuterXml -eq $ga.SelectSingleNode($section).OuterXml) "merge altered $section"
 }
 $title='';$rows=[SurfaceRdg]::Load($merged,[ref]$title)
 $roundtrip=[SurfaceRdg]::Create($rows,$title)
 Check ($roundtrip.OuterXml -eq $b.OuterXml) 'load/save changed original XML'
 $rows[0].Port=3399;$rows[0].Name='Renamed'
 $edited=[SurfaceRdg]::Create($rows,'Edited')
 $s=$edited.SelectSingleNode('//server[properties/name="pc.invalid"]')
 Check ($s.connectionSettings.port -eq '3399' -and $s.properties.displayName -eq 'Renamed') 'row edit not applied'
 Check ($s.logonCredentials.password -eq 'opaque-not-real' -and $s.gatewaySettings.hostName -eq 'gateway.invalid') 'unrelated settings overwritten'
 Check ($s.remoteDesktop.inherit -eq 'FromParent' -and $s.futureSettings.attribute -eq 'preserve') 'inheritance or unknown nodes lost'
 $rows[0].Group='Moved';$rows[0].UserName='different'
 $moved=[SurfaceRdg]::Create($rows,'Moved')
 $s=$moved.SelectSingleNode('//server[properties/name="pc.invalid"]')
 Check ($s.remoteDesktop.size.width -eq '1440' -and $s.displaySettings.smartSizeDockedWindows -eq 'None' -and $s.localResources.redirectClipboard -eq 'False') 'move lost inherited settings'
 Check ($s.logonCredentials.userName -eq 'different' -and $s.logonCredentials.password -eq '') 'changed identity reused password'
 $rows.RemoveAt(1)
 $rows.Add([SurfaceEntry]::new('New','New','new.invalid',3390))
 $changed=[SurfaceRdg]::Create($rows,'Changed')
 Check ($changed.SelectNodes('//server').Count -eq 4 -and $changed.SelectNodes('//server[properties/name="other.invalid"]').Count -eq 0) ("add/delete rows: total="+$changed.SelectNodes('//server').Count+" remaining="+$changed.SelectNodes('//server[properties/name="other.invalid"]').Count)
 Check ($changed.SelectNodes('//server[properties/name="new.invalid"]/displaySettings[smartSizeDockedWindows="Scale"]').Count -eq 1) 'new entries default settings'
 Check ((Get-FileHash $one).Hash -eq $hash) 'modified original input'
 # Existing duplicate entries in source files remain valid when loaded again.
 $duplicates=$template.Replace('other.invalid','pc.invalid')
 [IO.File]::WriteAllText($two,$duplicates)
 $title='';$rows=[SurfaceRdg]::Load($two,[ref]$title)
 Check ([SurfaceRdg]::Create($rows,$title).SelectNodes('//server').Count -eq 2) 'duplicate source endpoints lost'
 'PASS merge and roundtrip preserve XML, per-server dimensions, Smart sizing, inherited settings, unknown nodes, credentials, edited/moved/deleted/new rows and duplicate endpoints.'
} finally {
 foreach($path in [IO.Directory]::GetFiles($dir)){[IO.File]::Delete($path)}
 [IO.Directory]::Delete($dir)
}
