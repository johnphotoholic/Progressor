// SPDX-License-Identifier: MIT
// Progressor's picture and its inputs. Included by progressor.cpp.
#pragma once
#include "font.h"

namespace {
constexpr uint32_t BG = 0x0d1218, PANEL = 0x18222c, CELL = 0x1f2c38, INK = 0xf0f4f7, DIM = 0x8b9ba8, ACC = 0x5ee3b5, ORANGE = 0xffb84d, PICK = 0x1d4d44, NOW = 0x6a4a1c;
constexpr uint32_t padChordLed = 0x1c8a58, padRootLed = 0x5ee3b5, padNowLed = 0xff9a20, padOtherLed = 0x0c2a34;
enum Size { Small, Normal, Big };

struct G {
    uint32_t* pix; int w, h, stride;
    void rect(int x, int y, int a, int b, uint32_t c) { for (int j = std::max(0, y); j < std::min(h, y + b); ++j) for (int i = std::max(0, x); i < std::min(w, x + a); ++i) pix[j * stride + i] = c; }
    void cell(int x, int y, int a, int b, uint32_t c) { rect(x + 1, y, a - 2, b, c); rect(x, y + 1, a, b - 2, c); }
    static int width(const std::string& s, int z) { int n = 0; for (unsigned char c : s) if (c >= 32 && c < 127) n += fonts[z].glyphs[c - 32].advance; return n; }
    // y is the capitals' top. Cut short with dots when it is wider than `room`.
    void text(int x, int y, std::string s, uint32_t ink, int z = Small, int room = 1000) {
        if (width(s, z) > room) { while (!s.empty() && width(s + "..", z) > room) s.pop_back(); s += ".."; }
        const Font& f = fonts[z];
        for (unsigned char c : s) {
            if (c < 32 || c > 126) c = '?';
            const Glyph& g = f.glyphs[c - 32];
            for (int j = 0; j < g.h; ++j) for (int i = 0; i < g.w; ++i) {
                const int px = x + g.x - 8 + i, py = y + g.y - 16 + j; const uint32_t a = f.pixels[g.at + j * g.w + i];
                if (!a || px < 0 || py < 0 || px >= w || py >= h) continue;
                uint32_t& d = pix[py * stride + px]; uint32_t out = 0;
                for (int k = 0; k < 24; k += 8) out |= (((ink >> k & 255) * a + (d >> k & 255) * (255 - a)) / 255) << k;
                d = out;
            }
            x += g.advance;
        }
    }
    void middle(int x, int y, int room, const std::string& s, uint32_t ink, int z) { const int n = width(s, z); text(x + std::max(0, (room - n) / 2), y, s, ink, z, room); }
    void right(int x, int y, const std::string& s, uint32_t ink, int z) { text(x - width(s, z), y, s, ink, z); }
};

std::string num(int x) { return std::to_string(x); }
std::string bars(int steps) { char s[16]; if (steps < 16 && steps % 4 == 0) return steps == 8 ? "1/2 BAR" : steps == 4 ? "1/4 BAR" : "3/4 BAR"; if (steps % 16) snprintf(s, sizeof s, "%d/16", steps); else snprintf(s, sizeof s, steps == 16 ? "1 BAR" : "%d BARS", steps / 16); return s; }
std::string valueText(const P& p, int id, int x) {
    switch (id) {
    case Style: return moods[x];
    case Tonic: { const auto* q = p.preset(); return p.page.load() == PageChords ? keyName(x, minorMode[p.v(Scale)]) : std::string(keyName(x, q && q->minor)) + (q && q->minor ? "m" : ""); }
    case Scale: return modes[x];
    case Slot: return num(x + 1);
    case Length: case NewLength: return bars(x);
    case PadInput: return padInputNames[x];
    case Genre: return genres[x];
    case PresetNo: { const auto* q = findPreset(p.v(Genre), x); return q ? q->label : "-"; }
    case PresetDial: { const int n = numPresets(p.v(Genre)); const auto* q = findPreset(p.v(Genre), int(std::lround(x * std::max(0, n - 1) / 127.))); return q ? q->label : "-"; }
    case PresetKey: return x ? "Transpose" : "Original";
    case RootExtra: case SlotBass: return bassNames[x];
    case VoicingP: return voicingNames[x];
    case PadsPlay: return padsPlayNames[x];
    case AutoPlay: return autoPlayNames[x];
    case Octave: return (x > 0 ? "+" : "") + num(x);
    default: return num(x);
    }
}
constexpr const char* setupNames[] = {"OCTAVE", "EXTRA ROOT", "PAD INPUT", "BASE NOTE", "TEMPO", "PADS PLAY", "AUTO PLAY"};
constexpr const char* setupHelp[] = {"Moves the presets by whole octaves", "Adds the root an octave below, two, or above", "OFF lets notes through. KEYS: white keys", "The note of pad A01 (Drums layout: 36)", "Used when Melodee sends none", "PAGE: the pads play the page you were on", "The loop starts with PLAY, song or preset"};
constexpr const char* saveNames[] = {"MIDI FILE", "MPC PROGRESSION", "MY PRESET", "CLEAR SONG"};
constexpr const char* saveHelp[] = {"Melodee/MIDI, to drop on a clip", "For Melodee's Prog pads", "Into the genre MY PRESETS", "ERASE on PRESETS brings it back"};

void ids(const P& p, uint32_t out[3]) {
    constexpr uint32_t none = SAMPLE_SCREEN_NO_CONTROL;
    constexpr uint32_t table[PAGES][3] = {{Genre, Tonic, VoicingP}, {Length, SlotBass, NewLength}, {Style, Tonic, Scale}, {none, none, none}, {none, none, none}};
    if (p.strip.load()) { out[0] = Genre; out[1] = PresetDial; out[2] = Tonic; return; }
    const int pg = p.page.load();
    for (int i = 0; i < 3; ++i) {
        out[i] = table[pg][i];
        if (pg == PageSetup) { const int at = p.setupRow.load() / 3 * 3 + i; out[i] = at < SETUPS ? uint32_t(setupParams[at]) : none; }
    }
}
const char* knobName(uint32_t id) {
    switch (id) {
    case Style: return "STYLE"; case Tonic: return "KEY"; case Scale: return "SCALE"; case Length: return "LENGTH"; case NewLength: return "NEW LENGTH";
    case Genre: return "GENRE"; case VoicingP: return "VOICING"; case SlotBass: return "ADD ROOT"; case PresetDial: return "PRESET";
    default: for (int i = 0; i < SETUPS; ++i) if (uint32_t(setupParams[i]) == id) return setupNames[i]; return "";
    }
}
// K1 to K3 along the bottom: name, value, where the value is; a pot that has yet to reach it is an orange mark.
constexpr int knobsHeight = 34;
void knobs(G& g, const P& p, const sample_screen_frame_t* f) {
    uint32_t id[3]; ids(p, id);
    const int y = g.h - knobsHeight, w = g.w / 3;
    for (int k = 0; k < 3; ++k) {
        if (id[k] == SAMPLE_SCREEN_NO_CONTROL) continue;
        const int x = w * k + 3, room = w - 6, i = int(id[k]);
        g.cell(x, y, room, knobsHeight - 3, PANEL);
        g.text(x + 6, y + 4, knobName(id[k]), DIM, Small);
        const auto value = valueText(p, i, p.get(i));
        g.text(x + 6, y + 15, value, INK, G::width(value, Normal) <= room - 10 ? Normal : Small, room - 8);
        g.rect(x + 6, y + knobsHeight - 6, (room - 12) * (p.get(i) - lo[i]) / (hi[i] - lo[i]), 2, ACC);
        if (!f->pots_live[k] && f->pots[k] >= 0) g.rect(x + 6 + (room - 14) * f->pots[k] / 127, y + knobsHeight - 8, 2, 5, ORANGE);
    }
}
void header(G& g, const P& p) {
    const int pg = p.page.load();
    g.text(8, 6, pageNames[pg], ACC, Normal);
    for (int i = 0; i < PAGES; ++i) g.cell(g.w / 2 - 34 + i * 14, 9, i == pg ? 11 : 9, 3, i == pg ? ACC : 0x3a4854);
    g.right(g.w - 8, 7, p.count.load() ? "SONG " + num(p.count.load()) : "SONG EMPTY", DIM, Small);
}
std::string sayText(const P& p) {
    char s[48]; const int n = p.saidNumber.load();
    switch (p.said.load()) {
    case SongFull: return "The song is full (64 chords)";
    case ChordAdded: snprintf(s, sizeof s, "Chord %d added to the song", n); return s;
    case PresetAdded: snprintf(s, sizeof s, "%d chords added to the song", n); return s;
    case ChordRemoved: return "Chord removed";
    case SongRestored: return "Song put back as it was";
    case SongEmpty: return "The song is empty";
    case PickChord: return "Play a pad first";
    case SongCleared: return "Song cleared";
    case Saving: return "Saving to the card...";
    case MidiSaved: snprintf(s, sizeof s, "Saved MIDI/Progressor_%03d.mid", n); return s;
    case ProgressionSaved: snprintf(s, sizeof s, "Saved Progressions/Progressor_%03d", n); return s;
    case PresetSaved: snprintf(s, sizeof s, "Saved in MY PRESETS as SAVED_%03d", n); return s;
    case NoCard: return "No card with a Melodee folder found";
    case SaveFailed: return "Not saved: the card could not be written";
    case PadsOff: return "PAD INPUT is OFF (SETUP)";
    case GenreFull: return "MY PRESETS is full";
    default: return {};
    }
}
void line(G& g, const P& p, int y, const std::string& hint, int taken = 0) {
    const auto said = sayText(p);
    g.text(8, y, said.empty() ? hint : said, said.empty() ? DIM : ORANGE, Small, g.w - 16 - (said.empty() ? taken : 0));
}
// The chords of the preset or the song, eight at a time, the one that sounds lit.
void chordStrip(G& g, const P& p, int x0, int y, int width, int rows, int rowH) {
    const auto* q = p.preset(); if (!q) return;
    const int per = 4, seen = per * rows;
    if (q->n <= per) { rowH = std::min(rowH * rows, 40); rows = 1; } // one row has the room of two
    int now = p.looping == LoopPreset ? p.playingSlot.load() : p.lastSource.load() == FromPreset ? p.lastpad.load() : -1;
    if (now >= q->n) now = -1;
    const int from = std::max(0, now) / seen * seen, w = width / per;
    for (int i = from; i < std::min(q->n, from + seen); ++i) {
        const int x = x0 + (i - from) % per * w, yy = y + (i - from) / per * rowH;
        g.cell(x, yy, w - 3, rowH - 3, i == now ? NOW : CELL);
        g.text(x + 4, yy + 4, num(i + 1), i == now ? ORANGE : DIM, Small);
        const int left = i >= 9 ? 17 : 11; const auto name = p.presetName(i);
        g.middle(x + left, yy + (rowH - 3 - (rowH >= 36 ? 12 : 9)) / 2, w - left - 6, name, INK, rowH >= 36 && G::width(name, Big) <= w - left - 6 ? Big : G::width(name, Normal) <= w - left - 6 ? Normal : Small);
    }
}
void presetsPage(G& g, const P& p, int foot) {
    const int genre = p.v(Genre), n = numPresets(genre), at = p.v(PresetNo);
    const int chordRows = foot >= 160 ? 2 : 1, chordH = 25, chordsY = foot - chordRows * chordH - 16;
    const int top = 24, rowH = 18, rows = std::max(1, (chordsY - top - 3) / rowH);
    const int from = std::clamp(at - rows / 2, 0, std::max(0, n - rows));
    for (int r = 0; r < rows && from + r < n; ++r) {
        const int i = from + r, y = top + r * rowH; const auto* q = findPreset(genre, i); const bool in = i == at;
        if (in) g.cell(5, y, g.w - 16, rowH - 1, PICK);
        g.text(11, y + 5, num(i + 1), in ? ACC : 0x7a8996, Small);
        g.text(32, y + 4, q->label, in ? INK : DIM, Normal, g.w - 90);
        g.right(g.w - 17, y + 5, num(q->n) + " CH", in ? ACC : 0x7a8996, Small);
    }
    if (n > rows) { const int h = rows * rowH; g.rect(g.w - 6, top, 2, h, CELL); g.rect(g.w - 6, top + h * from / n, 2, std::max(6, h * rows / n), ACC); }
    if (!n) { g.text(11, top + 6, "No presets of your own yet", INK, Normal); g.text(11, top + 26, "SAVE > MY PRESET puts one here", DIM, Small); }
    chordStrip(g, p, 6, chordsY, g.w - 9, chordRows, chordH);
    line(g, p, foot - 13, p.preview.load() ? "MUTE stop   PUSH add to song   -/+ page" : "MUTE play   PUSH add to song   -/+ page");
}
void songPage(G& g, const P& p, int foot) {
    const int n = p.count.load(), sel = p.slot(), top = 24, rowH = 18, rows = std::max(1, (foot - 18 - top) / rowH);
    const bool minor = minorMode[p.v(Scale)] || (p.preset() && p.preset()->minor);
    const int now = p.looping == LoopSong ? p.playingSlot.load() : -1;
    const int from = std::clamp((now >= 0 ? now : sel) - rows / 2, 0, std::max(0, n - rows));
    int total = 0; for (int i = 0; i < n; ++i) total += p.entry(i).length;
    for (int r = 0; r < rows && from + r < n; ++r) {
        const int i = from + r, y = top + r * rowH; const Chord c = p.entry(i);
        g.cell(5, y, g.w - 10, rowH - 1, i == now ? NOW : i == sel ? PICK : PANEL);
        g.text(11, y + 5, num(i + 1), i == sel ? ACC : DIM, Small);
        g.text(36, y + 4, chordName(c, p.v(Tonic), minor), INK, Normal);
        if (c.bass) g.text(130, y + 5, std::string("ROOT ") + bassNames[c.bass], DIM, Small);
        g.right(g.w - 12, y + 5, bars(c.length), i == sel ? ACC : DIM, Small);
    }
    if (!n) { g.text(11, top + 8, "Your song is empty", INK, Big); g.text(11, top + 34, "PUSH on PRESETS adds a whole progression.", DIM); g.text(11, top + 50, "PUSH on CHORDS adds the chord you played.", DIM); }
    line(g, p, foot - 13, n ? "MUTE loop   PUSH hear   SHIFT+turn move" : "-/+ page", 52);
    if (n && sayText(p).empty()) g.right(g.w - 8, foot - 13, bars(total), ACC, Small);
}
void chordsPage(G& g, const P& p, int foot, int bank, const int* best, int high, bool data) {
    const int top = 24, w = (g.w - 9) / 4, h = (foot - 16 - top) / 4;
    for (int i = 0; i < 16; ++i) {
        const int id = bank * 16 + i; if (id >= NC) continue;
        const int x = 6 + i % 4 * w, y = top + (3 - i / 4) * h;
        const bool now = p.lastSource.load() == FromPalette && p.lastpad.load() == id, likely = data ? best[i] > 1 && best[i] * 10 >= high * 7 : best[i] >= high - 8;
        g.cell(x, y, w - 3, h - 3, now ? NOW : likely ? PICK : PANEL);
        const auto name = chordName(p.palette(id), p.v(Tonic), minorMode[p.v(Scale)]);
        g.middle(x + 2, y + (h - 3 - 9) / 2, w - 7, name, INK, G::width(name, Normal) <= w - 8 ? Normal : Small);
    }
    line(g, p, foot - 13, std::string("BANK ") + char('A' + bank) + "   Green: likely next   PUSH add to song");
}
void savePage(G& g, const P& p, int foot) {
    const int row = p.saveRow.load(), n = p.count.load(); const auto* q = p.preset();
    g.text(8, 26, n ? "SONG, " + num(n) + " CHORDS" : q ? std::string("PRESET ") + q->label + " (song is empty)" : "NOTHING TO SAVE", INK, Small, g.w - 16);
    const int rowH = foot + knobsHeight >= 200 ? 34 : 24;
    for (int i = 0; i < SAVES; ++i) {
        const int y = 40 + i * rowH;
        g.cell(5, y, g.w - 10, rowH - 3, i == row ? PICK : PANEL);
        g.text(13, y + (rowH > 30 ? 6 : 6), saveNames[i], i == row ? INK : DIM, Normal);
        if (rowH > 30) g.text(13, y + 20, saveHelp[i], i == row ? ACC : 0x7a8996, Small);
    }
    line(g, p, g.h - 13, "Turn to choose   PUSH to do it");
}
void setupPage(G& g, const P& p, int foot) {
    const int row = p.setupRow.load(), top = 24, rowH = std::min(19, (foot - 18 - top) / SETUPS);
    for (int i = 0; i < SETUPS; ++i) {
        const int y = top + i * rowH, id = setupParams[i]; const bool in = i / 3 == row / 3;
        g.cell(5, y, g.w - 10, rowH - 1, i == row ? PICK : in ? PANEL : BG);
        g.text(13, y + (rowH - 9) / 2, setupNames[i], in ? INK : DIM, Small);
        g.right(g.w - 13, y + (rowH - 9) / 2, valueText(p, id, p.v(id)), in ? ACC : DIM, Small);
    }
    line(g, p, foot - 13, setupHelp[row]);
}
void stripView(G& g, const P& p) {
    const auto* q = p.preset(); const int foot = g.h - knobsHeight;
    g.text(8, 6, "PROGRESSOR", ACC, Normal);
    g.right(g.w - 8, 7, "PUSH opens it", DIM, Small);
    if (foot >= 90) g.text(8, 24, q ? q->label : "No preset", INK, Big, g.w - 16);
    chordStrip(g, p, 6, foot >= 90 ? 46 : 22, g.w - 9, foot >= 100 ? 2 : 1, foot >= 90 ? std::min(28, (foot - 46) / (foot >= 100 ? 2 : 1)) : foot - 24);
}

bool draw(const void* raw, const sample_screen_frame_t* f) {
    auto& p = get(static_cast<const clap_plugin_t*>(raw));
    if (p.rescanWanted.exchange(false)) p.rescan();
    const bool page = f->area == SAMPLE_SCREEN_PAGE;
    p.strip = !page;
    if (f->bank) p.bank = std::clamp(int(f->bank) - 1, 0, 5);
    const int pg = p.page.load(), bank = p.bank.load(), rev = p.revision.load();
    P::Shown now; now.revision = rev; now.bank = bank; now.w = f->width; now.h = f->height; now.area = f->area;
    for (int k = 0; k < 3; ++k) { now.live[k] = f->pots_live[k]; now.pots[k] = f->pots_live[k] ? -1 : f->pots[k]; }
    if (const int keys = page ? SAMPLE_SCREEN_KEY_MUTE | (pg <= PageChords ? SAMPLE_SCREEN_KEY_ERASE : 0) : 0; keys != p.keysSaid && p.scr && p.scr->keys) { p.keysSaid = keys; p.scr->keys(p.host, uint32_t(keys)); }
    const auto& s = p.shown;
    if (!f->redraw_all && s.revision == now.revision && s.bank == now.bank && s.w == now.w && s.h == now.h && s.area == now.area && !memcmp(s.pots, now.pots, sizeof s.pots) && !memcmp(s.live, now.live, sizeof s.live)) return false;
    p.shown = now;

    // How well each chord of the bank would follow the song so far: advice only.
    int best[16] {}, high = 0; bool data = false;
    const int source = p.padSource();
    if (page && (pg == PageChords || source == FromPalette)) {
        const Chord before = p.entry(p.slot());
        data = p.v(Style) >= 6 && (!before.n || relativeChord(before, p.v(Tonic)) >= 0);
        for (int i = 0; i < 16; ++i) {
            const int id = bank * 16 + i; if (id >= NC) continue;
            const Chord c = p.palette(id); const int prob = data ? statProbability(before, c, p.v(Style), p.v(Tonic)) : -1;
            best[i] = prob >= 0 ? std::max(1, prob) : score(before, c, std::min(p.v(Style), 5), p.v(Tonic)); high = std::max(high, best[i]);
        }
    }
    if (p.scr2 && p.scr2->pads) {
        uint32_t leds[16] {}; const bool on = page && p.v(PadInput) == 1;
        const int sounding = p.looping ? (p.looping == LoopSong ? source == FromSong : source == FromPreset) ? p.playingSlot.load() : -1 : p.lastSource.load() == source ? p.lastpad.load() : -1;
        const int count = p.padCount();
        for (int i = 0; on && i < 16; ++i) {
            const int id = bank * 16 + i; if (id >= count) continue;
            const Chord c = source == FromPalette ? p.palette(id) : source == FromSong ? p.entry(id) : unpack(p.preset()->chords[id]);
            const int home = source == FromPreset ? p.preset()->key : p.v(Tonic);
            const bool likely = data ? best[i] > 1 && best[i] * 10 >= high * 7 : best[i] >= high - 8;
            leds[i] = id == sounding ? padNowLed : source == FromPalette ? (likely ? padChordLed : padOtherLed) : c.root == home ? padRootLed : padChordLed;
        }
        if (on != p.ledsOn || (on && memcmp(leds, p.leds, sizeof leds))) { p.scr2->pads(p.host, on ? leds : nullptr); memcpy(p.leds, leds, sizeof leds); p.ledsOn = on; }
    }

    G g {f->pixels, int(f->width), int(f->height), int(f->stride)};
    g.rect(0, 0, g.w, g.h, BG);
    const int foot = g.h - knobsHeight - 1;
    if (!page) stripView(g, p);
    else {
        header(g, p);
        if (pg == PagePresets) presetsPage(g, p, foot); else if (pg == PageSong) songPage(g, p, foot);
        else if (pg == PageChords) chordsPage(g, p, foot, bank, best, high, data); else if (pg == PageSave) savePage(g, p, foot); else setupPage(g, p, foot);
    }
    knobs(g, p, f);
    return true;
}

// -/+ the page, the encoder what is on it, everywhere. SHIFT + push never comes: Melodee keeps it for its own menu.
bool input(const void* raw, const sample_screen_input_t* in) {
    auto& p = get(static_cast<const clap_plugin_t*>(raw)); const int pg = p.page.load(), by = in->value;
    if (p.said.load() != Saving) p.say(Nothing);
    if (in->kind != SAMPLE_SCREEN_STEP) p.use();
    switch (in->kind) {
    case SAMPLE_SCREEN_STEP: p.go(mod(pg + by, PAGES)); break;
    case SAMPLE_SCREEN_WHEEL:
        if (pg == PagePresets) { if (in->shift) p.set(Genre, mod(p.v(Genre) + by, GENRES)); else p.walkPresets(by); }
        else if (pg == PageSong) { if (in->shift) p.swapSlot(by > 0 ? 1 : -1); else p.select(p.slot() + by); }
        else if (pg == PageChords) {
            const int b = p.bank.load(), old = p.lastSource.load() == FromPalette ? p.lastpad.load() : -1;
            p.virt = std::clamp(old / 16 == b && old >= 0 ? old + by : b * 16, 0, NC - 1);
        } else if (pg == PageSave) p.saveRow = std::clamp(p.saveRow.load() + by, 0, SAVES - 1);
        else p.setupRow = std::clamp(p.setupRow.load() + by, 0, SETUPS - 1);
        break;
    case SAMPLE_SCREEN_PUSH:
        if (pg == PagePresets) p.addPreset(); else if (pg == PageSong) p.auditionSlot(); else if (pg == PageChords) p.addChord();
        else if (pg == PageSave) p.save(p.saveRow.load()); // SETUP has nothing to push; taken all the same, or the host closes the page
        break;
    case SAMPLE_SCREEN_MUTE: p.toggleLoop(); break;
    case SAMPLE_SCREEN_ERASE:
        if (pg == PageSong) p.eraseSlot(); else if (pg == PagePresets || pg == PageChords) p.undo(); else return false;
        break;
    default: return false;
    }
    p.rescan(); p.dirty(); p.redraw(SAMPLE_SCREEN_RUN);
    return true;
}
void controls(const void* raw, uint32_t out[3]) { ids(get(static_cast<const clap_plugin_t*>(raw)), out); }
const sample_screen_t screen {draw, input, controls};
} // namespace
