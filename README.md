![FlatOut 2](images/flatout2-banner.jpg)

# FlatOut 2 for ARM64 handhelds

FlatOut 2 (PC) statically recompiled to native ARM64 Linux, as a PortMaster-style port. You provide the game files, the port does the rest: nothing to compile.

**Transparency:** this port was developed entirely with Claude, Anthropic's AI, which wrote the code. My own part was testing it on real consoles, analysing the results and proposing improvements.

### What's new

[Download the latest version from the Releases](https://github.com/badcats72/flatout2-portmaster/releases/latest).

**2.6.0**
- New **PORT OPTIONS** page in Options: performance overlay, its style and background, A/B X/Y swap, Potato mode, intro videos. Opening it shows the hotkeys.
- **Performance overlay**: Minimal, Standard, Full or Extra (with a frame-time graph), in a Classic style (top left) or a Modern one (top centre), in three sizes. L2 + R2 or Select + R3 hides it, or shows the full one.
- **Vibration** on consoles with a rumble motor: turn on Force feedback in Options > Controller options. Crashes and impacts are felt.
- **Potato mode**: 75% resolution, half-size textures, no car shadows, no sparks or dust, for the weakest consoles.
- **Render scale AUTO**: the resolution drops to 75% only when the graphics chip falls behind, then comes back.
- About 4% less processor time for the game in busy scenes.
- GKD Pixel II under ZyperOS: the sound no longer crackles on loud moments.

**2.5.0**
- Smoother races: the drawing now runs on two threads, so the slowest moments are much less slow (City on the RG34XX-SP: lowest FPS up from 42 to 55).
- Better performance on consoles with 1 GB of memory (RG351P, GKD Pixel II…): the game's music is read from files on the card instead of being held in memory.
- New option in Options > Game options: **Car shadows** (Full, Half, None). Half, the default, draws each car's shadow every other frame.
- The RG34XX-SP now renders at 100% by default (720x480): it runs about as fast as 90%.
- Online: OpenSpy has closed, so the online entry is hidden; it comes back when you name a replacement server in `fo2.env` (see [Online multiplayer](#online-multiplayer)).

**2.4.1**
- Steering comes back on its own after a remap in the Controls menu broke it.
- Menu text is sharp again on muOS.

**2.4.0** (contributed by [manuelpllull](https://github.com/manuelpllull))
- PlayStation 2 controls, with the console's button letters in the menus; see [Controls](#controls).
- A wider view on screens that are not 4:3.
- New options in Options > Game options: frame rate limit, render scale, menus full screen or 4:3.

**2.3.2**
- The launcher works on muOS (finds its PortMaster and the `ports/flatout2` folder).
- The launcher works on ZyperOS on the GKD Pixel II (no Wayland there); see [Other systems](#other-systems).

**2.3.1**
- Fixes the game falling back to its highest graphics settings on muOS (races could hang while loading on 1 GB consoles).

**2.3.0**
- [Online multiplayer](#online-multiplayer) through OpenSpy, with other consoles and with PC players.

**2.2.0**
- The port shows its version at launch.
- It tells you when a newer release is out.

**2.1.0**
- The port accepts other releases of the game (GOG, Steam, retail patch 1.2); see [What you need](#what-you-need).

**2.0.0**
- [LAN multiplayer](#lan-multiplayer) between consoles and with a Windows PC.
- Native gamepad support with **analog steering**.
- Progressive d-pad steering on consoles without a stick.

<!-- SCREENSHOTS: one per console, same place in the game, FPS counter visible -->

| RG34XX-SP | RG351P | GKD Pixel II |
|---|---|---|
| <a href="images/rg34xx-sp-v1.1.0.png"><img src="images/rg34xx-sp-v1.1.0.png" height="220" alt="RG34XX-SP"></a> | <a href="images/rg351p-v1.1.0.png"><img src="images/rg351p-v1.1.0.png" height="220" alt="RG351P"></a> | <a href="images/gkd-pixel2-v1.1.0.png"><img src="images/gkd-pixel2-v1.1.0.png" height="220" alt="GKD Pixel II"></a> |

Click an image to see it at its real resolution.

## Tested consoles

| Console | Chip | CPU | GPU | OS | Render size | Average FPS | Min | 1% low |
|---|---|---|---|---|---|---|---|---|
| Anbernic RG34XX-SP (2 GB) | H700 | Cortex-A53 | Mali-G31 MP2 | Knulli Scarab | 648x432 | 52 | 40 | 20 |
| Anbernic RG34XX-SP (2 GB) | H700 | Cortex-A53 | Mali-G31 MP2 | muOS 2606.0 | 648x432 | 52 | 35 | 29 |
| Anbernic RG351P | RK3326 | Cortex-A35 | Mali-G31 MP2 | dArkOS | 480x320 | 33 | 20 | 18 |
| GKD Pixel II | RK3326S | Cortex-A35 | Mali-G31 2EE | RogueOS | 640x480 | 36 | 23 | 17 |
| GKD Pixel II | RK3326S | Cortex-A35 | Mali-G31 2EE | ZyperOS | 640x480 | 30 | 17 | 16 |

Measured with the port's own FPS counter by playing one lap on the same track with the same car, in similar driving, with busy moments and quiet ones. The Knulli, dArkOS and RogueOS figures are the ones on the screenshots above (taken with 1.1.0; 2.0.0 runs at the same speed); the muOS and ZyperOS ones were measured with 2.3.2 (see [Other systems](#other-systems)). Expect some variation between races.

### Version 1.0.0 against 1.1.0 and 2.0.0

Same track, same car, one lap each time. Version 2.0.0 adds LAN multiplayer and the gamepad on top of 1.1.0, with the same performance.

| Console | Average FPS | Min | 1% low |
|---|---|---|---|
| RG34XX-SP | 39 → 52 | 28 → 40 | 23 → 20 |
| RG351P | 26 → 33 | 15 → 20 | 15 → 18 |
| GKD Pixel II | 25 → 36 | 12 → 23 | 12 → 17 |

Version 1.0.0 was limited to 30 FPS on the RG351P and the GKD Pixel II; versions 1.1.0 and 2.0.0 are not. The two RG351P runs were made on two consoles of the same model.

| | RG34XX-SP | RG351P | GKD Pixel II |
|---|---|---|---|
| 1.0.0 | <a href="images/rg34xx-sp.png"><img src="images/rg34xx-sp.png" height="160" alt="RG34XX-SP, 1.0.0"></a> | <a href="images/rg351p.png"><img src="images/rg351p.png" height="160" alt="RG351P, 1.0.0"></a> | <a href="images/gkd-pixel2.png"><img src="images/gkd-pixel2.png" height="160" alt="GKD Pixel II, 1.0.0"></a> |
| 1.1.0 / 2.0.0 | <a href="images/rg34xx-sp-v1.1.0.png"><img src="images/rg34xx-sp-v1.1.0.png" height="160" alt="RG34XX-SP, 1.1.0"></a> | <a href="images/rg351p-v1.1.0.png"><img src="images/rg351p-v1.1.0.png" height="160" alt="RG351P, 1.1.0"></a> | <a href="images/gkd-pixel2-v1.1.0.png"><img src="images/gkd-pixel2-v1.1.0.png" height="160" alt="GKD Pixel II, 1.1.0"></a> |

### Other systems

The muOS and ZyperOS figures in [Tested consoles](#tested-consoles) were measured with the 2.3.2 launcher, on the same race:

<a href="images/rg34xx-sp-muos-v2.3.2.png"><img src="images/rg34xx-sp-muos-v2.3.2.png" height="160" alt="RG34XX-SP, muOS, 2.3.2"></a>

- **muOS:** runs like Knulli. If the game does not start at all, see [Install](#install): its files must be executable.
- **ZyperOS (GKD Pixel II):** slower than RogueOS. The game is limited by the CPU on this chip, and ZyperOS runs it at up to 1296 MHz where RogueOS goes to 1512 MHz (worth about 12% in a test on RogueOS); the kernel and graphics driver differ too.

**R36S (dArkOSen):** reported working by a user with the community fix of [Coreilabs](https://github.com/coreilabs/flatout2-fix-r36s-darkosEN), now built into the launcher (KMSDRM video, ALSA sound, 640x480, the text console released while the game runs). Not tested by me.

Other consoles are not tested. The launcher tries to adapt to the screen and video driver of an unknown console, but it may need work: please open an issue with your console, your OS and `ports/flatout2/log.txt`.

## What you need

You must own the game. This port does not contain any of its data.

The port was made and tested with the **Zoom Platform** version of the game (v2.1.0.9; the Steam version was updated to match it in 2024), whose `FlatOut2.exe` has this MD5: `1f8cae2b47276ca134750ba438aa35ca`.

**Other versions** (GOG, Steam, retail with patch 1.2) are accepted when their `FlatOut2.exe` is the same 1.2 build: the port compares it with the tested one, and shows a notice in the game for its first seconds. If you meet a bug with such a version, please [open an issue](https://github.com/badcats72/flatout2-portmaster/issues) with `ports/flatout2/log.txt`. An executable from another build, or packed / encrypted by a DRM (the retail CDs' SecuROM or StarForce), is refused with a message.

### d3dx9_30.dll

The game also needs `d3dx9_30.dll`, next to `FlatOut2.exe` (so in `ports/flatout2/gamedata/`). It is a Microsoft DirectX file: the port cannot include it. Some releases have it in their folder already. If yours does not, either:

- **From a Windows PC:** copy `C:\Windows\SysWOW64\d3dx9_30.dll` (the 32-bit one: not the one in `System32`).
- **From Microsoft:** download the [DirectX End-User Runtimes (June 2010)](https://www.microsoft.com/en-us/download/details.aspx?id=8109) (`directx_Jun2010_redist.exe`, 96 MB). Open it with [7-Zip](https://www.7-zip.org/), then open `Apr2006_d3dx9_30_x86.cab` inside it: the DLL is in there.

If the DLL is missing, the launcher says so when it starts.

## Install

1. Copy the launcher `FlatOut 2.sh` and the `flatout2` folder from the release zip into your `ports` folder.
2. Copy everything from your game's folder into `ports/flatout2/gamedata/`. About 3 GB are needed. A folder copied inside `gamedata/` (the game's folder itself, or a GOG installer's `app` folder) is found too: its content is moved up at the first launch.
3. Start `FlatOut 2` from the Ports menu.

**muOS:** if nothing happens when you start the game, the files lost their "executable" right on the way (a copy from a PC onto muOS's ext4 card can do that). Make `FlatOut 2.sh` and `flatout2/fo2.aarch64` executable over SSH: `chmod +x "/mnt/mmc/ROMS/Ports/FlatOut 2.sh" /mnt/mmc/ports/flatout2/fo2.aarch64`.

The first race after an install or an update can stutter for a moment: the port is filling its shader cache. It does not come back afterwards.

### Updating from 2.x

Replace `FlatOut 2.sh`, `ports/flatout2/fo2.aarch64` and the `ports/flatout2/pad` folder with the new ones. Your game files and your saves stay as they are. 2.4.0 installs the PS2 bindings once over your earlier ones (kept as `Savegame/am<guid>.dat.before-ps2`).

### Updating from 1.1.0

Replace `ports/flatout2/fo2.aarch64` and `FlatOut 2.sh` with the new ones, and copy the new `ports/flatout2/pad` folder. Your game files and your saves stay as they are. The launcher switches the game to its gamepad controls by itself.

### Updating from 1.0.0

Do the same, then delete the two old launchers (`FlatOut 2 [RK3326 - 30 FPS].sh` and `FlatOut 2 [H700 - FPS Unlock].sh`).

## Controls

The console is seen by the game as an Xbox gamepad: **steering is analog** on the left stick. On consoles without a stick, the d-pad steers progressively, like a stick pushed by the thumb. A small dead zone ignores a stick that drifts at rest.

The buttons follow the PlayStation 2 release of the game, by position: the bottom button accelerates as the PS2's cross did, the left one brakes as its square did, and so on. The menus show the letters printed on the console (Nintendo layout, as on most PortMaster handhelds: B at the bottom, A on the right, Y on the left, X at the top; `FO2_BUTTON_LABELS=xbox`, `playstation` or `keys` changes them).

| Button | In a race | In the menus |
|---|---|---|
| Left stick / d-pad | Steer | Move |
| Bottom (B) | Accelerate | Confirm |
| Left (Y) | Brake, reverse | Extra action (test car, track info) |
| Right (A) | Handbrake | Back |
| Top (X) | Reset the car | |
| R1 | Nitro | |
| L1 | Look back | |
| L2 | Player list | |
| R2 / L3 | Shift up / down (manual gearbox) | |
| Select | Change camera | |
| Start | Pause | Back |

The new bindings are installed once over the earlier ones (kept as `Savegame/am<guid>.dat.before-ps2`). `FO2_PAD_LAYOUT=pc` keeps the earlier layout (L2 shifts down).

The game's own Options > Controls menu can remap the controls and set the steering's dead zone, saturation and sensitivity. Your changes are kept. Steering, though, must stay on the stick: on a console without one, the d-pad only acts as the stick in a race, so remapping STEER LEFT / RIGHT in the menu would put it on the d-pad's buttons, and the car would no longer steer. If that happens, the launcher puts the default bindings back at the next launch (your file is kept as `Savegame/am<guid>.dat.before-reset`). `FO2_RESET_PAD=1` in `fo2.env` resets all the bindings on purpose.

- **Options > Game options > Render scale:** 100% (the screen's own resolution), 90, 75 or 50%, each shown with the size it gives, or **AUTO**: full size, dropping to 75% at most only while the graphics chip falls behind. The default is 100% (on the RG34XX-SP, 720x480 runs about as fast as 648x432: the processor is the limit). A fixed scale applies at the next start (`render_scale.txt`); AUTO at once (`dynamic_res.txt`). A lower scale is faster and softer.
- The game's Texture quality and View distance entries are gone from Game options: the launcher sets both to their minimum at every start anyway (`FO2_KEEP_SETTINGS=1` keeps them, and the entries).
- **Options > Game options > Menus:** *Full screen* (default) stretches the menus, loading screens and videos to the whole screen, as before 2.4; *4:3* keeps their shape, with black bars. It applies at once (`menu_stretch.txt`) and only shows on a screen that is not 4:3 with the wider view on. Races keep the wider view either way.
- **Options > Game options > Frame rate limit:** 30, 60 (default), 90 or 120 FPS. It applies at once and is kept (`frame_cap.txt`, which wins over the launcher's limit). The screen's refresh rate still limits what you see.
- **Options > Game options > Car shadows:** *Full* draws every car's shadow at each frame; *Half* (default) draws each one every other frame, the cars taking turns, which is hard to tell apart and a little faster; *None* removes them. It applies at once (`car_shadows.txt`).

**Options > PORT OPTIONS** (the fifth icon; opening it shows the hotkeys, B closes them):
- **Overlay:** Off (default), Minimal (FPS), Standard (FPS, processor and graphics chip load and temperature, memory, battery), Full (also clocks, times per frame, memory in MB, minimum, average, maximum and 1% low FPS), Extra (Full and a frame-time graph). `overlay.txt`
- **Overlay style:** Classic (lines at the top left, as MSI Afterburner's OSD) or Modern (a panel at the top centre), each small, medium or large. `overlay_style.txt`, `overlay_size.txt`
- **Overlay background:** None, Light, Medium (default) or Dark. `overlay_bg.txt`
- **A/B X/Y:** *Swapped* exchanges A/B and X/Y, for systems that report them the other way round (the same as Select + L1). It was in Controller options before 2.6.
- **Potato mode:** draws at 75%, samples the textures at half size, and drops the car shadows and the sparks and dust, for the weakest consoles. It applies at once. `potato.txt`
- **Videos (restart):** the intro and menu videos on or off. `videos.txt`

**Vibration:** on a console with a rumble motor, Options > Controller options > Force feedback *On* makes the console vibrate on crashes, impacts and landings (Force level sets how much).

| Combination | Action |
|---|---|
| **Select + L1** | Swaps A/B and X/Y, remembered. Use it once if your buttons are the wrong way round |
| **L2 + R2** or **Select + R3** | Hides the overlay, or shows the full one (statistics counted from that moment) |
| **L1 + R2** | Screenshot, saved as `ports/flatout2/screenshot_N.ppm` |
| **Select + Start** | Quit |

## Online multiplayer

**OpenSpy, the server this port used for online play, closed in December 2026.** The online entry is now hidden from the Multiplayer menu. LAN play is not affected.

If a community server that replaces GameSpy for FlatOut 2 comes up, you can use it: put its domain in `fo2.env`, for example `FO2_ONLINE_SERVER=example.org`. The online entry then comes back, and the game's GameSpy addresses (`flatout2pc.ms1.gamespy.com` and the like) go to that domain instead. `FO2_ONLINE=1` shows the entry without a server, `FO2_ONLINE=0` always hides it.

How it worked with OpenSpy: in the game, choose Multiplayer, then **Online (PC)** or **Online (Zoom Platform)** (two separate room lists), then *Find Games* to join a room or *Create Game* to host one. Tested between an RG34XX-SP and a GKD Pixel II, and by joining a PC player's room.

- Your name online is the name of the game profile you chose at start-up.
- Only players with the same game data can see each other's rooms (the game compares a checksum of its main script).
- The online support comes from [MisterRnobe](https://github.com/MisterRnobe) (see [Other platforms](#other-platforms)).

## LAN multiplayer

Up to 8 players over the same Wi-Fi network: in the game, choose Multiplayer, then LAN. One console creates the game, the others join it. Tested with four consoles (RG34XX-SP, GKD Pixel II, two RG351P) and a Windows PC running the GOG / Zoom version, which can host or join.

- The launcher turns off the Wi-Fi's power saving while the game runs (it delayed packets long enough to drop players), and puts it back on exit.
- **On a Windows PC:** the network must be set as private, and VPN adapters such as Radmin VPN can take the game's traffic away from your Wi-Fi: quit them before playing.
- **RG351P on dArkOS:** turn on zram (swap) in the system's options, or the console can run out of memory when a LAN race starts.
- The game uses UDP ports 23756 and 23757.

## What this port adds

- The port's version shown for the first seconds of the game, and a check for a newer release on GitHub (one request at launch, only with a network connection; nothing is downloaded).
- A 100% save in profile slot 8, named **TEST**: every car and every event unlocked, to try the whole game at once.
- A fourth chase camera, close to the car.
- Native FMV decoding through the console's FFmpeg (no FFmpeg, no videos).
- Sparks and particles filtered to hide a rendering glitch.

## Known problems

- Online play is new in 2.3.0 and few people play FlatOut 2 online: the room lists are often empty.
- On weak Wi-Fi, a console can lose its connection during a LAN or online race.
- Small graphical glitches can appear with the sparks when cars touch.
- On RK3326 consoles, big crashes can still drop the frame rate for a moment.
- Short silences can remain in the music during loading screens.

## Roadmap

- **Graphics:** fix the spark glitches.
- **Performance:** the heaviest moments on small chips.
- More consoles and screen formats (16:9), with your reports.
- A way to change the game's language.

## Version

Current version: **2.5.0**. See the [Releases](https://github.com/badcats72/flatout2-portmaster/releases) for what changed.

## Advanced settings

Optional file `ports/flatout2/fo2.env`, one `VARIABLE=value` per line:

| Variable | Effect |
|---|---|
| `FO2_CAP=30` | Frame rate limit (60 by default). 30 gives a steadier picture on small chips |
| `FO2_MAX_FRAME_MS=40` | In a race, a slow frame brings at most this much game time (brief slow motion instead of extra physics). Off by default: on RK3326 consoles the game would run in slow motion most of the time |
| `FO2_RENDER=640x480` | Render size, any shape (by default the screen's own, times the render scale) |
| `FO2_RENDER_SCALE=75` | Render scale in percent until one is chosen in the options |
| `FO2_WIDESCREEN=0` | No shape correction: the picture is 4:3 with black bars on screens of another shape (`FO2_STRETCH=1`: stretched, as before). This is the default on RK3326 consoles (RG351P, R36S…), where the wider view costs frames; `FO2_WIDESCREEN=1` turns it on there |
| `FO2_MENU_STRETCH=0` | Menus in 4:3 with black bars until a choice is made in the options (1, the default: stretched) |
| `FO2_HUD_EDGES=0` | Race HUD in the 4:3 middle of a wide or square screen instead of at its edges |
| `FO2_SWAP_ABXY=1` | Start with A/B and X/Y swapped |
| `FO2_KEEP_SETTINGS=1` | Keep the game's own graphics settings (the launcher otherwise forces the lowest) |
| `FO2_CAR_SHADOWS=2` | Car shadows until a choice is made in the options: 0 Full, 1 Half (default), 2 None |
| `FO2_GL_THREAD=0` | Drawing on one thread, as before 2.5. Try it if you get a black screen or a broken picture |
| `FO2_MUSIC_FILES=0` | Keep the music in memory. By default, on consoles with 1.2 GB of memory or less, the music is copied once to `gamedata/musiccache` (about 290 MB on the card) and read from there; `FO2_MUSIC_FILES=1` does it on any console |
| `FO2_OVERLAY=3` | Overlay level until a choice is made in the options: 0 off, 1 minimal, 2 standard, 3 full, 4 extra |
| `FO2_OVERLAY_STYLE=1` | 0 Classic, 1 Modern (`FO2_OVERLAY_SIZE`: 0 small, 1 medium, 2 large; `FO2_OVERLAY_BG`: 0 none to 3 dark) |
| `FO2_POTATO=1` | Potato mode until a choice is made in the options |
| `FO2_DYNAMIC_RES=1` | Render scale AUTO until a choice is made in the options |
| `FO2_VIDEOS=0` | No intro or menu videos |
| `FO2_RUMBLE=0` | No vibration (the controller then reports no force feedback) |
| `FO2_VIBRATION=3` | Vibration strength: 0 off, 1 low, 2 normal (default), 3 strong |
| `FO2_AUDIO_GAIN=0.8` | Output volume below 1 with soft peaks, against crackle (0.8 by default under ZyperOS) |
| `FO2_STICK_DEADZONE=15` | Stick dead zone in percent (15 by default). Raise it if your stick drifts |
| `FO2_NO_STICKS=1` | Ignore the stick axes (set by the launcher when PortMaster says the console has no sticks) |
| `FO2_DPAD_RAMP_MS=150` | Time for the d-pad to reach full steering, in milliseconds (0: at once) |
| `FO2_DIRECTINPUT_PAD=0` | Keyboard controls of 1.x (digital steering) instead of the gamepad |
| `FO2_RESET_PAD=1` | Put the default control bindings back at every launch (remove the line afterwards to keep your own) |
| `FO2_LAN=0` | LAN off |
| `FO2_ONLINE_SERVER=example.org` | A server that replaces GameSpy for online play: the game's GameSpy addresses go to this domain, and the online entry shows in the menu |
| `FO2_ONLINE=0` | Online entry always hidden (`FO2_ONLINE=1`: shown even without a server) |
| `FO2_WIFI_AWAKE=0` | Leave the Wi-Fi's power saving on during LAN games |
| `FO2_NET_TRACE=1` | Logs every online connection (sent and received data) in `log.txt`, for diagnosing a network problem |
| `FO2_UPDATE_CHECK=0` | No check for a newer release at launch |
| `FO2_ANY_EXE=1` | Try a `FlatOut2.exe` that the port refuses (for testing only: it will most likely crash) |
| `NFSU2_PARALLEL_THREADS=` | Empty: the sound engine's threads take turns with the game again, as in 1.0.0. Only for diagnosing a sound problem |

## Source code

The code of the port is in this repository, under the MIT license (see `LICENSE`). To change it and rebuild it, see [BUILD.md](BUILD.md). The repository itself holds no game files or generated code; the binary in the Release is built from the game's executable.

## Credits

Bugbear Entertainment and Empire Interactive made the game. The OpenSpy online support comes from [MisterRnobe](https://github.com/MisterRnobe). The PS2 controls, wider view, render scale, in-game options and effect cache of 2.4.0 come from [manuelpllull](https://github.com/manuelpllull), the author of the NFSU2 port. The R36S launcher profile comes from the community fix by [Coreilabs](https://github.com/coreilabs/flatout2-fix-r36s-darkosEN) (MIT). The recompilation runtime comes from the [NFSU2 recompiled port](https://github.com/manuelpllull/nfsu2-recompiled-r36s) (MIT), built with [pcrecomp](https://github.com/sp00nznet/pcrecomp) (MIT), with MojoShader (zlib) and stb (public domain or MIT). FFmpeg is the console's own. See `THIRD_PARTY_NOTICES.md`.

This project is not affiliated with or endorsed by the game's rights holders. FlatOut is a trademark of its respective owner.

## Other platforms

A native **macOS and iOS** version, based on this port, is developed by MisterRnobe in [his fork](https://github.com/MisterRnobe/flatout2-portmaster).
