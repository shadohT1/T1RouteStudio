#pragma once
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <string>

namespace router {
struct Recording {
    uintptr_t stream;
    uint32_t epoch, ms;
    std::string path;

    bool same(const Recording& other) const {
        return stream && stream == other.stream && epoch == other.epoch && path == other.path;
    }
};

// Only write next to the current recording, in the game's recordings directory.
inline bool recordingName(std::string& name) {
    if (name.size() <= 15 || name.size() >= 256 ||
        _strnicmp(name.c_str(), "recordings", 10) ||
        (name[10] != '/' && name[10] != '\\') ||
        name.find_first_of("/\\:*?\"<>|",11) != std::string::npos ||
        _stricmp(name.c_str()+name.size()-4,".rec")) return false;
    name[10] = '\\';
    return true;
}

class Markers {
    Recording start{}, owner{};
    HANDLE file = INVALID_HANDLE_VALUE;
    void close() {
        if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
        file = INVALID_HANDLE_VALUE;
    }
public:
    Markers() = default;
    Markers(const Markers&) = delete;
    Markers& operator=(const Markers&) = delete;
    ~Markers() { close(); }
    bool active(Recording now) const { return recordingName(now.path) && start.same(now); }
    bool pending() const { return start.stream!=0; }
    bool open() const { return pending() || file!=INVALID_HANDLE_VALUE; }
    void cancel() { start = {}; }
    // Keep one handle only while this exact native demo is being recorded.
    // Release it on disconnect so a renamed demo's marks can be moved too.
    void endSession() { cancel(); close(); owner={}; }
    const char* begin(Recording now) {
        if (!now.stream || !recordingName(now.path)) return "Enable Record Demo before connecting.";
        if (start.same(now)) return "Already marking. Finish or cancel first.";
        start = now;
        return "Route started.";
    }
    const char* finish(Recording now) {
        if (!start.stream) return "No route started.";
        if (!recordingName(now.path) || !start.same(now)) {
            cancel();
            return "Recording changed. Route canceled.";
        }
        if (now.ms <= start.ms) return "Wait for the demo clock to advance.";
        if (!owner.same(now) || file == INVALID_HANDLE_VALUE) {
            close();
            // Never append a new session to marks belonging to an older .rec.
            file = CreateFileA((now.path+".t1marks").c_str(), FILE_APPEND_DATA, FILE_SHARE_READ,
                               nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (file == INVALID_HANDLE_VALUE) return "Cannot create markers. Check the recording name and folder.";
            owner = now;
        }
        char line[64];
        int length = sprintf_s(line, "%u\t%u\n", start.ms, now.ms);
        DWORD written = 0;
        if (!WriteFile(file, line, length, &written, nullptr) || written != DWORD(length)) {
            close();
            return "Marker write failed. Check the sidecar.";
        }
        cancel();
        return "Route saved beside the demo. Import after disconnecting.";
    }
};
}
