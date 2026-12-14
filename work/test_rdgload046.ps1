param([Parameter(Mandatory=$true)][string]$Binary)
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.Windows.Forms
$null=[Reflection.Assembly]::LoadFrom((Resolve-Path $Binary))
$dir=Join-Path ([IO.Path]::GetTempPath()) ('rdg-load-'+[Guid]::NewGuid().ToString('N'))
$null=[IO.Directory]::CreateDirectory($dir)
function Check($ok,$message){if(-not $ok){throw $message}}
$form=$null
try {
 $template=@'
<RDCMan schemaVersion="3" programVersion="2.93"><file><credentialsProfiles><credentialsProfile><profileName scope="File">Shared</profileName><userName>test</userName><password>opaque-PASSWORD</password></credentialsProfile></credentialsProfiles><properties><name>Lab</name></properties><remoteDesktop inherit="None"><size><width>WIDTH</width><height>900</height></size><colorDepth>24</colorDepth></remoteDesktop><displaySettings inherit="None"><smartSizeDockedWindows>None</smartSizeDockedWindows><smartSizeUndockedWindows>Scale</smartSizeUndockedWindows></displaySettings><group><properties><name>Nested</name></properties><server><properties><name>HOST.invalid</name></properties><logonCredentials inherit="None"><profileName scope="File">Shared</profileName></logonCredentials></server></group></file><connected/><favorites/><recentlyUsed/></RDCMan>
'@
 $paths=@();$hashes=@()
 foreach($i in 1..3) {
  $p=Join-Path $dir ($i.ToString()+'.rdg');$paths+=$p
  [IO.File]::WriteAllText($p,$template.Replace('WIDTH',(1400+$i).ToString()).Replace('HOST',('pc'+$i)).Replace('PASSWORD',$i.ToString()))
  $hashes+=(Get-FileHash $p).Hash
 }
 $form=[RdgManagerForm]::new('127.0.0.1',3390)
 Check ($form.Controls.Find('MergeRdg',$true).Count -eq 0) 'obsolete button remains'
 $flags=[Reflection.BindingFlags]'Instance,NonPublic'
 $read=$form.GetType().GetMethod('ReadRows',$flags)
 Check ($form.AppendRdgFiles([string[]]$paths[0..1]) -eq 2) 'multi-select import'
 $grid=$form.GetType().GetField('grid',$flags).GetValue($form)
 $grid.Rows[1].Cells[1].Value='Edited before next import'
 Check ($form.AppendRdgFiles([string[]]@($paths[2])) -eq 1) 'incremental import'
 Check ($form.AppendRdgFiles([string[]]@($paths[0])) -eq 0) 'same file appended twice'
 $rows=$read.Invoke($form,@($false))
 Check ($rows.Count -eq 4 -and $rows[1].Name -eq 'Edited before next import') 'existing rows/edits replaced'
 $saved=Join-Path $dir 'saved.rdg'
 [SurfaceRdg]::Save($saved,$rows,'Combined')
 $d=[Xml.XmlDocument]::new();$d.Load($saved)
 Check ($d.SelectNodes('//server').Count -eq 4) 'saved row count'
 Check ($d.SelectNodes('/RDCMan/file/group').Count -eq 4) 'source groups plus existing row group'
 foreach($i in 1..3) {
  $s=$d.SelectSingleNode('//server[properties/name="pc'+$i+'.invalid"]')
  $g=$s.ParentNode.ParentNode
  Check ($g.remoteDesktop.size.width -eq (1400+$i).ToString() -and $g.displaySettings.smartSizeDockedWindows -eq 'None') 'source settings changed'
  $profileName=$s.logonCredentials.profileName.InnerText
  $profile=$d.SelectSingleNode('/RDCMan/file/credentialsProfiles/credentialsProfile[profileName="'+$profileName+'"]')
  Check ($profile.password -eq ('opaque-'+$i)) 'profile collision changed credential binding'
  Check ((Get-FileHash $paths[$i-1]).Hash -eq $hashes[$i-1]) 'source file modified'
 }
 # A valid + corrupt selection must not partially update rows or mark paths loaded.
 $four=Join-Path $dir 'four.rdg';[IO.File]::WriteAllText($four,$template.Replace('WIDTH','1920').Replace('HOST','pc4'))
 $bad=Join-Path $dir 'bad.rdg';[IO.File]::WriteAllText($bad,'<broken')
 $blocked=$false;try{$form.AppendRdgFiles([string[]]@($four,$bad))|Out-Null}catch{$blocked=$true}
 Check ($blocked -and $read.Invoke($form,@($false)).Count -eq 4) 'partial batch import'
 Check ($form.AppendRdgFiles([string[]]@($four)) -eq 1) 'failed batch poisoned imported-file tracking'
 'PASS actual form: multi-select and repeated imports, unchanged existing rows/edits, duplicate file skip, atomic failure, merged save, inherited settings and profile collisions.'
}finally{
 if($form){$form.Dispose()}
 foreach($path in [IO.Directory]::GetFiles($dir)){[IO.File]::Delete($path)}
 [IO.Directory]::Delete($dir)
}
