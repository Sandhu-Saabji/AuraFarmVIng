# Aura FarmVIng

A small mod for GTA VI on PC, running through VODKA. It plays your own music when Jason is resting alongside an early idle camera. Add an additional song when switching characters.

Everything is set in a menu inside the game. It is one DLL in VODKA's `mods` folder. No script hook is needed.

## What it does

- **Pose song.** Plays `swag` while Jason is posing: after loading in, after a death, a bust or a mission if he is posing, after
  switching to him, and when you put him in the rest state (hold B / Circle). It stops when he moves.
  It plays once per pose unless you turn on **Loop swag song**.
- **Switch song.** Some switches from Lucia to Jason play `aura` instead, from its very start. The camera waits in the air
  so that the downbeat lands when it reaches Jason. The mod checks his pose first: if he isn't posing, the song doesn't start.
- **Early idle camera.** The game's own idle camera starts when you rest Jason, instead of after about 45 seconds,
  and 5 seconds after a switch if he is posing.
- **Lucia too, if you like.** One switch in the menu gives her all of the above, with the same songs. It is off by default.

Switching while Jason and Lucia are together plays nothing. Neither song plays while a radio is on: headphones, car,
any car within 2m of its middle, a radio in a room (shops,
gyms, homes), one within 5m out in the open, or the music in a club. A radio behind a wall doesn't count.

## Requirements

- GTA VI, Xbox Series build **1.0.2.1**, running on PC through VODKA.
- For the idle camera: **Idle Camera** switched on in the game's camera settings.
- Two songs, see below. **None are included.**

## The songs

The mod is built around the "aura farming" meme, so it is at its best with the meme's music:

| File | When it plays | Song |
| --- | --- | --- |
| `swag` | While he is posing | **Swagness** by **fss** ([the producer's own post](https://www.tiktok.com/@editedbyfss/video/7427438169953471751)) |
| `aura` | On a character switch | **Heartburn (Chaos Controlled + Reverb)** by **Ben Briggs & Lythero** ([free or pay what you like on Bandcamp](https://benbriggs.bandcamp.com/track/heartburn-chaos-controlled-reverb)), after "Heartburn (Slowed + Reverb)" by Tenseoh |

They belong to their owners and are not included, so you need your own copy. Any other song works too: name the file `swag` or
`aura`, and for `aura` pick one with a clear hit and set the downbeat in the menu. The downbeat it comes with, 4.661 s, is for
Heartburn; adjust it if your file starts a little earlier or later.

## Install

1. Download `AuraFarmVIng.dll` and `AuraFarmVIng.ini` from Releases and put both in VODKA's `mods` folder.
2. Put the songs next to them, named `swag` and `aura`. MP3, WAV and FLAC all work.
3. In the game, open the menu (**F7**, or hold **RB / R1** and press **D-pad up**) and set **Downbeat on Character Switch** to
   where the hit is in your file.

The switch song is optional: without it, every switch uses the pose song.

**Updating:** download only the new `AuraFarmVIng.dll`. Your `AuraFarmVIng.ini` holds your settings, so keep it. Coming from a version
called Aurafarm, delete `Aurafarm.dll` and leave `Aurafarm.ini` there for the first start: your settings are taken over.

## Settings

Press **F7**, or hold **RB / R1** and press **D-pad up**, to open the menu. The game keeps running, but your controller only
moves the menu until you close it.

| Controller | Keyboard | |
| --- | --- | --- |
| D-pad or left stick | Arrows | Choose a setting and change it. Hold to go faster |
| A / Cross | Enter | Switch it on or off, or listen to the song |
| B / Circle | Esc | Close |

Changes count at once and are saved in `AuraFarmVIng.ini`. On **Downbeat on Character Switch**, A plays the part around the
downbeat, and the value lights up when it hits: move it until light and hit fall together.

The menu's key and the controller shortcut can be changed in the ini, under `[menu]`. A few rarer settings, such as the fades,
are only there too. The main ones:

| Section | Setting | What it does |
| --- | --- | --- |
| `[song]` | `volume_db` | Loudness of both songs against the game's own radio: 0 = the same, 6 = clearly louder, -6 = clearly quieter |
| `[song]` | `repeat` | 1 = loop `swag` for as long as the pose lasts |
| `[switch_song]` | `always` | 0 = alternating, a random mix of the two songs. 1 = always `aura` |
| `[switch_song]` | `downbeat_at_ms` | Where the downbeat is in your file |
| `[characters]` | `lucia` | 1 = everything for Lucia too |
| `[radio]` | `stay_silent` | 0 = play even while a radio is on |
| `[radio]` | `car_distance_m` | How close a car with its radio on has to be to count, in metres from its middle |
| `[radio]` | `world_distance_m` | The same for other radios out in the open. 0 also ignores the ones in his room |
| `[rest_camera]` | `enabled` | 0 = don't start the idle camera when you rest him |
| `[switch_camera]` | `enabled`, `delay_ms`, `back_after_s` | The same for the idle camera after a switch |
| `[rest_camera]` | `back_after_s` | Seconds without input before the idle camera returns |

### Volume

Both songs are measured when the game starts (ITU-R BS.1770) and set to the level of the game's radio stations, about
-23 LUFS at the game's default volume settings, so a loud master and a quiet one come out the same. `volume_db` moves both
up or down from there. A song is never raised so far that it clips. The game's volume sliders don't affect the songs,
because they don't go through the game's mixer; the game's entry in Windows' volume mixer does.

## Good to know

- **Antivirus.** Windows Defender may flag the DLL. It is unsigned and hooks functions in the game, which malware also does.
  The mod has no networking code. The source is here, and you can build it yourself.
- **It can break.** It relies on fixed addresses in one build of the game. Backup your save before you try it.
- **Other mods.** If another mod uses F7, change `key` in the .ini file.
- **Problems.** `AuraFarmVIng.log` in the `mods` folder says what the mod did. Each launch overwrites it, so copy it before
  you start the game again.

## Build

On Linux or WSL with `clang`, `lld` and `mingw-w64` installed:

```sh
sh build.sh
```

## Credits

- Native function names and addresses: [ViceHook](https://github.com/0x000NULL/vicehook)'s NativeDB, CC BY 4.0. A selection
  of them is in `src/AuraFarmVIng.c` and, reformatted, in `src/tracelist.h`.
- The way the menu is shown and reads the controller follows [gVIro-Aim](https://github.com/SixEyedVixen/gVIro-Aim), GPL-3.0-or-later,
  and ViceHook, MIT.
- Pause flag addresses: [gVIro-Aim](https://github.com/SixEyedVixen/gVIro-Aim), GPL-3.0-or-later.
- Hooking: [MinHook](https://github.com/TsudaKageyu/minhook), BSD 2-Clause.
- Volume matching, the measured level of the game's radio, the addresses of its radio, and the numbers of its sound streams: [GTA VI Spotify Radio](https://github.com/c4k3ss/GTA-VI-Spotify-Radio)
  by c4k3ss, MIT. Its license is in `third_party/gta-vi-spotify-radio`.
- Audio: [miniaudio](https://miniaud.io), public domain or MIT No Attribution.

## License

GPL-3.0-or-later, see [LICENSE](LICENSE). The code in `third_party` keeps its own licenses.

Not affiliated with or endorsed by Rockstar Games, Take-Two Interactive or VODKA. No game files or music are included.

- Code written with [Claude](https://claude.ai) by Anthropic. Idea, direction and in-game testing by Sandhu-Saabji.
