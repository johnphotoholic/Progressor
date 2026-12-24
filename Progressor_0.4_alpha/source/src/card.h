// SPDX-License-Identifier: MIT
// The microSD card: where Melodee's folder is, and files written to it.
#pragma once
#include "harmony.h"
#include <cerrno>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

// Melodee's folder above `start` (a plug-in's own path), or none.
inline std::filesystem::path cardFolderFor(const std::filesystem::path& start) {
    namespace fs = std::filesystem; std::error_code ec;
    auto a = fs::weakly_canonical(start, ec); if (ec) a = start;
    for (; !a.empty() && a != a.parent_path(); a = a.parent_path()) {
        auto name = a.filename().string();
        for (char& c : name) c = char(std::tolower(static_cast<unsigned char>(c)));
        if (name == "melodee" && fs::is_directory(a / "Plugins", ec) && fs::is_directory(a.parent_path() / "autorun", ec)) return a;
    }
    return {};
}
// /proc/mounts writes a space as \040.
inline std::string unescapeMount(const std::string& p) {
    std::string s;
    auto octal = [&](size_t i) { return i < p.size() && p[i] >= '0' && p[i] <= '7'; };
    for (size_t i = 0; i < p.size(); ++i) {
        if (p[i] == '\\' && octal(i + 1) && octal(i + 2) && octal(i + 3)) { s += char((p[i + 1] - '0') * 64 + (p[i + 2] - '0') * 8 + p[i + 3] - '0'); i += 3; }
        else s += p[i];
    }
    return s;
}
// Melodee runs a plug-in from a copy in RAM, so its path says nothing: the mounted card with Melodee's folder on it.
// Two of them, and none is taken: nothing is ever written to a guess.
inline std::filesystem::path locateCard(const std::string& pluginPath) {
    namespace fs = std::filesystem; std::error_code ec;
    std::vector<fs::path> found;
    auto consider = [&](const fs::path& mount) {
        const auto a = mount / "Melodee";
        if (!fs::is_directory(a / "Plugins", ec)) return;
        auto real = fs::weakly_canonical(a, ec);
        if (!ec && std::find(found.begin(), found.end(), real) == found.end()) found.push_back(real);
    };
    std::ifstream mounts("/proc/mounts");
    for (std::string line; std::getline(mounts, line);) {
        std::istringstream in(line); std::string dev, mount, type;
        if (in >> dev >> mount >> type && (type == "vfat" || type == "exfat" || type == "msdos" || type == "fuseblk" || dev.rfind("/dev/", 0) == 0)) consider(unescapeMount(mount));
    }
    if (found.size() == 1) return found.front();
    const auto direct = cardFolderFor(pluginPath);
    if (!direct.empty() && (found.empty() || std::find(found.begin(), found.end(), direct) != found.end())) return direct;
    if (found.size() > 1) return {};
    for (const char* base : {"/media", "/mnt"}) for (fs::directory_iterator it(base, ec), end; !ec && it != end; it.increment(ec)) consider(it->path());
    return found.size() == 1 ? found.front() : fs::path {};
}

// A new file, synced and checked; never over an old one (EEXIST).
inline bool writeVerified(const std::filesystem::path& path, const void* data, size_t size, int& error) {
    const int fd = open(path.c_str(), O_CREAT | O_EXCL | O_WRONLY, 0644);
    if (fd < 0) { error = errno; return false; }
    size_t done = 0; const char* bytes = static_cast<const char*>(data);
    while (done < size) { const ssize_t k = write(fd, bytes + done, size - done); if (k < 0 && errno == EINTR) continue; if (k <= 0) break; done += size_t(k); }
    bool ok = done == size && fsync(fd) == 0;
    const int closed = close(fd); struct stat st {};
    ok = ok && closed == 0 && stat(path.c_str(), &st) == 0 && size_t(st.st_size) == size;
    error = ok ? 0 : EIO;
    if (!ok) unlink(path.c_str());
    return ok;
}
// `<name>_001<ending>` or the first number free; its number, or 0. `make` gives the bytes for a number.
template <class Make> int writeNumbered(const std::filesystem::path& folder, const char* name, const char* ending, Make make) {
    std::error_code ec; std::filesystem::create_directories(folder, ec);
    for (int i = 1; i <= 999; ++i) {
        char file[64]; snprintf(file, sizeof file, "%s_%03d%s", name, i, ending);
        const std::string bytes = make(i); int error = 0;
        if (writeVerified(folder / file, bytes.data(), bytes.size(), error)) return i;
        if (error != EEXIST) return 0;
    }
    return 0;
}

using Chords = std::vector<Chord>;
// A MIDI file, format 0, 480 ticks a quarter.
inline std::string midiFile(const Chords& chords, double tempo) {
    std::string tr;
    auto put = [&](std::initializer_list<int> b) { for (int x : b) tr += char(x); };
    auto wait = [&](unsigned x) { char a[5]; int n = 0; a[n++] = char(x & 127); while (x >>= 7) a[n++] = char((x & 127) | 128); while (n) tr += a[--n]; };
    const int us = int(std::lround(60000000. / tempo));
    put({0, 0xff, 0x51, 3, us >> 16 & 255, us >> 8 & 255, us & 255, 0, 0xff, 0x58, 4, 4, 2, 24, 8});
    for (const auto& c : chords) {
        const auto v = withBass(c);
        for (int j = 0; j < v.n; ++j) { wait(0); put({0x90, v.notes[j], 100}); }
        for (int j = 0; j < v.n; ++j) { wait(j ? 0 : unsigned(c.length) * 120); put({0x80, v.notes[j], 0}); }
    }
    put({0, 0xff, 0x2f, 0});
    std::string b("MThd\0\0\0\6\0\0\0\1\1\340MTrk", 18);
    for (int i = 3; i >= 0; --i) b += char(tr.size() >> (8 * i));
    return b + tr;
}
// An MPC .progression file: Melodee's Prog layout and the MPC's own pads play it. It holds no lengths.
inline std::string progressionFile(const Chords& chords, const std::string& name, int tonic, bool minor) {
    std::ostringstream out;
    out << "{\n    \"progression\": {\n        \"name\": \"" << name << "\",\n        \"rootNote\": \"" << sharpNames[tonic] << "\",\n        \"scale\": \""
        << (minor ? "Minor" : "Major") << "\",\n        \"recordingOctave\": 2,\n        \"chords\": [";
    bool root = false;
    for (size_t i = 0; i < chords.size(); ++i) {
        const auto v = withBass(chords[i]);
        const bool first = !root && chords[i].root == tonic; root |= first;
        out << (i ? "," : "") << "\n            {\"name\": \"" << chordName(chords[i], tonic, minor) << "\", \"role\": \"" << (first ? "Root" : "Normal") << "\", \"notes\": [";
        for (int j = 0; j < v.n; ++j) out << (j ? ", " : "") << v.notes[j];
        out << "]}";
    }
    out << "\n        ]\n    }\n}\n";
    return out.str();
}
