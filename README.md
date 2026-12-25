# Progressor 0.6.1 beta for the MPC Sample

A big update since 0.4: **2,965 chord progressions in 46 categories** (0.4 had 523 in 28), and much more control over the chords in your song.

## New

- **2,442 more presets.** New categories include Synth Pop, Neo Soul, Drill, UK Garage, Drum & Bass, Synthwave, Afrobeats, K-Pop and nine moods.
- **Real song progressions.** 1,620 presets are based on songs from the American charts of 1958 to 1991, simplified into loops. The screen shows the artist and the year.
- **Add a single chord to your song.** On PRESETS, hold the pad of a chord and push the encoder. Push without a pad still adds the whole progression.
- **Change the octave while you browse.** You no longer have to go to the SETUP page.
- **Change voicing and octave in your song,** for one chord or for all of them. Voicing AS ADDED and octave 0 bring the original chord back.
- **Faster way to a clip.** Every MIDI save also updates one file, `Progressor_000_LATEST.mid`, so you always find your last progression in the same place.

## New controls: hold SHIFT

| Page | SHIFT + K1 | SHIFT + K2 | SHIFT + K3 |
| --- | --- | --- | --- |
| **PRESETS** | Push adds all chords or one chord | Extra root | Octave |
| **SONG** | Change this chord or all chords | Voicing | Octave |

While Melodee is playing, holding a pad doesn't add a single chord. Set **SHIFT + K1** to **ONE CHORD** instead. Push then adds the last pad you played.

## From Progressor to a clip

1. Go to **SAVE**, choose **MIDI FILE** and push.
2. Select any kit or keygroup track and press **SAMPLE SELECT**. This track isn't changed.
3. In `Melodee/MIDI`, choose **PROGRESSOR_000_LATEST**.
4. Hold **PAD BANK** and press the pad of the track you want.
5. Push. The chords replace the notes in that track's current clip. **SHIFT + −** undoes it.

If Progressor is on that track, set **SETUP > PAD INPUT** to **OFF**, so it doesn't take the clip's notes for pad presses.

## Changed

- **SHIFT + turn on PRESETS** now jumps ten presets. In 0.4 it changed the genre, which you still do with **K1**.
- **The six DATA styles on the CHORDS page** now learn from Progressor's own library. They no longer use the Microsoft Research tables, because I found no licence that allows sharing them.

## Fixed

- Extended chords over another bass now show their full name. C9/E was shown as C/E.

## Update from 0.4

1. Back up your projects.
2. Replace `Progressor.clap` in `Melodee/Plugins/Progressor/` on the microSD card.

- Projects from 0.1 to 0.4 open in this version.
- Your 0.4 presets keep playing the same notes. The exception is a clip that plays a DATA style on the CHORDS page from pad 15 up, because those chords are now in a different order.
- **Projects saved with this version don't open in 0.4**, so keep your backup.

New to Progressor? The README explains the installation and all controls.

## Good to know

This is a beta version. The file name still says alpha, but it is the same version. I have tested it on my MPC Sample and it works perfectly for me. The README still says it has not been tried on a real MPC, which is out of date. Please tell me in the issues if something doesn't work for you.

**Sources:** McGill Billboard annotations (CC0) by J. A. Burgoyne, J. Wild and I. Fujinaga, ISMIR 2011, and free-midi-chords (MIT) by Ludovic Drolez.
