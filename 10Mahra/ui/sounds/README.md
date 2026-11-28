# 10 Mahra - sound pack

This copy is the one shipped with the game. `../tools/embed_sounds.py` bakes
every file here into `net/embedded_sounds.h`, so the browser host and the native
client play the same sounds on Linux, Windows, macOS and Android (including the
single-binary build) with no file lookups.

21 sound effects (44.1 kHz, 16-bit mono WAV) + a seamless 27 s background-music loop (WAV and OGG).
Everything is synthesised (no samples, no licences): `tools/gen_sounds_full.py` regenerates it deterministically.
Open `audition.html` to listen to every sound.

## Event -> sound map

| Game event | Sound | Notes |
|---|---|---|
| `deal_part` (each card) | `card_deal_1..3` | pick a variation at random, ~60 ms apart |
| round start / redeal | `shuffle` | |
| `trump_picked` | `trump_picked` | |
| `play_start` where seat == you | `your_turn` | |
| `card_played` | `card_play_1..3` | random variation; optionally `SetSoundPitch(0.95..1.05)` |
| `trick_complete`, winner on your team | `trick_win` | |
| `trick_complete`, winner on other team | `trick_lost` | |
| tens counter increases | `ten_captured` | play after the trick sound |
| `round_over` | `round_win` / `round_lose` | by `winnerTeam`; none on a tie |
| `match_over` | `match_win` / `match_lose` | replaces the round sound |
| `error` | `error` | |
| button press / back / checkbox / toast | `ui_click` / `ui_back` / `ui_toggle` / `toast` | |
| Music setting on | `music/bgm_loop.ogg` | loop; scale by the music volume |

Scale every effect by the SFX volume setting and music by the music volume.

## raylib snippet

```cpp
InitAudioDevice();
Sound s = LoadSound("assets/sounds/sfx/card_play_1.wav");
SetSoundVolume(s, sfxVolume);   // 0..1
PlaySound(s);

Music bgm = LoadMusicStream("assets/sounds/music/bgm_loop.ogg");
bgm.looping = true;  SetMusicVolume(bgm, musicVolume);
PlayMusicStream(bgm);
// every frame: UpdateMusicStream(bgm);
```

Note: your repo already has `tools/gen_sounds.py` with four sounds; this pack is named `gen_sounds_full.py` so they do not clash.
Regenerate: `python3 tools/gen_sounds_full.py out_dir` (needs numpy + scipy; ffmpeg only for the .ogg).
