param(
    [Parameter(Mandatory=$true)][string[]]$Source,
    [Parameter(Mandatory=$true)][ValidateRange(1,999999)][int]$Number,
    [ValidateRange(1,64)][int]$PieceMiB=32,
    [string]$Output
)
# Cut the pack of sharper textures into the pieces a release publishes and write the list the
# mod reads from updates/textures2.txt. -Source names the folder or folders holding the six
# files. The pieces go to dist/textures-<number>/ and the list to dist/updates/textures2.txt.
# (updates/textures.txt is the list of the packs of four files, read by FF8 Reborn up to 1.6.2: it stays as it is.)
$ErrorActionPreference='Stop'
$names='FF8_texhd.idx','FF8_texhd.dat','FF8_texhd_parts.idx','FF8_texhd_parts.dat','FF8_texbg.idx','FF8_texbg.dat'
$dist=(New-Item -ItemType Directory -Force -Path (Join-Path (Split-Path -Parent $PSScriptRoot) 'dist')).FullName
if(!$Output){$Output=Join-Path $dist "textures-$Number"}
$pieces=(New-Item -ItemType Directory -Force -Path $Output).FullName
if(Get-ChildItem -LiteralPath $pieces -Force){throw "$pieces is not empty. Published pieces are immutable: use a new pack number."}
$updates=(New-Item -ItemType Directory -Force -Path (Join-Path $dist 'updates')).FullName
$size=[int64]$PieceMiB*1MB
$buffer=New-Object byte[] $size
$sha=[Security.Cryptography.SHA256]::Create()
$list=New-Object Collections.Generic.List[string]
$hashes=New-Object Collections.Generic.List[string]
$list.Add('FF8-Reborn-textures-2');$list.Add("$Number");$list.Add("$size")
$count=0
foreach($name in $names){
    $file=$Source|ForEach-Object{Join-Path $_ $name}|Where-Object{Test-Path -LiteralPath $_ -PathType Leaf}|Select-Object -First 1
    if(!$file){throw "$name was not found in -Source"}
    $in=[IO.File]::OpenRead($file)
    try{
        if($in.Length -le 0){throw "$name is empty"}
        $list.Add("$name $($in.Length)")
        for($index=0;$in.Position -lt $in.Length;$index++){
            if($index -gt 999){throw "$name needs more than 1000 pieces"}
            $read=0
            while($read -lt $size){
                $n=$in.Read($buffer,$read,[int]($size-$read))
                if($n -le 0){break}
                $read+=$n
            }
            $piece=Join-Path $pieces ('{0}.{1:d3}' -f $name,$index)
            $out=[IO.File]::Create($piece)
            try{$out.Write($buffer,0,$read)}finally{$out.Dispose()}
            $hashes.Add(([BitConverter]::ToString($sha.ComputeHash($buffer,0,$read)) -replace '-','').ToLowerInvariant())
            $count++
        }
    }finally{$in.Dispose()}
}
if($count -gt 999){throw "The pack needs $count pieces; the mod accepts 999. Use larger pieces."}
$text=(($list+$hashes) -join "`n")+"`n"
[IO.File]::WriteAllText((Join-Path $updates 'textures2.txt'),$text,(New-Object Text.UTF8Encoding $false))
Write-Output "$count pieces in $pieces"
Write-Output (Join-Path $updates 'textures2.txt')
