# Presentation videos

`assets/video/<name>.mp4` (1280x720 H.264, AAC, faststart) and `<name>.jpg` (poster) are the
videos the site's guides and the Hub's plugin page play. They are generated, not edited:

| Script | Makes |
|---|---|
| `make_videos.py [plugin ...]` | one per plugin: the GFX version plays the first 32 s of `assets/audio/music/null-jsfx-main-loop.flac` live (`gfx_video.cpp`, ysfx), with its interface, a spectrum and a level history before (grey) and after (silver), three factory presets, a before/after and a sweep of the main control. Instruments get a MIDI pattern instead (chords, a bass line, a melody; drum grooves run with the host) and a roll of the notes; MIDI effects get one too, with a NULL instrument playing the notes before and after. `videos.json` changes a plugin's script. |
| `make_rack_video.py` | the Rack: its JACK standalone filmed under Xvfb while `jack_loop.c` plays the main loop through it and a script picks presets, opens modules and turns a macro |
| `orbit_intro.py [plugin ...]` | puts the 4 s orbit of a plugin's 3D render (`assets/hardware/<name>.mp4`, rendered on Christos's PC) in front of its video, fading into the title card over 0.5 s; the sound starts with the title card. Tagged `comment=orbit-intro`, so it runs once per video; `make_videos.py` calls it after each render |
| `make_hub_video.py` | the Hub: `hub_tour.cjs` films its page in Chromium with the test stand-in (`hub/tests/mock.cjs`), `assets/audio/music/null-jsfx-hub-bed.flac` as a bed |
| `make_trailer.py` | the suite trailer `trailer.mp4` (about 40 s) for the homepage: a title card, eight plugin videos at their before/after moment, the Rack and the Hub videos, a remote screen (`assets/img/remotes/`) and an end card with the plugin count, cut from the videos above (picture only) and laid over one piece, `assets/audio/music/null-jsfx-trailer-music.flac` (38.4 s; each plugin gets two bars, 2.4 s, and in them the music plays through that plugin at the preset on screen; an instrument's bars stay dry) |

On main, `.github/workflows/media.yml` uploads the videos to the pre-release `media`; the site
and the plugin pages stream them from there (the site's own copy is the fallback). The Hub keeps
the site's copy: its CSP (`hub/app/tauri.conf.json`) allows media only from nulljsfx.tech, so the
videos stay on Pages.

Every script takes `--hq <dir>` to also write a 1920x1080 version at higher quality (for posts;
not checked in). Run `tools/build_site.py` after adding a plugin's video.

**Music licence.** The music in `assets/audio/music/` is CC BY-NC-SA 4.0, not MIT
([LICENSE-MUSIC.md](../../LICENSE-MUSIC.md)), and so is every video that plays it: the end card of those
videos carries the credit "Music made in orOS Studio with NULL JSFX · CC BY-NC-SA 4.0". Instrument and
MIDI videos play only NULL instruments and carry no credit. Audio is
mastered as a whole to about -16 LUFS, so before and after keep their real level difference.
Needs ffmpeg, numpy, Pillow; the Rack also Xvfb, jackd2, xdotool and libjack; the Hub `cd hub && npm ci`.
