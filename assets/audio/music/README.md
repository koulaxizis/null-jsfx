# NULL JSFX music

Original music for the NULL JSFX presentation videos. **Not MIT:** CC BY-NC-SA 4.0, see
`LICENCE.txt` beside these files and [LICENSE-MUSIC.md](../../../LICENSE-MUSIC.md).
Credit: "Music made in orOS Studio with NULL JSFX". All files are 48 kHz / 24-bit FLAC.

| File | What | Used by |
|---|---|---|
| `null-jsfx-main-loop.flac` | funk/disco with Rhodes, 4/4, 120 BPM, G dorian, 30 bars, exactly 60.000 s, unmastered at -18 LUFS, true peak -1.5 dBTP, seamless. Bars 1-16 (0-32 s) keep drums, bass and Rhodes playing all the time; the kick is on every beat | `tools/video/make_videos.py` (the effect videos play its first 32 s through the plugin), `make_rack_video.py` |
| `null-jsfx-trailer-music.flac` | Balkan drum and bass, 7/8 (2+2+3) at 175 BPM, D hijaz, 32 bars, 38.400 s, -16 LUFS, true peak -1.8 dBTP. One plugin slot = two bars = 2.4 s = 72 frames at 30 fps | `tools/video/make_trailer.py` (its cue sheet is in that script) |
| `null-jsfx-hub-bed.flac` | calm dub, E minor, 120 BPM, 91.000 s (the 91 s version of 2026-12-24, made to the Hub video's length), -18 LUFS, fades already in the audio, not a loop | `tools/video/make_hub_video.py` |

The stems, MIDI files and orOS Studio projects of each piece are kept outside the repository
(the music delivery of 2026-12-23).
