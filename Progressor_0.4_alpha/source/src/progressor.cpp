// SPDX-License-Identifier: MIT
// Progressor: a MIDI FX that plays chord progressions. Pads play the chords of a preset, of the user's song or of a
// palette; a loop plays them in time. screen.h draws it, library.h has the presets.
#include <clap/clap.h>
#include <sample_screen.h>
#include <array>
#include <atomic>
#include <thread>
#include "card.h"
#include "harmony.h"
#include "library.h"
#include "palette.h"

namespace {
constexpr int MAX = 64; // chords in the song
enum Page { PagePresets, PageSong, PageChords, PageSave, PageSetup, PAGES };
constexpr const char* pageNames[] = {"PRESETS", "SONG", "CHORDS", "SAVE", "SETUP"};
enum Source { FromPreset, FromSong, FromPalette }; // what the pads play: in the pages' order
enum Loop { LoopOff, LoopSong, LoopPreset };

// Parameter ids. 0 to 13 are 0.3's: a saved project names them.
enum Param { Style, Tonic, Scale, Slot, Length, NewLength, PadInput, Tempo, BaseNote, Genre, PresetNo, Octave, PresetKey, RootExtra,
             SlotBass, VoicingP, PresetDial, PadsPlay, AutoPlay, PARAMS };
constexpr const char* paramNames[] = {"Style", "Key", "Scale", "Slot", "Length", "New length", "Pad input", "Tempo", "Base note", "Genre", "Preset", "Octave",
                                      "Preset key mode", "Extra root", "Slot root", "Voicing", "Preset dial", "Pads play", "Auto play"};
constexpr int lo[PARAMS] = {0, 0, 0, 0, 1, 1, 0, 45, 0, 0, 0, -2, 0, 0, 0, 0, 0, 0, 0};
constexpr int hi[PARAMS] = {11, 11, 7, MAX - 1, 64, 64, 2, 240, 112, GENRES - 1, PRESETS - 1, 2, 1, 7, 7, VoicingModes - 1, 127, 3, 1};
constexpr int def[PARAMS] = {0, 0, 0, 0, 16, 16, 1, 120, 36, 0, 0, 0, 1, 0, 0, Piano, 0, 0, 0};
constexpr const char* bassNames[] = {"OFF", "-1", "-2", "-1 -2", "+1", "-1 +1", "-2 +1", "ALL"};
constexpr const char* padInputNames[] = {"OFF", "PADS", "KEYS"};
constexpr const char* padsPlayNames[] = {"PAGE", "PRESET", "SONG", "CHORDS"};
constexpr const char* autoPlayNames[] = {"OFF", "WITH PLAY"};
constexpr int setupParams[] = {Octave, RootExtra, PadInput, BaseNote, Tempo, PadsPlay, AutoPlay};
constexpr int SETUPS = int(sizeof(setupParams) / sizeof(setupParams[0]));

enum Said { Nothing, SongFull, ChordAdded, PresetAdded, ChordRemoved, SongRestored, SongEmpty, PickChord, SongCleared, Saving, MidiSaved, ProgressionSaved, PresetSaved, NoCard, SaveFailed, PadsOff, GenreFull };
enum SaveJob { SaveMidi, SaveProgression, SavePreset, ClearSong, SAVES };

std::string pluginPath;
std::atomic<int> living {0}; // plug-ins made and not destroyed

struct P {
    clap_plugin_t api {};
    const clap_host_t* host = nullptr;
    const sample_screen_host_t* scr = nullptr;
    const sample_screen_host_2_t* scr2 = nullptr;
    const clap_host_params_t* hp = nullptr;
    const clap_host_state_t* hs = nullptr;

    // Shared by the audio thread and the host's screen thread.
    std::atomic<int> val[PARAMS];
    std::atomic<uint64_t> list[MAX] {};
    std::atomic<int> count {0}, page {0}, source {FromPreset}, used {FromPreset}, lastpad {-1}, lastSource {-1}, bank {0}, playingSlot {-1}, virt {-1}, preview {LoopOff}, revision {1};
    std::atomic<uint64_t> last {0}, slotAudition {0};
    std::atomic<int> said {Nothing}, saidNumber {0}, saveRow {0}, setupRow {0};
    std::atomic<bool> strip {false}, rescanWanted {false};
    std::atomic<int> genrePlace[GENRES] {}; // the preset last picked in each genre

    // The screen thread's.
    uint64_t undoList[MAX] {}; int undoCount = -1;
    struct Shown { int revision = -1, bank = -1; uint32_t w = 0, h = 0, area = 9; int pots[3] {-2, -2, -2}, live[3] {-1, -1, -1}; } shown;
    uint32_t leds[16] {}; bool ledsOn = false; int keysSaid = -1;
    std::thread worker; std::atomic<bool> saving {false}; // a card can take a second: never on the screen thread

    // The audio thread's.
    double sampleRate = 48000, tempo = 120, remaining = 0, sinceStart = 0;
    bool transportWasPlaying = false, locked = false;
    std::atomic<int> looping {LoopOff}; // the screen reads it
    int inputWas = 1, playSlot = -1, heldKey = -1, heldChannel = 0, heldPort = 0, virtualFrames = 0;
    int sounding[8] {}, nSound = 0;
    int refreshFrames = 0, refreshed = 0;

    ~P() { --living; }
    P() { ++living; for (int i = 0; i < PARAMS; ++i) val[i] = def[i]; }
    int v(int i) const { return val[i].load(); }

    // ---- What there is to play ----
    const Preset* preset() const { return findPreset(v(Genre), v(PresetNo)); }
    int transpose(const Preset& q) const { return v(PresetKey) ? mod(v(Tonic) - q.key + 5, 12) - 5 : 0; }
    Chord presetChord(int i) const {
        const auto* q = preset();
        if (!q || i < 0 || i >= q->n) return {};
        Chord c = q->raw ? moved(unpack(q->chords[i]), transpose(*q), v(Octave))
                         : voiced([&](int j) { return unpack(q->chords[j]); }, i, v(VoicingP), transpose(*q), v(Octave));
        c.bass |= v(RootExtra);
        return c;
    }
    std::string presetName(int i) const { // as written, C/E included, whatever the voicing
        const auto* q = preset();
        if (!q || i < 0 || i >= q->n) return {};
        const int d = transpose(*q);
        Chord c = unpack(q->chords[i]);
        const bool slash = c.notes[0] < 48 && !q->raw;
        c = moved(c, d, 0);
        if (slash) while (c.notes[0] >= 48) c.notes[0] -= 12;
        else if (!q->raw) c = moved(c, 0, 1);
        return chordName(c, mod(q->key + d, 12), q->minor);
    }
    Chord entry(int i) const { return i >= 0 && i < count.load() ? unpack(list[i].load()) : Chord {}; }
    Chord palette(int i) const { return i >= 0 && i < NC ? candidate(i, v(Style), v(Tonic), v(Scale), v(NewLength)) : Chord {}; }
    int padSource() const { const int s = v(PadsPlay); return s ? s - 1 : source.load(); }
    Chord padChord(int i) const { const int s = padSource(); return s == FromPreset ? presetChord(i) : s == FromSong ? entry(i) : palette(i); }
    int padCount() const { const int s = padSource(); const auto* q = preset(); return s == FromPreset ? (q ? q->n : 0) : s == FromSong ? count.load() : NC; }
    int loopCount(int mode) const { const auto* q = preset(); return mode == LoopSong ? count.load() : q ? q->n : 0; }
    Chord loopChord(int mode, int i) const { return mode == LoopSong ? entry(i) : presetChord(i); }
    int loopLength(int mode, int i) const { // without voicing it
        if (mode == LoopSong) return entry(i).length;
        const auto* q = preset();
        return q && i < q->n ? unpack(q->chords[i]).length : 16;
    }

    // ---- Telling the host ----
    void redraw(uint32_t flags = 0) { ++revision; if (scr && scr->redraw) scr->redraw(host, flags); }
    void dirty() { if (hs && hs->mark_dirty) hs->mark_dirty(host); }
    void rescan() { if (hp && hp->rescan) hp->rescan(host, CLAP_PARAM_RESCAN_VALUES); }
    void say(int what, int number = 0) { saidNumber = number; said = what; }

    // ---- Parameters ----
    int slot() const { return std::clamp(v(Slot), 0, std::max(0, count.load() - 1)); }
    void select(int x) {
        val[Slot] = std::clamp(x, 0, std::max(0, count.load() - 1));
        if (count.load()) { const Chord c = entry(slot()); val[Length] = c.length; val[SlotBass] = c.bass; }
    }
    int dial() const { const int n = numPresets(v(Genre)); return n > 1 ? int(std::lround(v(PresetNo) * 127. / (n - 1))) : 0; }
    int get(int i) const { return i == PresetDial ? dial() : v(i); }
    void clearLast() { lastpad = -1; last = 0; lastSource = -1; }
    void set(int i, int x) {
        if (i < 0 || i >= PARAMS) return;
        x = std::clamp(x, lo[i], hi[i]);
        if (i == PresetDial) { i = PresetNo; x = int(std::lround(x * std::max(0, numPresets(v(Genre)) - 1) / 127.)); }
        if (i == PresetNo) { x = std::clamp(x, 0, std::max(0, numPresets(v(Genre)) - 1)); genrePlace[v(Genre)] = x; }
        const int old = v(i);
        val[i] = x;
        if (i == Slot) select(x);
        if (i == Genre && x != old) val[PresetNo] = std::clamp(genrePlace[x].load(), 0, std::max(0, numPresets(x) - 1));
        if (x != old && (i <= Scale || i == Genre || i == PresetNo)) clearLast();
        if ((i == Length || i == SlotBass) && count.load()) {
            Chord c = entry(slot());
            if (c.n) { (i == Length ? c.length : c.bass) = x; list[slot()] = pack(c); }
        }
        if (x != old) ++revision;
    }
    void walkPresets(int by) { // on into the next genre at either end
        int g = v(Genre), i = v(PresetNo) + by;
        for (int guard = 0; guard < 4 * GENRES; ++guard) {
            const int n = numPresets(g);
            if (i >= n) { i -= n; g = mod(g + 1, GENRES); } else if (i < 0) { g = mod(g - 1, GENRES); i += numPresets(g); } else break;
        }
        genrePlace[g] = i;
        if (g != v(Genre)) set(Genre, g);
        set(PresetNo, i);
    }
    // The pads play the page in view; on SAVE and SETUP the last page something was done on, not one only passed by.
    void go(int to) { page = to; const int now = to <= PageChords ? to : used.load(); if (source != now) clearLast(); source = now; }
    void use() { if (page.load() <= PageChords) used = page.load(); }

    // ---- The song ----
    void keepUndo() { undoCount = count.load(); for (int i = 0; i < undoCount; ++i) undoList[i] = list[i].load(); }
    void undo() {
        if (undoCount < 0) return;
        for (int i = 0; i < undoCount; ++i) list[i] = undoList[i];
        count = undoCount; undoCount = -1; select(count.load() - 1); say(SongRestored); dirty();
    }
    void addChord() { // after the slot in hand
        const Chord c = unpack(last.load()); const int n = count.load();
        if (!valid(c)) { say(PickChord); return; }
        if (n == MAX) { say(SongFull); return; }
        keepUndo();
        const int at = n ? slot() + 1 : 0;
        for (int i = n; i > at; --i) list[i] = list[i - 1].load();
        list[at] = pack(c); count = n + 1; select(at); say(ChordAdded, at + 1); dirty();
    }
    void addPreset() {
        const auto* q = preset(); const int n = count.load();
        if (!q) return;
        if (n + q->n > MAX) { say(SongFull); return; }
        keepUndo();
        for (int i = 0; i < q->n; ++i) list[n + i] = pack(presetChord(i));
        count = n + q->n; select(n); say(PresetAdded, q->n); dirty();
    }
    void eraseSlot() {
        const int n = count.load(), at = slot();
        if (!n) { say(SongEmpty); return; }
        keepUndo();
        for (int i = at; i < n - 1; ++i) list[i] = list[i + 1].load();
        count = n - 1; select(at); say(ChordRemoved); dirty();
    }
    void swapSlot(int by) { // the chord in hand one place on or back
        const int at = slot(), to = at + by;
        if (to < 0 || to >= count.load()) return;
        const uint64_t a = list[at]; list[at] = list[to].load(); list[to] = a; select(to); dirty();
    }
    void auditionSlot() { if (!count.load()) { say(SongEmpty); return; } if (!v(PadInput)) { say(PadsOff); return; } slotAudition = pack(entry(slot())); }
    void toggleLoop() {
        if (preview.load()) { preview = LoopOff; return; }
        if (!v(PadInput)) { say(PadsOff); return; }
        const int pg = page.load();
        const int mode = pg == PagePresets || (pg >= PageSave && !count.load()) ? LoopPreset : LoopSong;
        if (!loopCount(mode)) { say(SongEmpty); return; }
        preview = mode;
    }

    // ---- Saving: what to save is read here, the card is written by the worker ----
    void save(int job) {
        if (job == ClearSong) { if (!count.load()) { say(SongEmpty); return; } keepUndo(); count = 0; if (preview == LoopSong) preview = LoopOff; select(0); say(SongCleared); dirty(); return; }
        if (saving.exchange(true)) return;
        const int mode = count.load() ? LoopSong : LoopPreset;
        const auto* q = preset();
        Chords chords;
        for (int i = 0; i < loopCount(mode); ++i) { const Chord c = loopChord(mode, i); if (valid(c)) chords.push_back(c); }
        const bool minor = mode == LoopPreset && q ? q->minor : minorMode[v(Scale)];
        const int tonic = mode == LoopPreset && q && !v(PresetKey) ? q->key : v(Tonic);
        if (chords.empty()) { saving = false; say(SongEmpty); return; }
        if (job == SavePreset && numPresets(MINE) >= PRESETS) { saving = false; say(GenreFull); return; }
        if (worker.joinable()) worker.join();
        say(Saving);
        const double bpm = tempoShown.load();
        worker = std::thread([this, job, chords, minor, tonic, bpm] {
            int result = SaveFailed, number = 0;
            try {
                const auto card = locateCard(pluginPath);
                if (card.empty()) result = NoCard;
                else if (job == SaveMidi) { number = writeNumbered(card / "MIDI", "Progressor", ".mid", [&](int) { return midiFile(chords, bpm); }); if (number) result = MidiSaved; }
                else if (job == SaveProgression) {
                    const Chords pads(chords.begin(), chords.begin() + std::min<long>(48, long(chords.size()))); // Prog has 48 pads
                    number = writeNumbered(card / "Progressions", "Progressor", ".progression", [&](int i) { char name[32]; snprintf(name, sizeof name, "Progressor %03d", i); return progressionFile(pads, name, tonic, minor); });
                    if (number) result = ProgressionSaved;
                } else {
                    Preset mine; mine.key = tonic; mine.minor = minor; mine.raw = true; mine.n = int(chords.size());
                    for (int i = 0; i < mine.n; ++i) mine.chords[i] = pack(chords[size_t(i)]);
                    number = writeNumbered(card / "Progressor" / "Presets" / genres[MINE], "SAVED", ".prg", [&](int) { return savedText(mine); });
                    snprintf(mine.label, sizeof mine.label, "SAVED_%03d", number);
                    if (number && publish(MINE, mine)) result = PresetSaved;
                }
            } catch (...) { result = SaveFailed; }
            say(result, number); saving = false; redraw();
        });
    }
    std::atomic<double> tempoShown {120};
};
P& get(const clap_plugin_t* p) { return *static_cast<P*>(p->plugin_data); }

// ---- Notes out ----
bool note(const clap_output_events_t* o, uint32_t t, int key, bool on, double vel = 0) {
    clap_event_note_t e {};
    e.header = {sizeof e, t, CLAP_CORE_EVENT_SPACE_ID, uint16_t(on ? CLAP_EVENT_NOTE_ON : CLAP_EVENT_NOTE_OFF), 0};
    e.note_id = -1; e.port_index = 0; e.channel = 0; e.key = int16_t(key); e.velocity = vel;
    return o && o->try_push(o, &e.header);
}
void stop(P& p, const clap_output_events_t* o, uint32_t t) { // one the host does not take is tried again
    int w = 0;
    for (int i = 0; i < p.nSound; ++i) if (!note(o, t, p.sounding[i], false)) p.sounding[w++] = p.sounding[i];
    p.nSound = w;
}
void start(P& p, const clap_output_events_t* o, uint32_t t, const Chord& c, double vel) {
    stop(p, o, t);
    if (p.nSound) return;
    const auto v = withBass(c);
    for (int i = 0; i < v.n; ++i) if (note(o, t, v.notes[i], true, vel)) p.sounding[p.nSound++] = v.notes[i];
}

// ---- The loop ----
double stepFrames(const P& p) { return p.sampleRate * 15. / p.tempo; }
void playLoopSlot(P& p, const clap_output_events_t* o, uint32_t t, int slot, double frames) {
    p.playSlot = slot; p.playingSlot = slot; ++p.revision;
    const Chord c = p.loopChord(p.looping, slot);
    if (valid(c)) start(p, o, t, c, .78); else stop(p, o, t);
    p.remaining = frames; p.sinceStart = 0;
}
void endLoop(P& p, const clap_output_events_t* o, uint32_t t) {
    p.looping = LoopOff; p.playSlot = -1; p.playingSlot = -1; stop(p, o, t); ++p.revision;
}
// While the host plays, the loop keeps to its bars: the slot and what is left of it, from the song's place.
bool placeAt(const P& p, int mode, double beats, int& slot, double& left) {
    const int n = p.loopCount(mode); int total = 0;
    for (int i = 0; i < n; ++i) total += p.loopLength(mode, i);
    if (total <= 0) return false;
    double at = std::fmod(beats * 4, total); if (at < 0) at += total;
    for (slot = 0; slot < n; ++slot) { const int len = p.loopLength(mode, slot); if (at < len) { left = (len - at) * stepFrames(p); return true; } at -= len; }
    return false;
}
void syncLoop(P& p, const clap_output_events_t* o, const clap_event_transport_t* t, uint32_t frames) {
    int want = p.preview.load();
    if (want && !p.loopCount(want)) { p.preview = LoopOff; want = LoopOff; }
    if (!want) { if (p.looping) endLoop(p, o, 0); return; }
    if (want != p.looping) { p.looping = want; p.playSlot = -1; p.heldKey = -1; p.virtualFrames = 0; }
    if (p.playSlot >= p.loopCount(want)) p.playSlot = -1;
    if (p.locked) {
        int slot = 0; double left = 0;
        if (!placeAt(p, want, t->song_pos_beats / double(CLAP_BEATTIME_FACTOR), slot, left)) return;
        const int next = (slot + 1) % p.loopCount(want);
        // The last block may have ended a hair after the boundary (swing, rounding): that chord has started, once.
        if (p.playSlot == next && p.sinceStart < 2. * frames + 1 && left < 2. * frames + 1) p.remaining = left + p.loopLength(want, next) * stepFrames(p);
        else if (p.playSlot == slot) p.remaining = left;
        else playLoopSlot(p, o, 0, slot, left);
    } else if (p.playSlot < 0) playLoopSlot(p, o, 0, 0, p.loopLength(want, 0) * stepFrames(p));
}
void advance(P& p, const clap_output_events_t* o, uint32_t begin, uint32_t end) {
    if (!p.looping) {
        if (p.virtualFrames > 0) { const int frames = int(end - begin); if (p.virtualFrames < frames) { stop(p, o, begin + uint32_t(p.virtualFrames)); p.virtualFrames = 0; } else p.virtualFrames -= frames; }
        return;
    }
    double at = begin;
    while (p.looping && at + p.remaining < end) {
        at += p.remaining;
        const int n = p.loopCount(p.looping);
        if (n <= 0) { endLoop(p, o, uint32_t(at)); p.preview = LoopOff; return; }
        const int next = (p.playSlot + 1) % n;
        playLoopSlot(p, o, uint32_t(at), next, p.loopLength(p.looping, next) * stepFrames(p));
    }
    p.remaining -= end - at; p.sinceStart += end - at;
}

// ---- Pads ----
void cancel(P& p, const clap_output_events_t* o, uint32_t t) {
    p.preview = LoopOff; p.looping = LoopOff; p.playSlot = -1; p.playingSlot = -1; p.virtualFrames = 0; p.heldKey = -1; stop(p, o, t);
}
void audition(P& p, const clap_output_events_t* o, uint32_t t, int pad, double vel, int key = -1, int ch = 0, int port = 0) {
    const int source = p.padSource();
    const Chord c = p.padChord(pad);
    if (!valid(c)) return;
    cancel(p, o, t);
    if (!p.transportWasPlaying) p.use(); // a clip's notes are nobody's choice
    p.last = pack(c); p.lastpad = pad; p.lastSource = source; p.bank = pad / 16;
    if (source == FromSong) { p.select(pad); p.rescanWanted = true; }
    p.heldKey = key; p.heldChannel = ch; p.heldPort = port;
    start(p, o, t, c, vel);
    if (key < 0) p.virtualFrames = int(p.sampleRate * .38);
    ++p.revision;
}
// PADS: from the base note up. KEYS: the white keys, C3 the first chord, round again after the last.
int keyPad(const P& p, int key) {
    if (p.v(PadInput) == 1) return key - p.v(BaseNote);
    constexpr int white[] = {0, -1, 1, -1, 2, 3, -1, 4, -1, 5, -1, 6};
    const int w = white[mod(key, 12)], n = p.padCount();
    return w < 0 || !n ? -1 : mod(w + 7 * ((key - mod(key, 12)) / 12 - 4), n);
}

void setFrom(P& p, const clap_event_header_t* h) {
    const auto* e = reinterpret_cast<const clap_event_param_value_t*>(h);
    if (e->param_id < PARAMS && std::isfinite(e->value)) p.set(int(e->param_id), int(std::lround(std::clamp(e->value, double(lo[e->param_id]), double(hi[e->param_id])))));
}

clap_process_status process(const clap_plugin_t* pp, const clap_process_t* pr) {
    auto& p = get(pp); const auto* o = pr->out_events; const auto* t = pr->transport;
    if (t && (t->flags & CLAP_TRANSPORT_HAS_TEMPO) && std::isfinite(t->tempo) && t->tempo >= 20 && t->tempo <= 400) {
        if (p.looping && t->tempo != p.tempo) p.remaining *= p.tempo / t->tempo;
        p.tempo = t->tempo;
    } else p.tempo = p.v(Tempo);
    if (p.tempoShown != p.tempo) p.tempoShown = p.tempo;
    const bool playing = t && (t->flags & CLAP_TRANSPORT_IS_PLAYING);
    p.locked = playing && (t->flags & CLAP_TRANSPORT_HAS_BEATS_TIMELINE);
    if (p.transportWasPlaying && !playing) cancel(p, o, 0);
    if (!p.transportWasPlaying && playing && p.v(AutoPlay) && p.v(PadInput) && !p.preview.load()) p.preview = p.count.load() ? LoopSong : LoopPreset;
    p.transportWasPlaying = playing;
    if (p.inputWas != p.v(PadInput)) { cancel(p, o, 0); p.inputWas = p.v(PadInput); }
    if (p.nSound && p.heldKey < 0 && !p.looping && !p.virtualFrames) stop(p, o, 0);
    const int pad = p.virt.exchange(-1);
    if (pad >= 0 && p.v(PadInput)) audition(p, o, 0, pad, .8);
    const Chord solo = unpack(p.slotAudition.exchange(0));
    if (valid(solo) && p.v(PadInput)) { cancel(p, o, 0); start(p, o, 0, solo, .8); p.virtualFrames = std::max(1, int(std::min(solo.length, 16) * stepFrames(p))); }
    syncLoop(p, o, t, pr->frames_count);

    uint32_t pos = 0; const auto* in = pr->in_events;
    for (uint32_t i = 0; in && i < in->size(in); ++i) {
        const auto* h = in->get(in, i);
        if (h->time >= pr->frames_count) continue;
        if (h->time > pos) { advance(p, o, pos, h->time); pos = h->time; }
        if (h->space_id != CLAP_CORE_EVENT_SPACE_ID) continue;
        if (h->type == CLAP_EVENT_PARAM_VALUE) { setFrom(p, h); continue; }
        if (!p.v(PadInput)) { if (o) o->try_push(o, h); continue; }
        bool on = false, off = false, panic = false; int key = -1, ch = 0, port = 0; double vel = 0;
        if (h->type == CLAP_EVENT_NOTE_ON || h->type == CLAP_EVENT_NOTE_OFF || h->type == CLAP_EVENT_NOTE_CHOKE) {
            const auto* e = reinterpret_cast<const clap_event_note_t*>(h);
            key = e->key; ch = e->channel; port = e->port_index; vel = e->velocity; on = h->type == CLAP_EVENT_NOTE_ON && vel > 0; off = !on;
        } else if (h->type == CLAP_EVENT_MIDI) {
            const auto* e = reinterpret_cast<const clap_event_midi_t*>(h); const int st = e->data[0] & 240;
            key = e->data[1] & 127; ch = e->data[0] & 15; port = e->port_index; vel = (e->data[2] & 127) / 127.;
            on = st == 0x90 && vel > 0; off = st == 0x80 || (st == 0x90 && !on); panic = st == 0xB0 && (key == 120 || key == 123);
        }
        if (panic) { cancel(p, o, pos); if (o) o->try_push(o, h); continue; }
        if (on) { const int n = keyPad(p, key); if (n >= 0) audition(p, o, pos, n, vel, key, ch, port); continue; }
        if (off) { if (p.heldKey >= 0 && (key < 0 || key == p.heldKey) && (ch < 0 || ch == p.heldChannel) && (port < 0 || port == p.heldPort)) { stop(p, o, pos); p.heldKey = -1; } continue; }
        if (o) o->try_push(o, h);
    }
    advance(p, o, pos, pr->frames_count);
    p.refreshFrames += int(pr->frames_count);
    if (p.refreshFrames > p.sampleRate * .03) { // a pad, the loop or a parameter changed the picture
        p.refreshFrames = 0;
        const int now = p.revision.load();
        if (now != p.refreshed) { p.refreshed = now; if (p.scr && p.scr->redraw) p.scr->redraw(p.host, 0); }
    }
    return CLAP_PROCESS_CONTINUE;
}
} // namespace

#include "screen.h"

namespace {
// ---- CLAP ----
uint32_t portCount(const clap_plugin_t*, bool) { return 1; }
bool portInfo(const clap_plugin_t*, uint32_t index, bool input, clap_note_port_info_t* o) {
    if (index) return false;
    *o = {}; o->id = input ? 0 : 1; o->supported_dialects = CLAP_NOTE_DIALECT_CLAP | CLAP_NOTE_DIALECT_MIDI; o->preferred_dialect = CLAP_NOTE_DIALECT_CLAP;
    snprintf(o->name, sizeof o->name, "%s", input ? "Notes In" : "Notes Out");
    return true;
}
const clap_plugin_note_ports_t ports {portCount, portInfo};

uint32_t paramCount(const clap_plugin_t*) { return PARAMS; }
bool paramInfo(const clap_plugin_t*, uint32_t id, clap_param_info_t* o) {
    if (id >= PARAMS) return false;
    *o = {}; o->id = id; o->flags = CLAP_PARAM_IS_STEPPED | (id == PresetKey ? 0 : CLAP_PARAM_IS_AUTOMATABLE);
    snprintf(o->name, sizeof o->name, "%s", paramNames[id]);
    o->min_value = lo[id]; o->max_value = hi[id]; o->default_value = def[id];
    return true;
}
bool paramGet(const clap_plugin_t* pp, clap_id id, double* o) { if (id >= PARAMS) return false; *o = get(pp).get(int(id)); return true; }
bool paramText(const clap_plugin_t* pp, clap_id id, double v, char* o, uint32_t n) {
    if (id >= PARAMS || !std::isfinite(v)) return false;
    snprintf(o, n, "%s", valueText(get(pp), int(id), int(std::lround(std::clamp(v, double(lo[id]), double(hi[id]))))).c_str());
    return true;
}
bool textParam(const clap_plugin_t* pp, clap_id id, const char* s, double* v) {
    if (id >= PARAMS) return false;
    for (int i = lo[id]; i <= hi[id]; ++i) if (valueText(get(pp), int(id), i) == s) { *v = i; return true; }
    return false;
}
void flush(const clap_plugin_t* pp, const clap_input_events_t* in, const clap_output_events_t*) {
    auto& p = get(pp);
    for (uint32_t i = 0; in && i < in->size(in); ++i) { const auto* h = in->get(in, i); if (h->space_id == CLAP_CORE_EVENT_SPACE_ID && h->type == CLAP_EVENT_PARAM_VALUE) setFrom(p, h); }
    p.redraw(SAMPLE_SCREEN_RUN);
}
const clap_plugin_params_t params {paramCount, paramInfo, paramGet, paramText, textParam, flush};

// What a project keeps. 0.1 and 0.2 wrote State1, 0.3 State3: both are read.
struct State1 { uint32_t magic = 0x50524731; int32_t val[9] {}; uint32_t n = 0; uint64_t chords[32] {}; };
struct State3 { uint32_t magic = 0x50524733; int32_t val[14] {}; uint32_t n = 0; uint64_t chords[32] {}; };
struct State4 { uint32_t magic = 0x50524734; int32_t val[32] {}; int32_t source = 0; uint32_t n = 0; char preset[32] {}; uint32_t unused = 0; uint64_t chords[MAX] {}; };
static_assert(sizeof(State4) == 4 + 32 * 4 + 4 + 4 + 32 + 4 + MAX * 8, "no padding: it would be saved unset");

bool save(const clap_plugin_t* pp, const clap_ostream_t* o) {
    auto& p = get(pp); State4 s;
    for (int i = 0; i < PARAMS; ++i) s.val[i] = p.v(i);
    s.source = p.source.load();
    if (const auto* q = p.preset()) memcpy(s.preset, q->label, sizeof s.preset);
    s.n = uint32_t(p.count.load());
    for (unsigned i = 0; i < s.n; ++i) s.chords[i] = p.list[i].load();
    for (size_t pos = 0; pos < sizeof s;) { const auto k = o->write(o, reinterpret_cast<const char*>(&s) + pos, sizeof s - pos); if (k <= 0) return false; pos += size_t(k); }
    return true;
}
bool load(const clap_plugin_t* pp, const clap_istream_t* in) {
    auto read = [&](void* to, size_t size) { for (size_t pos = 0; pos < size;) { const auto k = in->read(in, static_cast<char*>(to) + pos, size - pos); if (k <= 0) return false; pos += size_t(k); } return true; };
    auto rest = [&](auto& s) { return read(reinterpret_cast<char*>(&s) + sizeof s.magic, sizeof s - sizeof s.magic); };
    State4 s; uint32_t magic = 0;
    for (int i = 0; i < PARAMS; ++i) s.val[i] = def[i];
    if (!read(&magic, sizeof magic)) return false;
    if (magic == State1 {}.magic) {
        State1 old; if (!rest(old) || old.n > 32) return false;
        std::copy(old.val, old.val + 9, s.val); s.n = old.n; std::copy(old.chords, old.chords + 32, s.chords); s.source = FromPalette;
    } else if (magic == State3 {}.magic) {
        State3 old; if (!rest(old) || old.n > 32) return false;
        std::copy(old.val, old.val + 14, s.val); s.n = old.n; std::copy(old.chords, old.chords + 32, s.chords); s.source = FromPalette; // its pads played CHORDS after a load
        constexpr int genre[] = {0, 17, 17, 16, 8, 2, 20, 1, 19, 5, 18, 13, MINE};
        s.val[Genre] = genre[std::clamp(int(s.val[Genre]), 0, 12)]; s.val[PresetNo] = 0; s.val[PresetKey] = 1;
    } else if (magic != s.magic || !rest(s)) return false;
    if (s.n > MAX) return false;
    for (unsigned i = 0; i < s.n; ++i) if (!valid(unpack(s.chords[i]))) return false;
    auto& p = get(pp);
    p.preview = LoopOff; p.count = 0; p.undoCount = -1;
    for (int i = 0; i < PARAMS; ++i) p.val[i] = std::clamp(int(s.val[i]), lo[i], hi[i]);
    s.preset[sizeof s.preset - 1] = 0; // the preset by its name: a file more on the card moves the others
    if (const auto* q = p.preset(); s.preset[0] && (!q || strcmp(q->label, s.preset) != 0))
        for (int i = 0; i < numPresets(p.v(Genre)); ++i) if (!strcmp(findPreset(p.v(Genre), i)->label, s.preset)) { p.val[PresetNo] = i; break; }
    p.val[PresetNo] = std::clamp(p.v(PresetNo), 0, std::max(0, numPresets(p.v(Genre)) - 1));
    p.genrePlace[p.v(Genre)] = p.v(PresetNo);
    for (unsigned i = 0; i < s.n; ++i) p.list[i] = s.chords[i];
    p.count = int(s.n);
    p.source = std::clamp(int(s.source), 0, 2); p.used = p.source.load(); p.page = p.source.load(); // the page whose chords the pads play
    p.select(p.v(Slot)); p.clearLast(); p.say(Nothing); p.rescan(); p.redraw(SAMPLE_SCREEN_RUN);
    return true;
}
const clap_plugin_state_t state {save, load};

const void* extension(const clap_plugin_t*, const char* id) {
    if (!strcmp(id, CLAP_EXT_NOTE_PORTS)) return &ports;
    if (!strcmp(id, CLAP_EXT_PARAMS)) return &params;
    if (!strcmp(id, CLAP_EXT_STATE)) return &state;
    if (!strcmp(id, SAMPLE_SCREEN_CLAP)) return &screen;
    return nullptr;
}
const char* const features[] = {CLAP_PLUGIN_FEATURE_NOTE_EFFECT, nullptr};
const clap_plugin_descriptor_t desc {CLAP_VERSION_INIT, "yourmind.progressor", "Progressor", "yourmind music", "", "", "", "0.4.0", "Chord progression presets and song editor", features};
const clap_plugin_t* create(const clap_plugin_factory_t*, const clap_host_t* host, const char* id) {
    if (strcmp(id, desc.id)) return nullptr;
    auto* p = new P; p->host = host;
    auto& a = p->api; a.desc = &desc; a.plugin_data = p;
    a.init = [](const clap_plugin_t* pp) {
        auto& p = get(pp); auto ask = [&](const char* id) { return p.host->get_extension(p.host, id); };
        p.scr = static_cast<const sample_screen_host_t*>(ask(SAMPLE_SCREEN_CLAP_HOST));
        p.scr2 = static_cast<const sample_screen_host_2_t*>(ask(SAMPLE_SCREEN_CLAP_HOST_2));
        p.hp = static_cast<const clap_host_params_t*>(ask(CLAP_EXT_PARAMS));
        p.hs = static_cast<const clap_host_state_t*>(ask(CLAP_EXT_STATE));
        return true;
    };
    a.destroy = [](const clap_plugin_t* pp) { auto* p = &get(pp); if (p->worker.joinable()) p->worker.join(); delete p; };
    a.activate = [](const clap_plugin_t* pp, double rate, uint32_t, uint32_t) { get(pp).sampleRate = rate; return true; };
    a.deactivate = [](const clap_plugin_t*) {};
    a.start_processing = [](const clap_plugin_t*) { return true; };
    a.stop_processing = [](const clap_plugin_t* pp) { // what still sounds is ended in the next block
        auto& p = get(pp); p.preview = LoopOff; p.looping = LoopOff; p.playSlot = -1; p.playingSlot = -1; p.heldKey = -1; p.virtualFrames = 0; p.slotAudition = 0; p.virt = -1; p.transportWasPlaying = false;
    };
    a.reset = a.stop_processing; a.process = process; a.get_extension = extension; a.on_main_thread = [](const clap_plugin_t*) {};
    return &a;
}
const clap_plugin_factory_t factory {[](const clap_plugin_factory_t*) -> uint32_t { return 1; },
                                     [](const clap_plugin_factory_t*, uint32_t i) -> const clap_plugin_descriptor_t* { return i ? nullptr : &desc; }, create};
bool init(const char* path) {
    try {
        if (living.load()) return true; // the library opened again beside one that plays: its presets stay
        pluginPath = path ? path : "";
        loadFactory();
        const auto card = locateCard(pluginPath);
        if (!card.empty()) loadUserPresets(card / "Progressor" / "Presets");
    } catch (...) {}
    return true;
}
} // namespace
extern "C" const clap_plugin_entry_t clap_entry {CLAP_VERSION_INIT, init, [] {}, [](const char* id) -> const void* { return strcmp(id, CLAP_PLUGIN_FACTORY_ID) ? nullptr : &factory; }};
