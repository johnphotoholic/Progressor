// SPDX-License-Identifier: MIT
// The preset library: the factory's (presets/factory.txt, built in) and the user's files on the card.
#pragma once
#include "factory_presets.h"
#include "harmony.h"
#include <atomic>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>
#include <vector>

constexpr const char* genres[] = {
    "POP", "POP CLASSICS", "ROCK", "INDIE", "SOUL", "RNB", "FUNK", "DISCO", "JAZZ", "BLUES", "HIP HOP", "TRAP", "LO-FI", "HOUSE", "TRANCE EDM",
    "TECHNO", "AMBIENT", "CINEMA", "DARK", "GAME ANIME", "COUNTRY", "FOLK", "GOSPEL", "LATIN", "REGGAE", "METAL", "CLASSICAL", "WORLD", "MY PRESETS"};
constexpr int GENRES = int(sizeof(genres) / sizeof(genres[0])), MINE = GENRES - 1;
constexpr int PRESETS = 128, PRESET_CHORDS = 64; // most in a genre, most chords in one

struct Preset {
    int n = 0, key = 0;
    bool minor = false;
    bool raw = false; // voiced by hand: played as it is, only transposed
    char label[32] {};
    uint64_t chords[PRESET_CHORDS] {};
};

// Filled before the first plug-in is made; afterwards only added to, each entry before its count.
inline Preset catalog[GENRES][PRESETS];
inline std::atomic<int> catalogCount[GENRES] {};
inline std::mutex catalogLock; // for adding

inline int numPresets(int genre) { return catalogCount[std::clamp(genre, 0, GENRES - 1)].load(std::memory_order_acquire); }
inline const Preset* findPreset(int genre, int i) { return genre >= 0 && genre < GENRES && i >= 0 && i < numPresets(genre) ? &catalog[genre][i] : nullptr; }
inline bool publish(int genre, const Preset& q) {
    std::lock_guard<std::mutex> held(catalogLock);
    const int i = numPresets(genre);
    if (i >= PRESETS || q.n < 1 || q.n > PRESET_CHORDS || q.key < 0 || q.key > 11) return false;
    for (int j = 0; j < q.n; ++j) if (!valid(unpack(q.chords[j]))) return false;
    catalog[genre][i] = q;
    catalogCount[genre].store(i + 1, std::memory_order_release);
    return true;
}

inline std::string upper(std::string s) { for (char& c : s) c = char(std::toupper(static_cast<unsigned char>(c))); return s; }
inline std::string trimmed(const std::string& s) {
    const auto a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}
// A folder's or heading's genre: a genre's own name, one of 0.3's, else MY PRESETS.
inline int genreOf(const std::string& name) {
    const auto want = upper(trimmed(name));
    for (int g = 0; g < GENRES; ++g) if (want == genres[g]) return g;
    constexpr struct { const char* name; int genre; } old[] = {{"DRAMA", 17}, {"60S POP", 1}, {"GAME", 19}, {"LOVE", 5}, {"HORROR", 18}, {"DANCE", 13}};
    for (const auto& o : old) if (want == o.name) return o.genre;
    return MINE;
}

// "Name | Am | Am F C:8 G:8"
inline bool readLine(const std::string& line, Preset& out) {
    const auto a = line.find('|'), b = a == std::string::npos ? a : line.find('|', a + 1);
    if (b == std::string::npos) return false;
    Preset q;
    const auto label = trimmed(line.substr(0, a)), key = trimmed(line.substr(a + 1, b - a - 1));
    const char* k = key.c_str();
    q.key = readRoot(k);
    if (label.empty() || q.key < 0 || (*k && strcmp(k, "m") != 0)) return false;
    q.minor = *k == 'm';
    snprintf(q.label, sizeof q.label, "%s", label.c_str());
    std::istringstream words(line.substr(b + 1));
    for (std::string word; words >> word;) {
        Chord c;
        if (q.n == PRESET_CHORDS || !readChord(word, c)) return false;
        q.chords[q.n++] = pack(c);
    }
    if (!q.n) return false;
    out = q;
    return true;
}
// A list of presets under [GENRE] headings. Returns how many lines could not be read.
inline int loadList(std::istream& in, int genre) {
    int bad = 0;
    for (std::string line; std::getline(in, line);) {
        line = trimmed(line);
        if (line.empty() || line[0] == ';') continue;
        if (line[0] == '[') { genre = genreOf(line.substr(1, line.find(']') - 1)); continue; }
        Preset q;
        if (!readLine(line, q) || !publish(genre, q)) ++bad;
    }
    return bad;
}
inline int loadFactory() {
    for (auto& n : catalogCount) n = 0;
    std::istringstream in(kFactoryPresets);
    return loadList(in, 0);
}

// A saved preset (.prg): "PRG3 <key> <chords>", then per chord: root family length bass n notes...
inline bool readSaved(const std::filesystem::path& path, Preset& out) {
    std::ifstream f(path); std::string magic; Preset q;
    if (!(f >> magic >> q.key >> q.n) || magic != "PRG3" || q.key < 0 || q.key > 11 || q.n < 1 || q.n > PRESET_CHORDS) return false;
    for (int i = 0; i < q.n; ++i) {
        Chord c;
        if (!(f >> c.root >> c.family >> c.length >> c.bass >> c.n) || c.family < 0 || c.family > 31 || c.bass < 0 || c.bass > 7 || c.n < 3 || c.n > 5) return false;
        for (int j = 0; j < c.n; ++j) if (!(f >> c.notes[j])) return false;
        if (!valid(c)) return false;
        q.chords[i] = pack(c);
    }
    std::string word;
    q.minor = (f >> word) && word == "MINOR"; // since 0.4
    q.raw = true;
    snprintf(q.label, sizeof q.label, "%s", path.stem().string().c_str());
    out = q;
    return true;
}
inline std::string savedText(const Preset& q) {
    std::ostringstream out;
    out << "PRG3 " << q.key << " " << q.n << "\n";
    for (int i = 0; i < q.n; ++i) {
        const Chord c = unpack(q.chords[i]);
        out << c.root << " " << c.family << " " << c.length << " " << c.bass << " " << c.n;
        for (int j = 0; j < c.n; ++j) out << " " << c.notes[j];
        out << "\n";
    }
    if (q.minor) out << "MINOR\n";
    return out.str();
}

// The user's files: <folder>/*.txt and *.prg, and those in its folders, which name the genre.
inline void loadUserPresets(const std::filesystem::path& folder) {
    namespace fs = std::filesystem;
    std::error_code ec;
    std::vector<fs::path> files;
    auto look = [&](const fs::path& dir, std::vector<fs::path>* folders) {
        for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
            std::error_code e;
            if (it->path().filename().string().rfind(".", 0) == 0) continue; // macOS leaves ._ files on a card
            if (folders && it->is_directory(e)) folders->push_back(it->path());
            const auto kind = upper(it->path().extension().string());
            if ((kind == ".TXT" || kind == ".PRG") && it->is_regular_file(e) && it->file_size(e) < 1000000) files.push_back(it->path());
        }
    };
    std::vector<fs::path> folders;
    look(folder, &folders);
    for (const auto& f : folders) look(f, nullptr);
    std::sort(files.begin(), files.end());
    for (const auto& path : files) {
        const int genre = path.parent_path() == folder ? MINE : genreOf(path.parent_path().filename().string());
        if (upper(path.extension().string()) == ".TXT") { std::ifstream in(path); loadList(in, genre); continue; }
        Preset q;
        if (readSaved(path, q)) publish(genre, q);
    }
}
