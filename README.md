# FF8 Reborn

**[Download for Windows](https://github.com/Faga250885/FF8-Reborn/releases/latest/download/FF8-Reborn-Setup.exe)** · **[Download for Steam Deck](https://github.com/Faga250885/FF8-Reborn/releases/download/v1.9.2-deck.1/FF8-Reborn-Deck-Setup)** · [Leer en español](README.es.md) · [Screenshot gallery](docs/GALLERY.md)

> [!IMPORTANT]
> **Version 1.5: the game engine runs at 60 FPS.** FF8 Reborn no longer generates in-between frames. It now makes FINAL FANTASY VIII's own engine advance and draw 60 times per second in towns, on the world map and in battle. For stability, this version offers **Original**, **30 FPS** or **60 FPS**; a 120 FPS version will follow. [How it works and why it is better](#the-engine-at-60-fps)

> [!NOTE]
> **Steam Deck.** Version 1.9.2-deck.1 carries the same 60 FPS engine. It was built and tested with the Deck renderer on a Windows PC; earlier 1.7 versions have been played on a physical Deck. 60 FPS is the default there too, and the frame rate you choose never changes by itself. In a scene the console cannot hold at 60, the game slows down slightly; choose 30 FPS if you notice it. Use **Display → Check for updates** and restart the game to get the [Deck update](https://github.com/Faga250885/FF8-Reborn/releases/tag/v1.9.2-deck.1).

FF8 Reborn is a free visual mod for **FINAL FANTASY VIII Remastered** on Steam. It runs the game engine itself at 60 FPS on Windows and Steam Deck, with no generated frames, or leaves the original frame rate. Widen the view in battle and on the world map, and tune the way character models blend into prerendered backgrounds. Change the settings while playing.

**All six Steam game languages are supported.** The Reborn menu and its on-screen notices automatically follow the Steam launcher's language selection. [English, Español, Français, Deutsch, Italiano and 日本語](docs/GALLERY.md#menu-languages)

If F8 is unavailable in an older build when playing in Japanese, run the current installer to update.

**In active development.** Found a bug? Open **Display → Report a bug** in the mod menu. Describe where it happened and optionally include a session log. You can also [open a GitHub issue](https://github.com/Faga250885/FF8-Reborn/issues/new?template=bug.yml).

## Gameplay video

The original game, then the mod, then both side by side: the engine at 60 FPS, HD textures, widescreen, the live menu and the HD backgrounds.

[![FF8 Reborn 1.7.1: the original game next to the mod on the world map](docs/images/video-1.7.1.jpg)](https://youtu.be/-xoelaHA7Yk)

[Watch on YouTube](https://youtu.be/-xoelaHA7Yk) · [Download the video (MP4, 1080p at 60 FPS, 3:12)](https://github.com/Faga250885/FF8-Reborn/releases/download/v1.7.1/FF8-Reborn-video.mp4)

## The in-game menu

Open the menu with **F8** or **Select + Start** and adjust settings while you play. The active section stays highlighted, and the pointing hand navigates the settings and the sections above. Click any image to open it at full size.

[![The Reborn menu cycling through all six game languages](docs/images/menu-languages.gif)](docs/GALLERY.md#menu-languages)

[Open the individual in-game screenshots at full size](docs/GALLERY.md#menu-languages)

**Display**

[![Display settings with the new classic menu](docs/images/settings-display.png)](docs/images/settings-display.png)

**Screen filter**

[![Screen filter settings with the new classic menu](docs/images/settings-filter.png)](docs/images/settings-filter.png)

**Menu settings**

[![Menu size and controller shortcut settings](docs/images/settings-menu-size.png)](docs/images/settings-menu-size.png)

These previews use the current mod renderer over a captured game scene. See the [installer](#install-and-play) and the [update notification and in-game update screens](docs/GALLERY.md#settings-menu) for more images.

## The engine at 60 FPS

**What the mod did up to version 1.4.** The game advanced at its own pace: 30 ticks per second in towns and on the world map, 15 in battle. The mod recorded each frame's draw calls and drew them again between two game frames with the vertices at in-between positions. That is frame generation by geometry interpolation: the game did not produce the in-between images. It required matching the vertices of one frame to those of the next, comparing the result with the game's own picture, and showing the original frame whenever something did not line up. It also had to wait for the next frame before it could interpolate, which added one tick of delay.

**What it does from version 1.5.** The Remastered engine is the 2013 PC executable translated to native functions inside `FFVIII_EFIGS.dll`. The mod hooks that engine's loops and makes them advance 60 times per second. In towns, on the world map and in battle, the 3D scenery and models of every frame are drawn by the game. The two exceptions, spell effects and Triple Triad, are explained below.

| Scene | Up to 1.4 | From 1.5 |
| --- | --- | --- |
| Towns | 30 ticks per second plus frames interpolated by the mod. | The game loop runs at 60 ticks per second on a high-resolution timer (the original limiter waits in whole milliseconds and cannot hold 16.7 ms). Scene scripts keep their 30-per-second cadence. On each tick, movement and animation advance by half as much, and the engine builds the pose by blending the two neighbouring keyframes. |
| World map | 30 ticks per second plus frames interpolated by the mod. | The loop runs at 60. Position, heading and camera advance by half on each tick and the remainder carries over. Roaming objects, animated textures and the step counter that drives encounters run on every other tick, so game speed and encounter rate are unchanged. |
| Battles | 15 ticks per second plus frames interpolated by the mod. | Logic stays at 15 ticks per second, so turn gauges, damage, input windows and animation length are the original ones. Between two ticks the engine draws the stage and every model (party, enemies, GFs and extra models) three more times, with the camera, each actor's matrix and its bones at in-between values. Camera cuts are detected and never blended. |
| Battle entry | Swirl and sweep at 30. | The swirl and the sweep advance at 60 in half steps, and the loading screen is presented at 60 instead of 15. |
| Triple Triad | 15 ticks per second plus frames interpolated by the mod. | The minigame already draws 60 frames per second by itself, so the mod shows those frames as they are. |
| Game menus | Between 50 and 60 FPS, evened out to 60 by the mod. | The game draws them at its own pace: between 55 and 60 FPS once a menu is open, and somewhat lower during the second in which it opens or closes. |
| Movies | Original timing. | Original timing. |

**One exception: spell effects.** Flames, sparks and other battle effects are 2D polygons the engine creates once per logic tick, 15 times per second. So that they do not stand out next to models moving at 60, the mod finds them in the engine's draw list, pairs each piece with the one from the previous tick and places it at in-between positions. Pieces that share an edge form one surface, such as a wave, a sheet of ice or a fan of light, and every corner of it has to go to a single place or the surface would open along the seam. A piece with no pair, or whose pair disagrees with its neighbours, is carried by those neighbours; a surface with too little agreement keeps the engine's own step, whole. Together with Triple Triad, this is the only part of the picture whose position the mod computes. The battle HUD and menus are drawn as they are on every frame, in widescreen and in 4:3.

**Why this is better than frame generation.**

- Every 3D frame is drawn by the engine from its own state. The typical failures of matching two frames are gone: stretched triangles, a flickering HUD, and frames held back when validation failed.
- In towns and on the world map every frame is a real step of the game, so nothing waits for the next frame and the tick of delay that interpolation added is gone. In battle the in-between poses are still computed between the previous logic tick and the current one.
- It does not cost more. On a Ryzen 5 7600X with an RTX 5070 at 1280 × 720, the same 87-second route used about the same CPU, GPU and power as version 1.4.35 at 60 FPS (roughly 30 W in both). Drawing a battle again between two ticks takes 0.5 to 2.7 ms, and placing the spell effects takes 0.2 ms on average.
- The cadence holds. Those tests measured 60 frames per second in towns and on the world map, and between 55 and 60 in each second of battle, including while a battle loads. The exception is the heaviest moment of two summons, described under Known limits.

**Why 60 and not yet 120.** 60 is exactly twice the pace of towns and the world map and four times the pace of battles, and it is the rate we have been able to verify across the game. The 120 FPS option of earlier versions depended on frame generation and is retired with it. A 120 FPS version built on this same method is on hold for now.

**If the system cannot hold 60.** With the engine at 60, a frame that takes longer than 16.7 ms would slow the game down. In battle, a moment that does not fit, such as an effect of more than a thousand pieces that the engine draws anew for every frame, is shown in half as many frames while it lasts: 30 per second, each one drawn by the engine, with the battle at its normal speed. It returns to 60 a quarter of a second after the frames fit again. Beyond that, the frame rate you chose is kept. On a system that cannot reach 60, on a 50 Hz display or with a 40 FPS cap on Steam Deck, towns, the world map and battles run slower; choose 30 FPS or Original in F8.

**Japanese edition.** The 60 FPS engine works the same with `FFVIII_JP.dll` as with `FFVIII_EFIGS.dll` (English, Spanish, French, German and Italian). The interpolation of the previous versions has been removed from the mod.

**Known limits.** On the test PC, the storm of Quezacotl (2 to 4 seconds) and the arrival of Doomtrain (about 6 seconds) draw more than a thousand pieces per frame and are shown at 30 frames per second, then return to 60. Some summon and spell effects were made for the 4:3 picture. In widescreen, Siren's wave and light shafts or Shiva's field of ice end where the 4:3 picture ended, as in earlier versions. Triple Triad keeps its 4:3 board between side bars.

## What is new in version 1.9.2 (Windows) and 1.9.2-deck.1 (Steam Deck)

- **Trains reach the edge of the screen.** In widescreen, trains on the world map vanished before leaving the picture, where a 4:3 screen would end. They now stay whole up to the real edge. Cars and other world map vehicles get the same fix.
- **Detailed characters on the world map (experimental, off by default).** Squall, in his usual clothes or in uniform, Zell and Selphie can use the models they have in towns. Turn it on in **F8 → Display → World map characters → Experimental**; it changes at once. The models come from your own copy of the game.

## What is new in version 1.9.1 (Windows) and 1.9.1-deck.1 (Steam Deck)

- **Boss battles no longer go black.** At 30 or 60 FPS, battles with very large models could show only the menus on a black screen while the fight went on. It happened with X-ATM092 in Dollet, and could also happen with BGH251F2 and in the final battle.
- **HD backgrounds fixed in 82 places.** In Dollet, the Lunar Base, the Garden bridge and others, part of the scenery had been made from the sky behind it and looked blurry. If you have the HD textures, choose **F8 → Display → HD textures → Download update** (about 1 GB, optional).
- **Smooth movement and the right-stick camera are now on by default.** This applies to **Smooth Field Animations** and **World map camera**. If you had already changed either one, your choice stays. Neither is available in the Japanese edition.
- **Easier F8 menu.** Left and right on the top tabs change the section at once, and Down goes straight to its options.

## What is new in version 1.9.0 (Windows) and 1.9.0-deck.1 (Steam Deck)

- **A modern camera on the world map.** On foot, the right stick turns the camera freely and looks from overhead or up at the sky. L2 (LT) brings it closer and R2 (RT) takes it farther.
- **It has a body.** The camera does not go through the ground or the mountains: over a slope it looks from higher, and in front of a wall it moves closer to Squall. It moves and returns smoothly, without shaking.

It is off by default: choose **F8 → Display → World map camera → Right stick**. While it is on, R2 zooms instead of switching between the near and far views. Vehicles are meant to keep the original camera. Not available in the Japanese edition.

## What is new in version 1.8.1 (Windows) and 1.8.1-deck.1 (Steam Deck)

- **Walk at any angle on the world map.** Squall now follows the left stick in every direction on foot, instead of only eight. It comes with **F8 → Display → Smooth Field Animations**, which is off by default. Keyboard and D-pad control stay the same. Not available in the Japanese edition.
- **No more triangles flashing in the world map sky.** With the camera close to the ground, large pieces of terrain could cover the sky for a single frame. This was a fault of the original game.
- **Steadier battles.** A check the mod makes every second during battles no longer waits for the graphics card, a pause that could cause small stutters.

Thanks to [dafepro](https://github.com/dafepro), who wrote the battle change and the analog movement in towns that we carried over to the world map.

## What is new in version 1.8.0 (Windows) and 1.8.0-deck.1 (Steam Deck)

- **Cheats (new section in F8).** **Draw up to 100** stocks a spell up to 100 with one successful Draw, and **More AP for GFs** gives them 2 or 4 times the AP after each battle. Both are **off by default** and are not available in the Japanese edition.
- **Frame rate per zone (experimental).** In **F8 → Display**, towns, the world map and battles can each have their own frame rate. If the world map runs in slow motion on your PC, set only that one to 30 FPS. By default all three follow the general setting, and the mod never changes them by itself.
- **Lighter HD backgrounds.** The mod reads them in fewer steps and remembers the last four rooms, so preparing each image took about half the time in our test. Checking the terrain at the edges of the widescreen world map also takes less work.
- **Characters in towns at 60 FPS.** Fixed animation steps and character contacts left over from before a pause or a reload.

Thanks to [dafepro](https://github.com/dafepro), who wrote the background and character changes and the code the cheats are based on.

## What is new in version 1.7.9 (Windows) and 1.7.9-deck.1 (Steam Deck)

- **Smooth Field Animations (new option).** Smooths starts, stops and turns, and lets the left stick steer between the eight usual directions. It is **off by default**: turn it on in **F8 → Display**. It needs 60 FPS and is not available in the Japanese edition.
- **Menus in widescreen.** Pages keep their size when you open a submenu, the cursor and the learning ability stay aligned with their list, and the **PLAY** label no longer splits.
- **File details.** The mod's DLL now shows its author and version in Windows.

Thanks to [dafepro](https://github.com/dafepro), who wrote the animations and the menu fixes.

## What is new in version 1.7.8 (Windows) and 1.7.8-deck.1 (Steam Deck)

- **Characters in towns.** At 60 FPS, people moved by a scene could walk and run at twice their speed. They now move at the original pace.
- **Dialogue.** A quick press of the confirm button could be ignored at 60 FPS. It now always counts.
- **Train rides.** The train and the camera jumped against each other at 60 FPS. The ride is now smooth.
- **Menus in widescreen.** The page no longer shifts when you move the cursor.
- **Smaller fixes.** The HD background keeps its quality while a scene fades out, and terrain no longer disappears at the edges of the widescreen world map.

Thanks to [dafepro](https://github.com/dafepro), who wrote all of these fixes. In the Japanese edition, the character and dialogue fixes are not available yet.

## What is new in version 1.7.7 (Windows) and 1.7.7-deck.1 (Steam Deck)

- **Random battles.** At 60 FPS the game checked for a random battle twice as often as it should, so there were too many of them on the world map, in towns and in dungeons. They now appear at the original rate.
- **A message when Steam keeps the mod off (Windows).** On Steam the mod only works with the account that bought the game. If the account is another one, or Steam does not respond, it now says so instead of staying off silently.

## What is new in version 1.7.6 (Windows) and 1.7.6-deck.1 (Steam Deck)

- **Much lighter on some graphics drivers.** On some NVIDIA systems, battles and the world map could stay around 30 FPS. The mod asked the driver for its state hundreds of times per frame; it now remembers most of it.
- **World map in 4:3 windows.** With widescreen on and a 4:3 window such as 800×600, the world map took a slower path. It no longer does.
- **Smoke and dust in battle.** Neighbouring puffs, such as the dust at Zell's feet, no longer jump towards each other.
- **Character animations.** Animations that advance by odd steps, or backwards, could play too fast at 60 FPS in towns. They now keep their speed.
- **Steam Deck installer.** If it asks for the game's location, you can choose the library, any folder inside it or the root of the microSD card.

## What is new in version 1.7.5 (Windows) and 1.7.5-deck.1 (Steam Deck)

- **The frame rate you choose stays.** The mod could switch from 60 FPS to the game's own rate after a few seconds below 60. That switch has been removed: only you change it, in **Display → Frame rate**. Where a system cannot reach 60, the game now runs slower instead; choose 30 FPS there.
- **60 FPS on Steam Deck is no longer marked experimental**, and it is the default when no frame rate was saved.
- **Update check every 30 minutes.** The mod looked for a new version only when the game started. It now looks again every half hour while you play, without interrupting. When there is one, the notice and the Chocobo call appear, and repeat every half hour until you download it.

## What is new in version 1.7.4 (Windows) and 1.7.4-deck.1 (Steam Deck)

- **Lighter battles, mainly on Steam Deck.** 1.7.3 could still stay at 30 FPS in battle with 60 selected. The mod checked the game's memory hundreds of times per frame, and drew every frame an extra time to compare it. It now asks about twenty times, and compares one frame a second once the battle is under way.
- **Portraits in the wide menus.** Some portraits in GF and Switch were drawn too wide or out of place.
- **Battle times in the log.** A report now shows what each battle frame spends its time on.

## What is new in version 1.7.3 (Windows) and 1.7.3-deck.1 (Steam Deck)

- **Battles no longer slow down when the characters appear.** The mod asked the graphics driver for its state many times per model, which some systems answer slowly. It now keeps that state itself.
- **The old frame interpolation is gone.** Since version 1.5 the engine draws every frame. The code of the previous method has been removed.
- **Japanese edition on the 60 FPS engine.** `FFVIII_JP.dll` now runs at a real 60 FPS like the other languages, and its widescreen menus and battle panels are laid out correctly.

## What is new in version 1.7.2 (Windows)

- **30 FPS option and separate menu widths.** **Display → Frame rate** adds **30 FPS**. **Battle menus** and **General menus** each choose between **Widescreen** and **Original (4:3)**.
- **The GOG edition is supported.** Setup installs the mod on **FINAL FANTASY VIII - REMASTERED** 1.0.3 from GOG with the same features as on Steam. [GOG for Windows](#gog-for-windows).
- **Safer start of battles.** The checks added for the crash on Steam Deck are also in the Windows version.

## What is new on Steam Deck 1.7.2-deck.4

- **30 FPS is back, and recommended on the Deck.** **Display → Frame rate** offers **Original**, **30 FPS** and **60 FPS**. At 30 the engine draws battles twice as often as the original and leaves towns and the world map at their own 30. It is the default on a Deck where no frame rate was saved. 60 FPS stays available as experimental.
- **Two separate menu switches.** **Battle menus** and **General menus** each choose between **Widescreen** and **Original (4:3)**.
- **The crash at the start of battles is confirmed fixed** on a physical Deck since 1.7.2-deck.3.

## What is new on Steam Deck 1.7.2-deck.3

- **The real cause of the crash at the start of battles.** 1.7.2-deck.2 did not fix it. The engine keeps its stack in a kind of memory that SteamOS describes differently from Windows; the mod took it for read-only and silently skipped writing there, so the engine received a wrong value. The mod now recognizes that memory. The crash was reproduced on Windows by describing the memory as SteamOS does, and no longer happens; it still has to be confirmed on a physical Deck.
- **The change to a battle stays in widescreen.** One corner without a valid position made the mod give up the whole frame and show it in 4:3. Now only that piece is left out.

## What is new on Steam Deck 1.7.2-deck.2

- **First attempt at the crash when a battle starts** (completed in 1.7.2-deck.3). A player's report showed the cause: as the battle began, the mod asked the engine for an in-between frame while the engine's display data was not usable yet. The mod now checks that data first and skips the frame. The crash was reproduced on a Windows PC with the Deck renderer and no longer happens there; it still has to be confirmed on a physical Deck.
- **No frame rate change between scenes.** The check that returns a slow scene to the game's own rate no longer acts during the change from the map to a battle.

## What is new on Steam Deck 1.7.2-deck.1

- **Report a bug works on the Deck.** The row used to open a form in a browser, which Game Mode does not have. **Display → Report a bug** now sends this session's log and the previous one straight from the game, and shows **Sending…**, **Sent** or **Not sent**.
- **A crash leaves a note.** If the game closes with an error, the log records what failed and where. Some Decks close when a battle starts: after that happens, open the game again and choose **Report a bug**, so the cause can be found and fixed. Fixed in 1.7.2-deck.3.

## What is new in version 1.7.1

- **HD backgrounds have their own switch.** **Display → HD backgrounds** turns the sharp pre-rendered backgrounds on or off, and **Display → HD textures** does the same for the 3D textures. Each works without the other and both change at once. They come from the same download.

## What is new in version 1.7.0

- **Sharp pre-rendered backgrounds.** The backgrounds of every town, room and road (848 fields) are now part of the HD textures, at four times their size. The mod knows which field the game is in, reads that field's picture from the game's own files and recognises each page of the background by its drawing, whatever colours the game gives it: skies that move, lamps that flicker and scenes the story lights differently keep their colours and their motion, with the sharp detail on top. The game paints backgrounds on a 320 × 240 canvas of its own; the mod enlarges that canvas four times while the HD textures are on, so the detail reaches the screen.
- **HD texture pack 3.** The pack is now 4.4 GB. If you already have it, **Display → HD textures → Download update** fetches only the backgrounds, about 1.7 GB, while the game keeps using the pack it has. The row still turns everything on or off at once.
- **Tested in few places.** The backgrounds were generated for the whole game but checked in the game only at the Missile Base and Ultimecia Castle, at 2560 × 1440. If a place shows blurry or mismatched pieces, please report which one.

## What is new in version 1.6.2

- **The HD textures switch at once.** Turning **Display → HD textures** on or off now shows when you close the menu, in the middle of a battle or an area. Before, the change only appeared when the game loaded another area or battle. The first time the pack is downloaded, the textures still appear as the game loads the next area.

## What is new in version 1.6.1

- **Even detail on the ground.** With the HD textures, sharp pieces no longer sit next to blurry ones. Small textures with a palette of their own (roads, rails, shadows, the party on the world map) are now replaced too; the far ground of the world map comes from the same cells as the near ground; every ground tile of a family (sand, grass, earth, rock) carries the grain of its most detailed tile, with colour and shapes unchanged; battle stages no longer show lines where sky or floor repeat; and the world map globe uses the sharp map.
- **HD texture pack 2.** If you already have the pack, the row shows **Display → HD textures → Download update**: it fetches only what changed, about 0.6 GB, while the game keeps using the pack it has.
- **The game's speed-up works with 60 FPS on.** The three-times-faster mode (the left stick button, F3 on a keyboard) did nothing while the engine ran at 60. It now runs three times as fast everywhere and returns to 60 FPS when switched off.
- **Steady world map camera.** At 60 FPS the camera rose and dropped again and again while walking. It now moves at the game's own speed and stays low while you walk.
- **Renzokuken bar at 60 FPS.** The light crossing the trigger bar moves on every frame. The timing of the button is unchanged.
- **Full-screen world map.** It keeps the mod's own painting with the HD textures on.

## What is new in version 1.6

- **HD textures as an optional download (Windows 1.6.0 and Steam Deck 1.6.0-deck.1).** **Display → HD textures → Download** fetches a 2.7 GB pack from GitHub with sharper textures for the game's 3D: all 163 battle stages, enemies, bosses, GFs, spells, characters and weapons, the world map terrain and the 3D characters in towns. The textures were enlarged four times with AI (Real-ESRGAN) from the game's own and corrected so that, reduced again, they give back the original.
- **While you play.** The download runs in the background and the row shows its progress. **Enter** or **A** pauses and resumes it; if you close the game it continues from where it stopped the next time. Every piece is checked with SHA-256 before it is kept. When it finishes, the textures turn on without a restart, as the game loads new areas.
- **On or Off.** With the pack installed, the same row turns the HD textures on or off without a restart. Without the pack the game plays exactly as before.
- **What does not change.** Pre-rendered backgrounds in towns and interiors, movies and menus stay as they were. The animated sea on the world map and a few stray textures keep the original.

## What is new in version 1.5

- **The 60 FPS engine replaces frame generation (Windows 1.5.0 and Steam Deck 1.5.0-deck.1).** **Display → Frame rate** offers **Original** or **60 FPS**. At 60 FPS the game engine itself runs at that rate. [Technical explanation](#the-engine-at-60-fps)
- **Saved settings.** A saved 30, 90, 120 or Auto becomes 60 FPS. A saved **Original** is kept.
- **Battle models at 60.** The party, enemies, GFs and extra models such as Angelo are drawn on every frame with in-between poses computed by the engine.
- **Smoother spell effects.** The pieces of each effect are placed at in-between positions between two logic ticks.
- **Battle entry.** The counter no longer drops to 15 FPS while a battle loads. The flash of world-map encounters fills the width in widescreen.
- **Pace protection.** A moment of battle too heavy for 60 FPS is shown at 30 while it lasts and returns to 60 by itself. If the system or the display cannot hold 60 FPS at all, the mod returns to the game's own frame rate in that kind of scene instead of slowing the game down.
- **One renderer on Windows and Steam Deck.** Windows now uses the direct renderer the Deck already used.
- **Installers.** The Windows and Steam Deck installers recognize every published version and update over any of them.

Tested on Windows in widescreen with the limit breaks of Squall (Renzokuken), Zell (Duel), Irvine (Shot), Rinoa (Combine) and Seifer (No Mercy), the menu of Selphie's Slot, Holy, Flare, Meteor, Ultima, Apocalypse and Thundaga, and all 16 GFs; and in 4:3 with a world-map battle, Renzokuken, Shiva, the game menus and a Triple Triad match. The Deck build ran a summon, a limit break, a world-map battle and a Triple Triad match with the Deck renderer on a Windows PC. Not tested yet: a physical Steam Deck, the Japanese edition and the vehicles of the world map.

<details>
<summary>Changes in the 1.4 versions, which were based on frame interpolation</summary>

- **Coast, battle camera and gauges (Windows and Steam Deck).** During a world-map turn, the renderer keeps terrain available just beyond the top and bottom of the viewport. If interpolation would expose a hole at the coast, it uses the intact game frame for the remainder of that pair. The battle renderer checks combatant ownership after reconstructing a mesh and skips interpolation across cuts where the stage disappears. The battle gauge samples inside its texture tiles to keep the end cap from bleeding into the fill.

- **Battle transitions and camera motion on Windows.** The entry sweep runs at the selected presentation rate and preserves the widescreen backdrop. When a moving 3D view would open a slim gap along the screen edge, the renderer repairs that area and keeps the rest of the camera motion interpolated. Full-motion videos retain their original timing.
- **Fixed frame-rate choices on Windows.** The former Unlimited setting migrates to Auto. Title screens, menus, results and Triple Triad share the selected presentation cadence.
- **Battle mesh continuity.** Depth-tested textured additive passes now receive the same vertex checks as opaque meshes. When a match would stretch a triangle between actors, the affected mesh keeps its native pose for that tick.
- **Vertical edges during camera transitions.** Windows 1.4.24 checks the top and bottom of the world map and battle arena during interpolation. If an intermediate frame would open a gap, the mod displays the game frame for that interval.
- **Battle camera cuts.** Windows 1.4.23 keeps the original cut between shots during battle intros. Continuous camera movement still interpolates. The mod also checks for small gaps at the bottom of the arena in widescreen.
- **Widescreen transitions and movies.** Scripted encounters keep the outgoing view until the battle canvas arrives. Movie scenes use the native composition for video, models and masks.
- **Widescreen battle HUD.** The countdown lines up with the turn gauges on the right. Shot's ammo counter and timer stay on the right, and Duel's combo list and timer use their respective edges.
- **Widescreen battle menus.** Names stay readable while the Blue Magic list slides between pages. The Windows test run covered all 16 Blue Magic spells and all 8 ammo types.
- **Battle limits and flashes.** Camera moves keep the arena covered when an intermediate frame would expose a seam. Full-screen shatter effects reach the widescreen edges. We checked the battle limits of all eleven playable characters on Windows.
- **Battle widescreen fixes.** The command cursor stays beside its text in timed battles. A charging GF's name, HP panel and gauge stay aligned, and full-screen flashes, distorted overlays and summon backgrounds extend to both edges. [Issue #2](https://github.com/Faga250885/FF8-Reborn/issues/2)
- **Automatic frame rate on Windows.** **Display → Frame rate** offers Auto, Original, 30, 60, 90 and 120 FPS. The 120 FPS target is experimental in both Auto and manual mode.
- **Battle zooms and camera turns.** Windows 1.4.22 interpolates 3D battle geometry using camera depth to prevent stretching caused by perspective in generated frames. Native battle poses and HUD layout are preserved.
- **Full language support.** Windows **v1.4.14** and Steam Deck **v1.4.0-deck.20** localize all three menu sections, filter labels, confirmations and on-screen notices. In Windows testing, F8 opened in all six languages and switching between widescreen and 4:3 took effect live on the world map. [View the language gallery](docs/GALLERY.md#menu-languages)
- **Classic settings menu.** The sections sit across the top, with the active section highlighted. Press Up on the first option to move the hand to the section row, then Left or Right to choose and A or Enter to open. While navigating settings, L1 and R1 switch sections immediately. The controls panel shows directional-pad and button icons.
- **Automatic filter resolution.** Each preset chooses its signal resolution for the current game window. Use Left or Right to adjust it by 5 lines, or Enter / A to return to Auto. The nine percentage sliders move in 10-point steps.
- **Blurred sidebars.** Fixed a thin dark line where the left sidebar met the picture in prerendered fields at 1280×800. The mod now aligns the blur with the edge drawn by the game.
- **In-game updates on Windows and Steam Deck.** FF8 Reborn checks its platform's release channel once when the game starts. When a newer version is available, a matching blue notice appears in the upper left with a short Chocobo call. The call plays once for that version per game session. The notice stays for ten seconds and fades over two. Open **F8** or **Select + Start** to see the installed and available versions. Choose **Download update** when you want to install it.
- **Filters adapt to your game resolution.** The same profile adjusts its sampling and CRT pattern for Steam Deck at 720p/800p, Full HD at 1080p, QHD at 1440p and 4K at 2160p. **Screen filter → Output tuning** shows the active resolution. Each profile also has its own **Motion blur** strength, adjustable from 0% to 100% in steps of 10.
- **Steam Deck performance.** The 30 FPS mode uses native frames in towns and on the world map and interpolates battles. Physical Deck playtests confirmed stable 30 FPS in those scenes. The experimental 60 FPS setting can reach its target on Deck. Turning toward a distant horizon and some battles can still cause drops. Selected rendering optimizations also ship on Windows.
- **Widescreen battles and transitions.** Battle flashes reach both edges even when the game draws the flash in tiles. We verified this during the attack with Rinoa and Angelo in Galbadia. The EXP, items and ability-point pages use the available height and make room for active battle-assist icons. The scene holds its size as you enter Triple Triad. During camera movement, battle interpolation checks for triangles that stretch between separate combatants.

In 66 recorded battle frame pairs, the edge check flagged stretched triangles in 21 pairs with the previous renderer and zero after the change. The new renderer kept 99.1% of the vertices that previously received interpolated motion. The experience and item-results panels were measured in a live battle at 2560 × 1440.

In widescreen mode, both title screens fit the available height. On the black title screen, individually painted flames extend to both sides and fade with the original emblem. The white title background fills the width, and both logos keep their proportions. The memory-card selector and save list use the same proportional layout as the in-game menus.

</details>

## Gameplay features

[![Widescreen, the world map and blurred sidebars](docs/images/features.gif)](docs/GALLERY.md#features)

[See the full-size screenshots and frame-rate measurement](docs/GALLERY.md#features).

The animation was recorded with version 1.4, which still offered a 120 FPS target.

## Steam Deck (SteamOS)

| Frame rate | Towns and world map | Battles |
| --- | --- | --- |
| **Original** | The game draws at its native pace, usually around 30 FPS. | The game draws combat at its native pace, usually around 15 FPS. |
| **30 FPS** | The game draws at its native pace, around 30 FPS. | Logic stays at 15 ticks per second and the engine draws 30 frames per second with one in-between pose. |
| **60 FPS** (default on a new install) | The game engine runs at 60 ticks per second. | Logic stays at 15 ticks per second and the engine draws 60 frames per second with in-between poses. |

The Deck uses the same 60 FPS engine as Windows. [How it works](#the-engine-at-60-fps). Movies keep their native timing. Version 1.9.2-deck.1 was tested with the Deck renderer on Windows; earlier 1.7 versions have been played on a physical Deck. If the console cannot hold 60 FPS, for example with its limit set to 40 FPS, the game runs slower; choose 30 FPS in that case.

### Install or update on Steam Deck

If you have version **1.4.0-deck.1** or later, press **View + Menu → Check for updates → Download update**. When **Update ready** appears, close FFVIII and its launcher, then reopen the game. An existing **Original** selection is preserved; a saved 30 or 60 FPS is kept. For a first install, follow the steps below.

1. Install **FINAL FANTASY VIII Remastered** from Steam. Close the game and its launcher.
2. Switch to Desktop Mode and download [FF8-Reborn-Deck-Setup](https://github.com/Faga250885/FF8-Reborn/releases/download/v1.9.2-deck.1/FF8-Reborn-Deck-Setup).
3. In Dolphin, right-click the downloaded file. Under **Properties → Permissions**, check **Is executable** and click **OK**.
4. Double-click the file and choose **Install**. When it finishes, return to Gaming Mode and launch FFVIII from Steam. Press **View + Menu** together to open the mod settings.

The installer finds registered Steam libraries, including microSD cards. If it asks you to locate a library, choose the folder containing `steamapps`. To remove the mod, close the game, reopen the installer and select **Uninstall**. The graphical installer uses Python 3.8+ and Zenity. A [command-line installer](https://github.com/Faga250885/FF8-Reborn/releases/download/v1.9.2-deck.1/FF8-Reborn-Deck.pyz) is also available.

If a release has just appeared and the menu says **Up to date**, compare **Display → Installed version** with the Deck release linked above. GitHub can take a few minutes to show the new release to the game. Select **Check for updates** again. When the row changes to **Download update**, press **A** again to download it. You can also close FFVIII and choose **Update or repair** in the Desktop Mode installer to update while keeping your settings.

To use just the filters, open the in-game panel with **View + Menu**. Set **Frame rate** to **Original**, **Aspect ratio** to **Original (4:3)** and **Full-screen map** to **Original**, then choose your screen filter.

## GOG for Windows

The mod works on the GOG edition, version 1.0.3 (English, French, German, Italian and Spanish), from 1.7.2 on. Setup finds the installation by itself. When both stores are detected, choose **Steam** or **GOG** at the top of the window. Start the game as usual.

The GOG engine is the same as Steam's except for the save folder and one call to Steam, so every feature is the same. It was tested in the title screen, loading a save, the world map and a battle. The game keeps GOG saves in `Documents\My Games\FINAL FANTASY VIII Remastered\GOG\0\game_data\user\saves`; `.ff8` files from the Steam edition load there.

## Windows requirements

FF8 Reborn has no measured minimum CPU or GPU for 60 FPS yet. With the engine at 60, the system has 16.7 ms per frame. On a Ryzen 5 7600X with an RTX 5070 at 1280 × 720, the work added per battle frame was 0.5 to 2.7 ms to draw the scene again and 0.2 ms on average for spell effects. If your system cannot hold 60 FPS, the game runs slower; choose 30 FPS.

- A Windows PC and **FINAL FANTASY VIII Remastered**: the [Steam edition (app 1026680)](https://store.steampowered.com/app/1026680/FINAL_FANTASY_VIII__REMASTERED/), with the account that owns it, or the [GOG edition](#gog-for-windows).
- The supported Windows build with `FFVIII_EFIGS.dll`. The installer checks the engine and original audio DLL before making changes. The 2013 PC release and the original PlayStation game use different engines.
- On Steam, launch through Steam. At startup, the mod checks the active Steam app, license and account ownership. A borrowed copy or free-weekend session does not activate the mod. The download contains the mod only.
- For 60 FPS, use a display of at least 60 Hz. Below 60 Hz the game runs slower; choose 30 FPS.

## Install and play

1. Install the game from Steam or GOG. Close the game and the FFVIII launcher.
2. Download **[FF8-Reborn-Setup.exe](https://github.com/Faga250885/FF8-Reborn/releases/latest/download/FF8-Reborn-Setup.exe)** from Releases and run it. This single installer contains the mod. You do not need a mod manager or Lossless Scaling.
3. Check **Game folder**. If needed, choose **Browse** and select the game's folder. Steam opens it under **Manage → Browse local files**.
4. Click **Install**. The installer keeps a backup of the original audio DLL.
5. Launch the game from Steam or GOG. Press **F8** or **Select + Start** to open FF8 Reborn.

![FF8 Reborn installer](docs/images/installer.png)

[See the current menu, notifications and update screens](docs/GALLERY.md#settings-menu).

**60 FPS** is the default on a new install, on Windows and Steam Deck. The mod never changes your choice by itself. A saved **Original**, 30 or 60 is kept; 90, 120 or Auto from earlier versions become 60 FPS. You can change it at any time under **Display → Frame rate**; the change applies at once, with no restart.

## What you can change

| Setting | What it does |
| --- | --- |
| Frame rate | Choose **Original**, **30 FPS** or **60 FPS**. The game engine itself runs or draws at that rate; no frames are generated. Animation timing and combat inputs are unchanged. Triple Triad is shown at 60 with either 30 or 60 selected. Movies keep their timing. |
| Towns, World map and Battles (experimental) | Give each kind of scene a rate of its own. **Same** (default) follows **Frame rate**. Towns and the world map offer **30** or **60 FPS**; battles also offer **Original** (15 FPS). Useful on slower PCs: if the world map runs in slow motion, set only that one to 30. The mod never changes these choices. |
| HD textures | Optional pack of sharper textures for the 3D and the pre-rendered backgrounds. **Download** fetches it from the menu (4.4 GB free in the game folder); afterwards the row becomes **On** / **Off**. [Details](#what-is-new-in-version-16) |
| HD backgrounds | With the pack installed, turns the sharp pre-rendered backgrounds **On** / **Off** on their own, without a restart. |
| Smooth Field Animations | **On** by default. Smooths starts, stops and turns in field scenes and lets the left stick steer between the eight usual directions. The D-pad and keyboard keep their usual controls. Requires **60 FPS** at normal speed on the English, French, Italian, German or Spanish game engine. It also lets the left stick walk at any angle on the world map, on foot and at the usual speed; there it works at any frame rate. |
| World map camera | **Right stick** by default: it gives you the camera of a modern game, on foot: turn it freely, look from overhead or up from the ground, and bring it closer with L2 (LT) or farther with R2 (RT). It never goes through the ground or the mountains: it looks from higher or moves closer to Squall, and comes back smoothly. The buttons that turn the camera keep working, and vehicles keep their own camera. While it is on, R2 zooms instead of switching between the near and far views; choose **Original** to get the game's own camera back. Not available in the Japanese edition. |
| World map characters | **Original** by default. **Experimental** gives Squall, Zell and Selphie the models they have in towns while they walk on the world map. The change is immediate, and the models are read from your own copy of the game. |
| FPS counter | Shows the frame rate at the top left in pixel type. Choose **Off** (default), **Small**, **Medium** or **Large**. It counts the frames the game presents and updates about twice per second. |
| Aspect ratio | **Widescreen (experimental)** expands the camera in battle and on the world map. **Original (4:3)** restores the original framing. |
| Battle menus | With the widescreen picture, **Widescreen** places the commands, names and HP at the screen edges. **Original (4:3)** leaves them in the middle, as in the game. |
| General menus | The same choice for everything else: main menu, items, shops, battle results, title, save screens and the small world map. |
| Blurred sidebars | Available across all prerendered fields in widescreen. Fills the side margins with diffuse colors from the current scene, including characters near the edges. Deling City is shown as an example. |
| Full-screen map | Choose the **Original** map or the illustrated **Reborn** atlas. The full map is centered and keeps its proportions. |
| Screen filter | Choose a preset or edit resolution, pixelation, scanlines, RGB mask, glow, PS1 dithering, edge smoothing and motion blur. Available controls depend on filter type. |
| Cheats: Draw up to 100 | **Off** by default. When a Draw to stock succeeds, the character gets that spell up to 100. Failed Draws, casting and drawing GFs do not change. |
| Cheats: More AP for GFs | **Off** by default. **×2** or **×4** the AP that GFs earn in battle. EXP does not change. Neither cheat is available in the Japanese edition. Both are based on code by [dafepro](https://github.com/dafepro). |

## Screen filters

Open **F8** or **Select + Start** and look at **Screen filter → Output tuning**. FF8 Reborn reads the game window's pixel dimensions and tunes the selected filter while you play. Resizing the window or docking a Steam Deck updates the tuning when the game's output size changes. Your chosen preset and saved Custom values carry across displays.

| Example game output | Internal tuning |
| --- | --- |
| 1280 × 720 or 1280 × 800 (Steam Deck) | 720p / 800p |
| 1920 × 1080 (Full HD) | 1080p |
| 2560 × 1440 (QHD) | 1440p (2K) |
| 3840 × 2160 (4K UHD) | 2160p (4K) |

<details>
<summary>View Output tuning in the 1280 × 800 settings panel</summary>

![The FF8 Reborn filter using Auto at 265 lines in a 1280 × 800 game window](docs/images/settings-filter.png)

</details>

The line shows the actual game window size. The game selects by height, including on ultrawide displays. It switches to the next tier at 940, 1260 and 1800 pixels tall. For example, a 1920 × 1080 game window on a 4K monitor uses 1080p tuning. **Vertical resolution** controls the simulated signal and remains adjustable in every tier.

At 720p, 800p and 1080p, the standard CRT filter uses a gentler RGB mask, and the television filters keep their phosphor stripes wide enough to resolve. The 1440p tuning keeps the reference look. At 4K, the RGB pattern scales with the image and the filter samples a wider part of each simulated pixel.

Choose **Screen filter → Profile → Off** to turn off every screen-filter effect, including motion blur and TV simulation. Each profile selects its own rendering method. Inactive controls are dimmed and the cursor skips them.

Turn on **TV simulation** to adjust the three controls below it. **Screen pattern** selects the tube's pattern of colored phosphors, **Pattern strength** sets how visible it is and **Pattern sharpness** sets how soft or crisp it looks. The Sony Trinitron and both RCA factory presets start with TV simulation on. Other factory presets, including **HD Blend**, start with it off. Choose **Create a custom copy** or **Save my changes** to keep your combination.

**Vertical resolution** starts on **Auto**. The table shows the simulated signal height for each preset. PS1 Digital and the classic TV and monitor presets use the PlayStation’s 240-line non-interlaced mode as their reference. PS1 Sharp and HD Blend can resolve more detail on taller screens. [Sony PlayStation hardware manual, chapter 3](https://psx.arthus.net/sdk/Psy-Q/DOCS/Devrefs/Hardware.pdf).

| Filter | 720p | 800p (Deck) | 1080p | 1440p | 2160p |
| --- | ---: | ---: | ---: | ---: | ---: |
| PS1 Digital, PS1 · RGB Monitor, PS1 · CRT TV, Sony Trinitron, RCA Precision In-Line, RCA CT-100 | 240 | 240 | 240 | 240 | 240 |
| Soft CRT, PS1 Backgrounds, FF8 Reborn (recommended) | 240 | 265 | 320 | 320 | 320 |
| PS1 Sharp | 240 | 265 | 360 | 480 | 480 |
| HD Blend | 320 | 320 | 360 | 480 | 720 |

With **Vertical resolution** highlighted, press Left or Right to preview a manual setting between 120 and 720 in steps of 5. Press Enter or A on the same row to return to Auto. Choose **Create a custom copy** or **Save my changes** to keep the adjustment. Previously saved custom resolutions stay manual when you resize the window or change displays.

Three TV profiles model how an electron beam lights the tube. **Sony Trinitron KV-27FS100** uses continuous RGB stripes, **RCA Precision In-Line** uses staggered slots, and **RCA CT-100** uses triangular groups of phosphor dots. In the live panel, adjust **RGB mask** to change how visible the phosphors are and **Scanlines** to tune the space between illuminated lines. [Compare all three at full resolution](docs/GALLERY.md#televisions).

[![The original eight filters and the unfiltered view outside the Galbadia Hotel](docs/images/filters.gif)](docs/GALLERY.md#filters)

[Open the original 2560 × 1440 screenshots of every filter](docs/GALLERY.md#filters).

**FF8 Reborn (recommended)** combines mild scanlines and dithering with up to 320 simulated lines. **HD Blend** is for players who prefer a higher-resolution image. It compares nearby colors at two distances, softens abrupt color boundaries and limits brightness changes around fine details. Adjust **Edge smoothing** to taste. [Compare every preset outside the Galbadia Hotel](docs/GALLERY.md#hd-blend).

Other looks include **PS1 Digital**, **Soft CRT**, **PS1 · RGB Monitor**, **PS1 Backgrounds**, **PS1 · CRT TV**, **PS1 Sharp** and **Off**.

### Motion blur by filter

Under **Screen filter → Motion blur**, use Left/Right to adjust the strength live from **Off** to **100%** in steps of 10. The effect follows moving characters and camera pans in towns, on the world map and in battle. These values tune the look of each preset.

| Factory motion blur | Filter presets |
| --- | --- |
| Off | Off, PS1 Digital |
| 10% | PS1 · RGB Monitor, PS1 Sharp, HD Blend, Sony Trinitron KV-27FS100 |
| 20% | PS1 Backgrounds, FF8 Reborn (recommended), RCA Precision In-Line |
| 30% | Soft CRT, PS1 · CRT TV |
| 40% | RCA CT-100 |

## Live menu and controls

Open the menu with **F8** or **Select + Start**. Choose **Display** for game presentation, **Screen filter** for picture profiles or **Menu settings** for the size of the settings overlay. **Cheats** holds optional helps that change the difficulty, all off by default. Adjust **Menu size** from 70% to 150% in steps of 10%. Press Enter or A on this row to return to 100%. The size changes live and is saved separately from filter profiles.

The in-game cursor uses the 16 × 16 hand from FFVI. The installer uses the desktop pointer and highlights the focused button. The update notice plays one 0.72-second call from FFVII. [FFVI menu sprite sheet](https://www.spriters-resource.com/snes/ff6/asset/54693/) · [FFVII Chocobo recording](https://ffc.rpgclassics.com/low/species/chocobo.shtml).

| Action | Keyboard | XInput controller / Steam Input |
| --- | --- | --- |
| Open the panel | F8 (fixed) | Hold Select and tap Start (View + Menu on Xbox controllers and Steam Deck) |
| Previous / next factory filter during gameplay | — | Hold Select and tap LB / RB (L1 / R1) |
| Move to the top sections and show the next / previous one | Tab / Shift + Tab | D-pad up from the first row, then left / right |
| Switch sections immediately while navigating settings | — | LB / RB (L1 / R1) |
| Go from the top sections down to the options / return to where you were | Down or Enter / Esc | D-pad or left stick down, or A / B |
| Move through settings | Up / Down | D-pad or left stick up / down |
| Change a value or switch profile | Left / Right | D-pad or left stick left / right |
| Activate the highlighted action | Enter | A |
| Close the panel or review unsaved filter changes | Esc | B |

**Select is the default shortcut modifier.** Keep it held while tapping LB or RB to compare looks. Each press changes one preset and briefly shows its name in the upper-left corner. Tap Start while still holding Select to open the menu. A standalone Select tap retains its normal game action on release.

Under **Menu settings**, highlight **Open menu**, **Previous filter** or **Next filter** and press A or Enter. Release the button used to start recording, then hold one or two controller buttons together for one second. Tap B or press Esc to cancel. Press Left on a shortcut row to restore its default. Each action has its own binding. F8 always opens the menu from the keyboard.

Percentage sliders move in 10-point steps with the keyboard or controller. An existing value such as 32% stays as saved until you adjust it. Right moves it to 40% and Left to 30%.

Display and menu settings save as you adjust them. Editing a filter shows **Custom (preview)**. Closing the panel with a pending edit lets you save it to **Custom**, discard it or keep editing. Choosing another profile with Left or Right discards the preview. Your last selected profile is remembered.

To keep your edits, choose **Create a custom copy**, **Save to my custom profile** or **Save my changes**, depending on whether you already have a saved copy. **Restore filter defaults** previews the base preset's values. You can test that look before deciding whether to save it.

[View the menu and filter controls at Steam Deck resolution](docs/GALLERY.md#settings-menu).

## Update, uninstall and troubleshoot

- **Update in-game.** Select **Download update** in **Display**. The progress bar shows the download, verification and saving stages. When **Update ready** appears, **Later** lets you keep playing. After saving your game, choose **Close game now**, then launch FFVIII again from Steam to apply the update. You can return to **Update ready** if you chose Later.
- **First upgrade from an older release.** Install Windows 1.4.0 or Steam Deck 1.4.0-deck.1 (or newer) once to add the menu option. Future updates use the Windows stable channel or the Steam Deck experimental channel automatically. Steam Deck updates work in Gaming Mode. Checking requires internet and downloading requires write access to the game folder. The standalone installer is also available for repairs.
- **Uninstall:** close the game and launcher, open the installer, select the game folder and click **Uninstall**. The installer verifies and restores the original DLL and deletes the HD texture pack if you downloaded it. Save files are not part of the installation.
- **F8 does nothing:** give the game window focus and launch through the Steam account that owns the game. On a controller, hold Select and tap Start or use your saved menu shortcut. For a pad without XInput, use a Steam Input gamepad layout.
- **Unexpected DLL or incompatible engine:** confirm the edition and game folder. Another mod using `libvgmstream.dll` can conflict. Remove that mod using its own instructions before installing FF8 Reborn.
- **Reporting a visual issue:** include the location, scene type, frame-rate target, aspect ratio and filter. A screenshot helps with a static defect. A short clip is more useful for movement or flicker. [Open an issue](https://github.com/Faga250885/FF8-Reborn/issues).

## Project

Open **Display → Report a bug** on Windows or Steam Deck. Describe the issue and select the current or previous session log. You can review the attachment and optionally leave a reply address. Select **Send report by email** to send the report and selected log directly to the maintainer through Dashdoce’s mail service. You can also save a local copy. The form shows the log location and lets you download the exact text you reviewed before sending. [Report delivery setup](support/README.md)

Created by **Faga12**. FF8 Reborn is an unofficial fan project. FINAL FANTASY VIII Remastered belongs to its respective rights holders. [Renderer source](src/) · [Installer source](installer/) · [Build and verify the download](docs/BUILD.md) · [Release history and SHA-256 checksums](https://github.com/Faga250885/FF8-Reborn/releases).

Menu typography uses **Reactor7** by Caveras under [CC BY-NC-SA 3.0](installer/Reactor7-LICENSE.txt).
