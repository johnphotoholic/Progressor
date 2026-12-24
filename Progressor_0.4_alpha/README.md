# Progressor 0.4

Chord progression presets on the pads: a MIDI FX for the Akai MPC Sample running Melodee. By yourmind music.

523 presets in 28 genres, a song you build from them, and saving as MIDI, MPC progression or your own preset.

## Install

1. Back up your projects.
2. Copy `Progressor.clap` to `Melodee/Plugins/Progressor/` on the microSD card, over the old one.
3. On Stage of an instrument track press **B2** until **MIDI FX** shows, push on the **+**, choose **Plug-ins**, **Progressor**.
4. Set the track's pad layout to **Drums** (Sample held, **K3**), so pad A01 is the first chord. Turn Melodee's own chord, arp and note repeat off.
5. Push the encoder on Progressor for its full page.

With another pad layout or a keyboard, set **SETUP > PAD INPUT** to **KEYS**: the white keys from C3 play chord 1, 2, 3 and so on.

## Controls

**-** / **+** change the page. The encoder works on what the page shows.

| Page | Encoder | Push | SHIFT + turn | K1 | K2 | K3 | ERASE |
| --- | --- | --- | --- | --- | --- | --- | --- |
| PRESETS | next preset, on into the next genre | add it to the song | next genre | Genre | Key | Voicing | undo the last change to the song |
| SONG | choose a chord | hear it | move it | Length | Added root | Length of new chords | remove it |
| CHORDS | next chord | add the chord you heard, after the one chosen in SONG | | Style | Key | Scale | undo |
| SAVE | choose | do it | | | | | |
| SETUP | choose | | | the three settings lit | | | |

- **MUTE** plays and stops a loop: the preset on PRESETS, your song elsewhere. Turn on while it plays to hear one preset after another. While Melodee plays, the loop keeps to the song's bars.
- **Pads** play the chords of the page you are on: preset, song or palette. On SAVE and SETUP they stay with the page you last used. **PADS PLAY** fixes one for good: do this for a track whose clip plays Progressor.
- **Voicing**: PIANO is a bass note under close chords that move as little as possible, CLOSE is the same without the bass, ROOT is plain root position, OPEN is spread.
- The strip under the MIDI FX slots has genre, preset and key on K1 to K3.

SETUP: octave, an extra root on every preset chord, pad input, base note, tempo (used only when Melodee sends none), pads play, auto play (the loop starts with PLAY).

## Saving

SAVE uses the song, or the chosen preset while the song is empty. Files are numbered and never written over.

| | Where | For |
| --- | --- | --- |
| MIDI FILE | `Melodee/MIDI` | load it into a clip, then set PAD INPUT to OFF or bypass Progressor, or its notes are taken for pads |
| MPC PROGRESSION | `Melodee/Progressions` | Melodee's own **Prog** pad layout, without Progressor. The first 48 chords; the file has no lengths |
| MY PRESET | `Melodee/Progressor/Presets/MY PRESETS` | the genre MY PRESETS |

## Your own presets

Put text files in `Melodee/Progressor/Presets`. One preset a line, a chord lasts one bar unless it says how many sixteenths:

```
[JAZZ]
My Turnaround | C | Dm9 G13:8 Db9:8 Cmaj9
My Minor Thing | Am | Am9 Fmaj7 Dm9 E7#9
```

Chords: `C Cm C7 Cmaj7 Cm7 C6 Cm6 C9 Cmaj9 Cm9 C69 Cadd9 Cmadd9 Csus2 Csus4 C7sus4 C9sus4 Cdim Cdim7 Cm7b5 Caug C7b9 C7#9 C7#5 C7b5 C13 Cm11 Cmaj7#11 Cmmaj7 C5`, any with a bass as in `C/E`. Without a `[GENRE]` line they go to MY PRESETS. Files are read when the plug-in is loaded and no other Progressor is open. Presets saved with 0.3 are still found, in the nearest new genre.

`source/presets/factory.txt` is the factory list in the same form.

About the presets: song titles say where a progression is commonly heard. They are simplified harmony written from general musical knowledge, not transcriptions, and were not checked against scores.

## New since 0.3

- The preset page comes first; the encoder browses. 0.3 had 4 presets.
- Song of 64 chords (was 32), with moving, inserting and undo.
- The loop follows Melodee's bars. It ran freely before.
- Readable type, chord names as written in the key (Bb7, F#m7b5, C/E).
- Fixed: replacing a chord and saving a preset were on SHIFT + push, which Melodee keeps for its own menu, so they never worked.
- Fixed: switching pages changed what a playing clip triggered.
- Fixed: unloading the plug-in left code behind that crashed the program when it quit.
- Fixed: saving held up the screen while the card was written.

0.1 to 0.3 projects load: song, key, style and settings are kept, the preset choice starts at the top of the nearest genre. 0.3 cannot read projects saved with 0.4.

## Tested, and not

See `Test_Results.txt`. **Not tested on an MPC Sample.** Please check there: pads and lights, the knobs' pickup, saving to the card, loading a saved file.

## Building

`make test` builds for a computer and tests. For the MPC: `pip install ziglang`, then
`make arm64 ARM_CXX="python3 -m ziglang c++ -target aarch64-linux-gnu.2.17"`.

## Licences

The code is MIT (`source/LICENSE`), as are CLAP's headers and the Sample Plugin SDK header. The font is Space Grotesk, SIL Open Font License (`source/LICENSE-FONT`).

**Before you give the plug-in to others:** six CHORDS styles (POP DATA to MIN DATA) use number tables from Microsoft Research, from Nichols, Morris and Basu, "Data-Driven Exploration of Musical Chord Sequences", IUI 2009. No licence to redistribute them was found when 0.3 was made. Ask for permission or take those styles out. The presets do not use them.
