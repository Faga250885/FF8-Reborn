param([Parameter(Mandatory=$true)][string]$GlewInclude,[string]$Zig='zig')
$ErrorActionPreference='Stop'
$src=Join-Path $PSScriptRoot 'src'
$installer=Join-Path $PSScriptRoot 'installer'
$out=(New-Item -ItemType Directory -Force -Path (Join-Path $PSScriptRoot 'dist')).FullName
$headers=(Resolve-Path -LiteralPath $GlewInclude).Path
if(!(Test-Path -LiteralPath (Join-Path $headers 'GL/glew.h'))){throw 'GlewInclude must contain GL/glew.h'}
# Author and version, as Windows shows them under Properties > Details.
# They come from update_version.h, so a release has a single place to bump.
$versions=[IO.File]::ReadAllText((Join-Path $src 'update_version.h'))
function Write-VersionInfo([string]$Channel){
    $match=[regex]::Match($versions,'channel\[\]="'+$Channel+'",\s*tag\[\]="v(?<name>(?<a>\d+)\.(?<b>\d+)\.(?<c>\d+)(-deck\.(?<d>\d+))?)"')
    if(!$match.Success){throw "No $Channel version in update_version.h"}
    $g=$match.Groups
    $revision=if($g['d'].Success){$g['d'].Value}else{'0'}
    $numbers=$g['a'].Value,$g['b'].Value,$g['c'].Value,$revision -join ','
    $name=$g['name'].Value
    $file=Join-Path $out "version-$Channel.rc"
    [IO.File]::WriteAllText($file,@"
1 VERSIONINFO
FILEVERSION $numbers
PRODUCTVERSION $numbers
FILEFLAGSMASK 0x3fL
FILEOS 0x40004L
FILETYPE 2
BEGIN
  BLOCK "StringFileInfo"
  BEGIN
    BLOCK "040904b0"
    BEGIN
      VALUE "CompanyName", "Faga250885"
      VALUE "FileDescription", "FF8 Reborn renderer for FINAL FANTASY VIII Remastered"
      VALUE "FileVersion", "$name"
      VALUE "InternalName", "FF8-Reborn-$Channel"
      VALUE "OriginalFilename", "libvgmstream.dll"
      VALUE "ProductName", "FF8 Reborn"
      VALUE "ProductVersion", "$name"
      VALUE "Comments", "https://github.com/Faga250885/FF8-Reborn"
    END
  END
  BLOCK "VarFileInfo"
  BEGIN
    VALUE "Translation", 0x409, 1200
  END
END
"@,[Text.Encoding]::ASCII)
    return $file
}
$dll=Join-Path $out 'libvgmstream.dll'
$info=Write-VersionInfo 'windows'
& $Zig c++ -target x86-windows-gnu -std=c++17 -O2 -s "-I$headers" -DGEO_NATIVE_CAPTURE -DGEO_DIRECT_RENDERER -shared (Join-Path $src 'geometry.cpp') (Join-Path $src 'libvgmstream_proxy.def') $info -o $dll -lopengl32 -lgdi32 -luser32 -lcomctl32 -lshell32 -lwinhttp -ladvapi32
if($LASTEXITCODE){throw 'Renderer build failed.'}
$hash=(Get-FileHash -LiteralPath $dll -Algorithm SHA256).Hash
$package=Join-Path $out 'Paquete.cs'
[IO.File]::WriteAllText($package,'internal static class Paquete { internal const string Firma="'+$hash+'"; }')
$payload=Join-Path $out 'mod.gz'
$file=[IO.File]::Create($payload)
try {
    $zip=[IO.Compression.GZipStream]::new($file,[IO.Compression.CompressionMode]::Compress)
    try {
        $inputDll=[IO.File]::OpenRead($dll)
        try{$inputDll.CopyTo($zip)}finally{$inputDll.Dispose()}
    }finally{$zip.Dispose()}
}finally{$file.Dispose()}
$exe=Join-Path $out 'FF8-Reborn-Setup.exe'
$compiler=Join-Path $env:WINDIR 'Microsoft.NET/Framework/v4.0.30319/csc.exe'
$sources='Instalador.cs','Portada.cs'|ForEach-Object{Join-Path $installer $_}
$atlas=Join-Path $installer 'Atlas.jpg'
$pixelFont=Join-Path $installer 'FF8Menu.ttf'
& $compiler /nologo /target:winexe /platform:anycpu /optimize+ /codepage:65001 /r:System.Windows.Forms.dll /r:System.Drawing.dll "/resource:$payload,mod.gz" "/resource:$atlas,atlas.jpg" "/resource:$pixelFont,FF8Menu.ttf" "/out:$exe" @sources $package
if($LASTEXITCODE){throw 'Installer build failed.'}
$deckDir=(New-Item -ItemType Directory -Force -Path (Join-Path $out 'deck')).FullName
$deckDll=Join-Path $deckDir 'libvgmstream.dll'
$deckInfo=Write-VersionInfo 'deck'
& $Zig c++ -target x86-windows-gnu -march=znver2 -ffp-contract=off -std=c++17 -O2 -s "-I$headers" -DGEO_NATIVE_CAPTURE -DGEO_STEAM_DECK -shared (Join-Path $src 'geometry.cpp') (Join-Path $src 'libvgmstream_proxy.def') $deckInfo -o $deckDll -lopengl32 -lgdi32 -luser32 -lcomctl32 -lshell32 -lwinhttp -ladvapi32
if($LASTEXITCODE){throw 'Steam Deck renderer build failed.'}
& (Join-Path $installer 'package-deck.ps1') -Renderer $deckDll -Output (Join-Path $out 'FF8-Reborn-Deck.pyz') -Zig $Zig
& (Join-Path $installer 'prepare-updates.ps1')
Write-Output $exe
