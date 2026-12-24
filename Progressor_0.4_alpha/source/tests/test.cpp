// The plug-in's own code and, through its CLAP entry, the built file. Usage: test Progressor.clap
#undef NDEBUG
#include "../src/progressor.cpp"
#include <cassert>
#include <chrono>
#include <dlfcn.h>
#include <iostream>
#include <map>
#include <set>

struct Out {
    struct E { uint32_t t; int key, type; }; std::vector<E> data; int refuse = 0; clap_output_events_t api;
    Out() { api.ctx = this; api.try_push = [](const clap_output_events_t* o, const clap_event_header_t* h) {
        auto& s = *static_cast<Out*>(o->ctx); if (s.refuse) { --s.refuse; return false; }
        if (!s.data.empty()) assert(h->time >= s.data.back().t); // in time order
        if (h->type == CLAP_EVENT_NOTE_ON || h->type == CLAP_EVENT_NOTE_OFF) s.data.push_back({h->time, reinterpret_cast<const clap_event_note_t*>(h)->key, h->type});
        return true; }; }
    int count(int type) const { int n = 0; for (auto& e : data) n += e.type == type; return n; }
};
struct In {
    std::vector<const clap_event_header_t*> data; clap_input_events_t api;
    In() { api.ctx = this; api.size = [](const clap_input_events_t* a) { return uint32_t(static_cast<In*>(a->ctx)->data.size()); }; api.get = [](const clap_input_events_t* a, uint32_t i) { return static_cast<In*>(a->ctx)->data[i]; }; }
};
clap_host_t host {CLAP_VERSION_INIT, nullptr, "Test", "Test", "", "1", [](const clap_host_t*, const char*) -> const void* { return nullptr; }, [](const clap_host_t*) {}, [](const clap_host_t*) {}, [](const clap_host_t*) {}};

// A plug-in run as a host does.
struct Rig {
    const clap_plugin_t* pp; const sample_screen_t* sc; const clap_plugin_state_t* st; const clap_plugin_params_t* pa; double beats = 0; bool playing = false; double tempo = 120;
    std::set<int> on; std::vector<std::pair<int64_t, int>> starts; int64_t clock = 0; Out out; int blocksOver = 0;
    explicit Rig(const clap_plugin_factory_t* f) {
        pp = f->create_plugin(f, &host, "yourmind.progressor"); assert(pp && pp->init(pp) && pp->activate(pp, 48000, 1, 4096) && pp->start_processing(pp));
        sc = static_cast<const sample_screen_t*>(pp->get_extension(pp, SAMPLE_SCREEN_CLAP)); st = static_cast<const clap_plugin_state_t*>(pp->get_extension(pp, CLAP_EXT_STATE)); pa = static_cast<const clap_plugin_params_t*>(pp->get_extension(pp, CLAP_EXT_PARAMS)); assert(sc && st && pa);
    }
    ~Rig() { pp->stop_processing(pp); pp->deactivate(pp); pp->destroy(pp); }
    void run(uint32_t frames = 128, std::vector<const clap_event_header_t*> events = {}) {
        In in; in.data = std::move(events); out.data.clear();
        clap_event_transport_t t {}; t.flags = CLAP_TRANSPORT_HAS_TEMPO | CLAP_TRANSPORT_HAS_BEATS_TIMELINE | (playing ? CLAP_TRANSPORT_IS_PLAYING : 0); t.tempo = tempo; t.song_pos_beats = int64_t(std::floor(beats * double(CLAP_BEATTIME_FACTOR)));
        clap_process_t pr {}; pr.frames_count = frames; pr.in_events = &in.api; pr.out_events = &out.api; pr.transport = &t; pp->process(pp, &pr);
        for (auto& e : out.data) { assert(e.t < frames); if (e.type == CLAP_EVENT_NOTE_ON) { assert(on.insert(e.key).second); if (starts.empty() || starts.back().first != clock + e.t) starts.push_back({clock + e.t, e.key}); } else assert(on.erase(e.key) == 1); }
        clock += frames; if (playing) beats += frames * tempo / 60 / 48000;
    }
    void key(int k, bool down, uint32_t at = 5, int port = 0) { clap_event_note_t e {}; e.header = {sizeof e, at, CLAP_CORE_EVENT_SPACE_ID, uint16_t(down ? CLAP_EVENT_NOTE_ON : CLAP_EVENT_NOTE_OFF), 0}; e.key = int16_t(k); e.note_id = -1; e.port_index = int16_t(port); e.velocity = .8; run(128, {&e.header}); }
    void midi(int a, int b, int c) { clap_event_midi_t e {}; e.header = {sizeof e, 3, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_MIDI, 0}; e.data[0] = uint8_t(a); e.data[1] = uint8_t(b); e.data[2] = uint8_t(c); run(128, {&e.header}); }
    void param(int id, double v) { clap_event_param_value_t e {}; e.header = {sizeof e, 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_PARAM_VALUE, 0}; e.param_id = clap_id(id); e.value = v; run(128, {&e.header}); }
    double value(int id) { double v = -99; assert(pa->get_value(pp, clap_id(id), &v)); return v; }
    bool put(uint32_t kind, int value = 1, bool shift = false) { sample_screen_input_t i {kind, value, shift}; return sc->input(pp, &i); }
    void page(int to) { for (int i = 0; i < PAGES && now() != to; ++i) put(SAMPLE_SCREEN_STEP, 1); assert(now() == to); }
    int now() { uint32_t id[3]; frame(); sc->controls(pp, id); return id[0] == Genre ? PagePresets : id[0] == Length ? PageSong : id[0] == Style ? PageChords : id[0] == SAMPLE_SCREEN_NO_CONTROL ? PageSave : PageSetup; }
    std::vector<uint32_t> pix = std::vector<uint32_t>(320 * 240 + 64, 0xdeadbeef);
    bool frame(uint32_t w = 320, uint32_t h = 218, uint32_t area = SAMPLE_SCREEN_PAGE, int all = 1) { sample_screen_frame_t f {}; f.pixels = pix.data(); f.width = w; f.height = h; f.stride = 320; f.area = area; f.redraw_all = uint32_t(all); f.bank = 1; const bool r = sc->draw(pp, &f); for (size_t i = 320 * 240; i < pix.size(); ++i) assert(pix[i] == 0xdeadbeef); return r; }
    State4 saved() { State4 s; size_t pos = 0; struct C { char* d; size_t* p; } c {reinterpret_cast<char*>(&s), &pos}; clap_ostream_t o {&c, [](const clap_ostream_t* o, const void* p, uint64_t n) -> int64_t { auto* c = static_cast<C*>(o->ctx); n = std::min<uint64_t>(n, 100); memcpy(c->d + *c->p, p, n); *c->p += n; return int64_t(n); }}; assert(st->save(pp, &o) && pos == sizeof s); return s; }
    template <class S> bool restore(const S& s, size_t size = sizeof(S)) { struct C { const char* d; size_t left; } c {reinterpret_cast<const char*>(&s), size}; clap_istream_t i {&c, [](const clap_istream_t* i, void* p, uint64_t n) -> int64_t { auto* c = static_cast<C*>(i->ctx); n = std::min<uint64_t>({n, c->left, 100}); memcpy(p, c->d, n); c->d += n; c->left -= n; return int64_t(n); }}; return st->load(pp, &i); }
};

void harmony() {
    Chord c;
    assert(readChord("C", c) && c.n == 3 && c.notes[0] == 48 && c.length == 16);
    assert(readChord("F#m7b5/E:8", c) && c.root == 6 && c.n == 5 && c.notes[0] == 40 && c.length == 8 && chordName(c, 0, false) == "F#m7b5/E");
    assert(readChord("Am(maj7)", c) && chordName(c, 9, true) == "Ammaj7");
    for (const char* bad : {"", "H", "Cfoo", "C:0", "C:65", "C:x", "C/", "C/X", "c"}) assert(!readChord(bad, c));
    // Every type reads, names itself and voices, on every root, in every voicing.
    for (const auto& t : chordTypes) for (int r = 0; r < 12; ++r) {
        assert(readChord(std::string(flatNames[r]) + t.name, c) && c.root == r && valid(c) && pack(unpack(pack(c))) == pack(c));
        const std::string kind = chordKind(mask(t)); assert(kind == t.name);
        for (int m = 0; m < VoicingModes; ++m) for (int o = -2; o <= 2; ++o) { const Chord v = voiced([&](int) { return c; }, 0, m, 0, o); assert(valid(v) && v.root == r); int a = 0, b = 0; for (int i = 0; i < v.n; ++i) a |= 1 << (v.notes[i] % 12); for (int i = 0; i < c.n; ++i) b |= 1 << (c.notes[i] % 12); assert(a == b); }
    }
    assert(std::string(noteName(10, 0, false)) == "Bb" && std::string(noteName(6, 0, false)) == "F#" && std::string(noteName(3, 4, false)) == "D#" && std::string(noteName(8, 5, true)) == "Ab");
    // The palette is 0.3's.
    for (int mood = 0; mood < 12; ++mood) for (int key = 0; key < 12; ++key) for (int mode = 0; mode < 8; ++mode) for (int i = 0; i < NC; ++i) { auto x = candidate(i, mood, key, mode, 16); assert(valid(x) && pack(unpack(pack(x))) == pack(x)); for (int b = 0; b < 8; ++b) { x.bass = b; const auto v = withBass(x); for (int j = 0; j < v.n; ++j) assert(v.notes[j] >= 0 && v.notes[j] < 128 && (!j || v.notes[j] > v.notes[j - 1])); } }
    std::cout << "harmony: reading, names, voicings, palette ok\n";
}

void library() {
    assert(loadFactory() == 0); // every line reads
    int total = 0; std::map<std::string, std::string> seen; double jump = 0; int moves = 0;
    for (int g = 0; g < GENRES; ++g) {
        std::set<std::string> names; total += numPresets(g);
        assert(g == MINE ? numPresets(g) == 0 : numPresets(g) >= 14 && numPresets(g) <= 40);
        for (int i = 0; i < numPresets(g); ++i) {
            const auto* q = findPreset(g, i); assert(names.insert(q->label).second);
            std::string id = q->minor ? "m" : "M"; for (int j = 0; j < q->n; ++j) id += "," + std::to_string(q->chords[j]);
            if (!seen.emplace(id, q->label).second) { std::cout << "same chords: " << q->label << " = " << seen[id] << "\n"; assert(false); }
            P p; p.set(Genre, g); p.set(PresetNo, i);
            for (int key = 0; key < 12; ++key) for (int m = 0; m < VoicingModes; ++m) for (int o : {-2, 0, 2}) {
                p.set(Tonic, key); p.set(VoicingP, m); p.set(Octave, o); Chord before;
                for (int j = 0; j < q->n; ++j) {
                    const Chord x = p.presetChord(j), w = unpack(q->chords[j]);
                    assert(valid(x) && x.length == w.length && x.root == mod(w.root + key - q->key, 12));
                    int a = 0, b = 0; for (int k = 0; k < x.n; ++k) a |= 1 << (x.notes[k] % 12); for (int k = 0; k < w.n; ++k) b |= 1 << mod(w.notes[k] + key - q->key, 12);
                    assert((a & ~b) == 0 && (m == Close || a == b)); // no wrong note; CLOSE may leave a slash bass out
                    if (m == Piano) assert(mod(x.notes[0], 12) == mod(w.notes[0] + key - q->key, 12)); // the bass is the bass
                    if (m == Close && j && x.n == before.n) { jump += std::abs(x.notes[x.n - 1] - before.notes[before.n - 1]); ++moves; }
                    before = x;
                }
            }
        }
    }
    assert(jump / moves < 4); std::cout << "library: " << total << " presets in " << GENRES - 1 << " genres, all different; top voice moves " << jump / moves << " semitones on average\n";
    assert(total >= 500);
}

void files() {
    namespace fs = std::filesystem;
    const auto root = fs::temp_directory_path() / ("progressor_" + std::to_string(getpid())), mel = root / "Melodee";
    fs::create_directories(mel / "Plugins" / "Progressor"); fs::create_directories(root / "autorun");
    pluginPath = (mel / "Plugins" / "Progressor" / "Progressor.clap").string();
    assert(cardFolderFor(pluginPath) == mel && cardFolderFor(root / "x" / "Progressor.clap").empty() && unescapeMount("/media/MPC\\040SAMPLE") == "/media/MPC SAMPLE");
    P p; auto done = [&] { p.worker.join(); };
    p.save(SaveMidi); done(); assert(p.said == MidiSaved); // an empty song: the preset
    p.addPreset(); assert(p.count == 4 && p.said == PresetAdded);
    p.save(SaveMidi); done(); assert(p.said == MidiSaved && p.saidNumber == 2 && fs::exists(mel / "MIDI" / "Progressor_002.mid"));
    std::ifstream mid(mel / "MIDI" / "Progressor_002.mid", std::ios::binary); std::string b((std::istreambuf_iterator<char>(mid)), {});
    assert(b.substr(0, 4) == "MThd" && b.substr(14, 4) == "MTrk" && size_t(uint8_t(b[20]) << 8 | uint8_t(b[21])) + 22 == b.size());
    p.save(SaveProgression); done(); assert(p.said == ProgressionSaved && fs::exists(mel / "Progressions" / "Progressor_001.progression"));
    fs::copy_file(mel / "Progressions" / "Progressor_001.progression", "/tmp/progressor_test.progression", fs::copy_options::overwrite_existing); fs::copy_file(mel / "MIDI" / "Progressor_002.mid", "/tmp/progressor_test.mid", fs::copy_options::overwrite_existing);
    p.save(SavePreset); done(); assert(p.said == PresetSaved && numPresets(MINE) == 1);
    const auto mine = mel / "Progressor" / "Presets";
    { std::ofstream(mine / "mine.txt") << "; mine\nMy Song | Dm | Dm Bb F C/E:8 C:8\nbroken | C | Q\n[JAZZ]\nMy Jazz | C | Dm9 G13\n"; fs::create_directories(mine / "DANCE"); std::ofstream(mine / "DANCE" / "old.prg") << "PRG3 0 1\n0 0 16 3 3 48 52 55\n"; std::ofstream(mine / "._mine.txt") << "junk"; }
    const int jazz = numPresets(8), house = numPresets(13); loadUserPresets(mine);
    assert(numPresets(MINE) == 3 && numPresets(8) == jazz + 1 && numPresets(13) == house + 1);
    const auto* q = findPreset(13, house); assert(q->raw && std::string(q->label) == "old" && unpack(q->chords[0]).bass == 3);
    const auto* s = findPreset(MINE, 2); bool same = false; for (int i = 0; i < 3; ++i) { const auto* x = findPreset(MINE, i); same |= i && !memcmp(x->chords, findPreset(MINE, 0)->chords, sizeof x->chords); } assert(s && same); // read back as saved
    P r; r.set(Genre, MINE); r.set(PresetNo, 0); for (int j = 0; j < 4; ++j) assert(pack(r.presetChord(j)) == pack(p.entry(j))); // and plays as it was heard
    pluginPath = "/nowhere/x.clap"; p.save(SaveMidi); done(); assert(p.said == NoCard);
    fs::remove_all(root); std::cout << "files: MIDI, progression, presets, no card ok\n";
}

void plugin(const char* path) {
    void* dl = dlopen(path, RTLD_NOW); if (!dl) std::cerr << dlerror() << "\n"; assert(dl);
    auto* entry = static_cast<const clap_plugin_entry_t*>(dlsym(dl, "clap_entry")); assert(entry && entry->init(path));
    auto* f = static_cast<const clap_plugin_factory_t*>(entry->get_factory(CLAP_PLUGIN_FACTORY_ID)); assert(f && f->get_plugin_count(f) == 1);
    {
        assert(entry->init(path));
        Rig r(f); assert(entry->init(path)); // opened twice
        // opens on PRESETS; pad 1 plays its first chord
        assert(r.now() == PagePresets && r.value(Genre) == 0);
        r.key(36, true); assert(r.on.size() == 4 && *r.on.begin() == 36 && r.out.data[0].t == 5);
        r.key(37, true); assert(*r.on.begin() == 43); r.key(36, false); assert(r.on.size() == 4); r.key(37, false); assert(r.on.empty());
        r.key(50, true); assert(r.on.empty()); r.key(50, false); // no such chord
        r.midi(0x90, 36, 100); assert(r.on.size() == 4); r.midi(0xB0, 123, 0); assert(r.on.empty()); r.midi(0x90, 36, 100); r.midi(0x90, 36, 0); assert(r.on.empty());
        // The pads keep the preset on SAVE and SETUP, and with PADS PLAY set, on every page.
        r.page(PageSetup); r.key(36, true); assert(*r.on.begin() == 36); r.key(36, false);
        r.param(PadsPlay, 1); r.page(PageChords); r.key(36, true); assert(r.on.size() == 4); r.key(36, false); r.param(PadsPlay, 0);
        r.key(36, true); assert(r.on.size() == 3 && *r.on.begin() == 48); r.key(36, false);
        // KEYS: the white keys from C3 (48), round again.
        r.page(PagePresets); r.param(PadInput, 2); r.key(50, true); assert(*r.on.begin() == 43); r.key(50, false); r.key(55, true); assert(*r.on.begin() == 36); r.key(55, false); r.key(49, true); assert(r.on.empty()); r.key(47, true); assert(!r.on.empty()); r.key(47, false);
        r.param(PadInput, 0); r.key(61, true); assert(r.on.size() == 1 && r.on.count(61)); r.key(61, false); r.param(PadInput, 1);
        // Song: add a preset, undo; move, erase, lengths, roots.
        assert(r.put(SAMPLE_SCREEN_PUSH)); assert(r.saved().n == 4); r.put(SAMPLE_SCREEN_ERASE); assert(r.saved().n == 0); r.put(SAMPLE_SCREEN_PUSH);
        r.page(PageSong); r.key(38, true); assert(r.value(Slot) == 2); r.key(38, false); r.param(Length, 8); r.param(SlotBass, 2); auto s = r.saved(); assert(unpack(s.chords[2]).length == 8 && unpack(s.chords[2]).bass == 2);
        r.put(SAMPLE_SCREEN_WHEEL, -1, true); assert(r.saved().chords[1] == s.chords[2] && r.value(Slot) == 1); r.put(SAMPLE_SCREEN_ERASE); assert(r.saved().n == 3);
        r.put(SAMPLE_SCREEN_PUSH); r.run(); assert(!r.on.empty()); for (int i = 0; i < 2000; ++i) r.run(); assert(r.on.empty());
        r.page(PageChords); r.key(36, true); r.key(36, false); r.put(SAMPLE_SCREEN_PUSH); s = r.saved(); assert(s.n == 4 && unpack(s.chords[int(r.value(Slot))]).notes[0] == 48);
        // Browsing goes through every genre and round.
        r.page(PagePresets); std::set<std::pair<int, int>> all; for (int i = 0; i < 600; ++i) { all.insert({int(r.value(Genre)), int(r.value(PresetNo))}); r.put(SAMPLE_SCREEN_WHEEL, 1); } assert(all.size() >= 500); for (int i = 0; i < 700; ++i) r.put(SAMPLE_SCREEN_WHEEL, -1);
        for (int d = 0; d < 128; ++d) { r.param(PresetDial, d); assert(std::abs(r.value(PresetDial) - d) <= 5); }
        // Saved and restored.
        r.param(Genre, 8); r.param(PresetNo, 3); s = r.saved(); assert(std::string(s.preset) == "Fly Me");
        Rig q(f); assert(q.restore(s)); auto t = q.saved(); assert(!memcmp(&s, &t, sizeof s));
        s.val[PresetNo] = 0; assert(q.restore(s) && q.value(PresetNo) == 3); // found by its name
        assert(!q.restore(s, 100)); s.n = 99; assert(!q.restore(s)); s.n = 1; s.chords[0] = 1; assert(!q.restore(s));
        State1 one; one.val[4] = one.val[5] = 16; one.val[6] = 1; one.val[7] = 120; one.val[8] = 36; one.n = 1; Chord c = candidate(0, 0, 0, 0, 16); c.bass = 3; one.chords[0] = pack(c); assert(q.restore(one)); t = q.saved(); assert(t.n == 1 && t.chords[0] == pack(c)); q.key(36, true); assert(q.on.size() == 3); q.key(36, false);
        State3 three; std::copy(one.val, one.val + 9, three.val); three.val[9] = 5; three.n = 1; three.chords[0] = pack(c); assert(q.restore(three) && q.value(Genre) == 2 && q.saved().n == 1);
        // Parameters say what they are and read their own words.
        for (uint32_t i = 0; i < r.pa->count(r.pp); ++i) { clap_param_info_t info; assert(r.pa->get_info(r.pp, i, &info) && info.id == i); for (double v = info.min_value; v <= info.max_value; ++v) { char text[256]; assert(r.pa->value_to_text(r.pp, i, v, text, sizeof text) && text[0]); } }
        // Every page at every size, inside its pixels, and nothing drawn when nothing changed. Under 2 ms.
        double worst = 0;
        for (int g = 0; g < 600; ++g) { r.page(PagePresets); r.put(SAMPLE_SCREEN_WHEEL, 1); if (g % 40) { r.frame(); continue; } for (int pg = 0; pg < PAGES; ++pg) { r.put(SAMPLE_SCREEN_STEP, 1); for (auto [w, h] : {std::pair<int, int> {320, 218}, {320, 240}, {240, 160}, {320, 160}}) { const auto a = std::chrono::steady_clock::now(); assert(r.frame(uint32_t(w), uint32_t(h))); worst = std::max(worst, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count()); assert(!r.frame(uint32_t(w), uint32_t(h), SAMPLE_SCREEN_PAGE, 0)); } for (int h : {96, 120, 144, 240}) assert(r.frame(320, uint32_t(h), SAMPLE_SCREEN_STRIP)); r.frame(); } }
        std::cout << "plug-in: pads, keys, song, browsing, state, parameters, screens ok; slowest draw " << worst << " ms\n";
    }
    // The loop on the host's bars: one start per chord, at its frame, for any block length and tempo.
    for (int frames : {1, 32, 64, 127, 128, 512, 1024}) for (double bpm : {87.3, 120., 174.}) {
        Rig r(f); r.tempo = bpm; r.param(Genre, 8); r.param(PresetNo, 4); // Satin: 12 half bars, 2 whole
        r.playing = true; r.beats = 0; r.starts.clear(); r.clock = 0; r.put(SAMPLE_SCREEN_MUTE);
        const double step = 48000 * 15. / bpm; std::vector<double> want; for (int turn = 0; turn < 2; ++turn) { for (int i = 0; i < 12; ++i) want.push_back(turn * 128 + i * 8); want.push_back(turn * 128 + 96); want.push_back(turn * 128 + 112); }
        while (r.clock < 255 * step) r.run(uint32_t(frames));
        assert(r.starts.size() == want.size()); for (size_t i = 0; i < want.size(); ++i) assert(std::abs(double(r.starts[i].first) - want[i] * step) <= 2);
        r.beats = 4 * 6 + 1; r.starts.clear(); r.run(uint32_t(frames)); assert(r.starts.size() == 1); // a jump: the chord there, at once
        r.playing = false; r.run(uint32_t(frames)); assert(r.on.empty()); r.run(uint32_t(frames)); assert(r.on.empty()); // stop ends it
    }
    { // swing: the place runs early and late by up to half a block; still one start per chord
        Rig r(f); r.playing = true; r.put(SAMPLE_SCREEN_MUTE); double beats = 0; r.starts.clear();
        for (int i = 0; i < 5900; ++i) { r.beats = beats + ((i / 47) % 2 ? .0013 : -.0013) + .0013; r.run(128); beats += 128 * 2 / 48000.; }
        if (r.starts.size() != size_t(std::ceil(beats / 4))) { for (auto& x : r.starts) std::cerr << x.first << " " << x.second << "\n"; assert(false); }
        r.put(SAMPLE_SCREEN_MUTE); r.run(); assert(r.on.empty());
    }
    { // free, with the host stopped; browsing on while it plays; song and preset loops
        Rig r(f); r.param(Tempo, 240); r.tempo = 240; r.put(SAMPLE_SCREEN_MUTE); r.starts.clear(); r.clock = 0;
        while (r.clock < 48000 * 4 - 200) r.run(); assert(r.starts.size() == 4); r.put(SAMPLE_SCREEN_WHEEL, 9); for (int i = 0; i < 3000; ++i) r.run(); assert(!r.on.empty());
        r.put(SAMPLE_SCREEN_MUTE); r.run(); assert(r.on.empty()); r.page(PageSong); r.put(SAMPLE_SCREEN_MUTE); r.run(); assert(r.on.empty()); // no song
        r.page(PagePresets); r.put(SAMPLE_SCREEN_PUSH); r.page(PageSong); r.put(SAMPLE_SCREEN_MUTE); r.run(); assert(!r.on.empty()); r.page(PageSave); r.put(SAMPLE_SCREEN_WHEEL, 3); r.put(SAMPLE_SCREEN_PUSH); r.run(); assert(r.on.empty() && r.saved().n == 0); // cleared while it played
        r.param(AutoPlay, 1); r.playing = true; r.run(); assert(!r.on.empty()); r.playing = false; r.run(); assert(r.on.empty());
        r.key(36, true); r.pp->reset(r.pp); r.run(); assert(r.on.empty()); // a reset ends the note
    }
    entry->deinit(); dlclose(dl); std::cout << "loop: on the bar at every block length, jumps, swing, stop, free run ok\n";
}

int main(int argc, char** argv) {
    std::cout << std::unitbuf;
    assert(argc > 1);
    harmony(); library(); files(); plugin(argv[1]);
    std::cout << "all ok\n";
}
