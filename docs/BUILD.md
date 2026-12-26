# Building the installers

Players can use the ready-made installer in [Releases](https://github.com/Faga250885/FF8-Reborn/releases). For a local build, use Windows, PowerShell, a Zig C++ toolchain capable of targeting 32-bit Windows with Clang's `#embed` extension, GLEW headers and the .NET Framework 4.x C# compiler. The published build uses the Zig 0.17.0 development toolchain.

From the repository root, point the script to the include directory containing `GL/glew.h`.

```powershell
.\build.ps1 -GlewInclude 'C:\deps\glew\include' -Zig 'C:\tools\zig\zig.exe'
```

The outputs are `dist/FF8-Reborn-Setup.exe` for Windows, `dist/FF8-Reborn-Deck-Setup` for the SteamOS desktop and `dist/FF8-Reborn-Deck.pyz` for the Linux command line. The SteamOS executable is a static x86-64 Linux launcher with the Python installer archive appended. It opens the bundled installer with the system Python and displays Zenity dialogs. The SteamOS packages embed `dist/deck/libvgmstream.dll`, compiled with `GEO_STEAM_DECK` for Proton. The Windows installer embeds the standard renderer. The original game, Steamworks runtime and original audio library come from the user's Steam installation.

The renderer and filter are in `src/`. The setup window and installation checks are in `installer/`. On the Steam edition, ownership is checked using the game's initialized Steam session; the GOG edition, recognized by its engine, has no DRM and is not asked. [Steamworks ownership API](https://partner.steamgames.com/doc/api/ISteamApps#GetAppOwner).

## Renderer builds

Both channels use the direct renderer and the engine-rate code in `src/engine_rate.h` and `src/engine_battle.h`. The Windows renderer is built with `-DGEO_NATIVE_CAPTURE -DGEO_DIRECT_RENDERER`; the Steam Deck renderer with `-DGEO_NATIVE_CAPTURE -DGEO_STEAM_DECK -march=znver2 -ffp-contract=off`. The 60 FPS option runs the game's own loops at 60 ticks per second on the EFIGS engine. To log its statistics once per second, create an empty file named `FF8_geometry_engine60_stats.enabled` next to `FFVIII.exe`.

Other diagnostic markers, each read once when the game starts: `FF8_geometry_nofx.enabled` leaves spell effects at the engine's 15 steps per second, `FF8_geometry_noweapon.enabled` and `FF8_geometry_noextras.enabled` leave weapons or extra battle models out of the in-between frames, and `FF8_geometry_ring.enabled` keeps the last presented frames in memory and writes them to `FF8_ring_*.bin` when a file named `FF8_ring_dump` appears. A file named `FF8_geometry_engine60.enabled` containing three numbers (field, world map and battle stages, `3 2 2` for the shipped behaviour and `0 0 0` to turn the engine route off) fixes the stages for a test and overrides the menu.

## Publish an in-game update

1. Set the channel's release tag and increase its build number in `src/update_version.h`. Windows uses stable tags such as `v1.7.1`. Steam Deck uses tags such as `v1.7.1-deck.1`. Each channel compares its own build numbers.
2. Run the build script. It creates the regular installers, a renderer for each channel and two small feeds in `dist/updates/`.
3. Upload the installer and the matching `FF8-Reborn-windows.dll` or `FF8-Reborn-deck.dll` to the release for that exact tag. Keep published assets immutable. Verify their SHA-256 digests against the build.
4. After the assets are downloadable, copy the matching `windows.txt` or `deck.txt` from `dist/updates/` into `updates/` and publish it on `main`.
5. Before announcing the in-game update, fetch the public feed from the same URL as the installed mod and compare its build, tag and SHA-256 with the published renderer. GitHub can serve a cached copy of the previous feed for several minutes after the push. Check again if the previous build is still listed. [Steam Deck feed](https://raw.githubusercontent.com/Faga250885/FF8-Reborn/main/updates/deck.txt) · [Windows feed](https://raw.githubusercontent.com/Faga250885/FF8-Reborn/main/updates/windows.txt).

Starting with Windows 1.4.2 and Steam Deck 1.4.0-deck.8, the renderer reads the platform's release feed once at startup. The menu also supports a manual check. Choosing **Download update** starts the renderer download. The mod verifies the SHA-256 digest, platform and build, writes the renderer alongside the installed base, then atomically selects it for the next launch. The installed base verifies the selection again before loading it. An installer is still required for releases that change the bootstrap format.

## Publish the HD texture pack

The optional textures are not part of the installer. The menu row **Display → HD textures** downloads them from a release of their own, so a new mod version does not make anyone download them again.

1. Build the six pack files (`FF8_texhd.idx`, `FF8_texhd.dat`, `FF8_texhd_parts.idx`, `FF8_texhd_parts.dat`, `FF8_texbg.idx`, `FF8_texbg.dat`) and put them in one folder.
2. Run `installer/prepare-textures.ps1 -Source <folder> -Number <n>`. It cuts the files into 32 MiB pieces in `dist/textures-<n>/` and writes the list `dist/updates/textures.txt`: the pack number, the piece size, each file's size and the SHA-256 of every piece.
3. Create the release `textures-<n>` and upload every piece to it. Keep published pieces immutable: a changed pack gets the next number and a new release. From 1.6.1 on, a game that already has an older pack shows **Download update** on the row; it copies the pieces whose SHA-256 its files already hold and downloads only the others, and keeps using the old pack until the new one is whole.
4. After the pieces are downloadable, copy `dist/updates/textures2.txt` to `updates/textures2.txt` and publish it on `main`. The mod reads it from `raw.githubusercontent.com` and the pieces from the release named in it.

The download keeps its place in `FF8_texhd.download` next to the game and the unfinished files in `*.part`. When the last piece is verified the files take their final names and `FF8_texhd.txt` records the installed pack number. `[Display] HDTextures=0` in `FF8-Horizonte.ini` turns the installed pack off. Uninstalling the mod removes all of these files.

To test without GitHub, build with `-DGEO_TEXTURE_TEST_ORIGIN`: that build reads the list and the pieces over plain HTTP from `127.0.0.1` on the port in the environment variable `FF8_TEXTURE_TEST_PORT`, at the same paths. Never ship that build.

## Troubleshooting a Steam Deck black flash

For a pre-display trace of battle interpolation, close FFVIII and create an empty file named `FF8_geometry_output_probe.enabled` next to `FFVIII.exe`. With **30 FPS** selected, the Deck renderer samples small regions of completed battle frames before presentation. Reproduce the flash, close FFVIII and look for `Deck dark output` in `FF8_geometry.log`. Each entry identifies the scene, tick and drawing pass. Gamescope and the physical display process the image after this point. Remove the marker after testing to disable sampling.

## Steam Deck regression tests

The Deck DLL targets the Zen 2 CPU in both Deck models and disables floating-point contraction to preserve the camera calculations. To run the regression tests, open PowerShell at the repository root and set `$GlewInclude` to the GLEW include directory used for the renderer build.

```powershell
$libs = '-lopengl32','-lgdi32','-luser32','-lcomctl32','-lwinhttp','-ladvapi32'
foreach ($file in Get-ChildItem tests -Filter '*.cpp') {
    $test = $file.BaseName
    $defines = @('-DGEO_STEAM_DECK')
    if ($test -notin 'transfer_meter','texture_download') { $defines += '-DGEO_NATIVE_CAPTURE' }
    zig c++ -target x86-windows-gnu -march=znver2 -ffp-contract=off -std=c++17 -O2 -UNDEBUG @defines "-I$GlewInclude" $file.FullName -o "dist/$test.exe" @libs
    if ($LASTEXITCODE) { throw "$test build failed" }
    & "./dist/$test.exe"
    if ($LASTEXITCODE) { throw "$test failed" }
}
foreach ($test in 'frame_rate_settings','motion_settings') {
    zig c++ -target x86-windows-gnu -std=c++17 -O2 -UNDEBUG -DGEO_DIRECT_RENDERER "-I$GlewInclude" "tests/$test.cpp" -o "dist/windows-$test.exe" @libs
    if ($LASTEXITCODE) { throw "Windows $test build failed" }
    & "./dist/windows-$test.exe"
    if ($LASTEXITCODE) { throw "Windows $test failed" }
}
```

## Verify the downloaded installer

Download the installer and the accompanying SHA256SUMS.txt from the same release. In PowerShell, run the following in the download folder and compare the resulting hash with the entry for FF8-Reborn-Setup.exe.

~~~powershell
Get-FileHash .\FF8-Reborn-Setup.exe -Algorithm SHA256
~~~
