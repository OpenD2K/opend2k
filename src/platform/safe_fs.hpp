#pragma once
// File system helpers that judge the RESULT of an operation, not only the std::error_code it reports, and that go to
// the Win32 "W" calls on Windows when std::filesystem misbehaves.
//
// Why (v0.0.3 Windows 7 report: "I cannot save", "directory could not be created" although the folder was made,
// manually unpacked art packs not found). The release is built with MinGW-w64 (libstdc++); on Windows 7:
//  - CONFIRMED (from our own build files): cmake/windows/opend2k.manifest asks for the UTF-8 code page, which only
//    Windows 10 1903+ honours. On Windows 7 every narrow (char*) path - fs::path(std::string), std::ofstream(path),
//    fopen - is read in the ANSI code page, while SDL_GetPrefPath returns UTF-8: a user name / folder with a
//    non-ASCII letter then names a different (or no) folder. Fix: user_data.hpp hands out the 8.3 short (pure
//    ASCII) form of the data folder when needed (asciiSafeDir), and the helpers here build paths from UTF-8 with
//    the wide API (u8path / toUtf8).
//  - ASSUMED (cannot be tested without a Windows 7 machine): libstdc++'s create_directories / rename / status
//    report an error code although the operation worked (the earlier .download case), or rename onto an existing file
//    fails. Hence: create, then CHECK that the folder exists; write, then READ BACK; move with MoveFileExW, and accept
//    an "error" when the destination is there and the source gone.
// Everything here is header-only and has plain fallbacks for macOS / Linux (where it is just std::filesystem + checks).
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <string>
#include <system_error>
#include <vector>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
// <windows.h> (minwindef.h) defines the 16-bit leftovers `far` / `near` as empty macros, which wreck any
// variable of that name in a file that includes this header (game_test.cpp: `for (int far = 0; ...)`). FAR / NEAR
// stay usable (empty) for Windows headers included later.
#undef far
#undef near
#undef FAR
#undef NEAR
#define FAR
#define NEAR
#include <io.h>
#include <process.h>
#else
#include <unistd.h>
#endif

namespace d2k::platform::safefs {

namespace fs = std::filesystem;

// A UTF-8 std::string as a path. On Windows built from UTF-8 with the wide API, independent of the ANSI code page
// (Windows 7 ignores the manifest's UTF-8 code page); elsewhere a plain path (UTF-8 is native).
inline fs::path u8(const std::string& s) {
#if defined(_WIN32)
    return fs::path(std::u8string(reinterpret_cast<const char8_t*>(s.data()), s.size()));
#else
    return fs::path(s);
#endif
}
inline std::string toUtf8(const fs::path& p) {
#if defined(_WIN32)
    const std::u8string u = p.u8string();
    return std::string(reinterpret_cast<const char*>(u.data()), u.size());
#else
    return p.string();
#endif
}

inline std::string winMessage(unsigned long code) {
    return std::system_category().message(static_cast<int>(code));
}

inline bool isDir(const fs::path& p) {
#if defined(_WIN32)
    const DWORD a = GetFileAttributesW(p.c_str());
    if (a != INVALID_FILE_ATTRIBUTES) return (a & FILE_ATTRIBUTE_DIRECTORY) != 0;
#endif
    std::error_code ec;
    return fs::is_directory(p, ec);
}
inline bool isFile(const fs::path& p) {
#if defined(_WIN32)
    const DWORD a = GetFileAttributesW(p.c_str());
    if (a != INVALID_FILE_ATTRIBUTES) return (a & FILE_ATTRIBUTE_DIRECTORY) == 0;
#endif
    std::error_code ec;
    return fs::is_regular_file(p, ec);
}
inline bool exists(const fs::path& p) { return isDir(p) || isFile(p); }

inline bool fileSize(const fs::path& p, std::uintmax_t& out) {
#if defined(_WIN32)
    WIN32_FILE_ATTRIBUTE_DATA d{};
    if (GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &d)) {
        out = (static_cast<std::uintmax_t>(d.nFileSizeHigh) << 32) | d.nFileSizeLow;
        return true;
    }
#endif
    std::error_code ec;
    out = fs::file_size(p, ec);
    return !ec;
}

// Creates the folder and its parents. TRUE when the folder exists afterwards, whatever the error code said; on
// Windows a second try with CreateDirectoryW per component. `why` = the reason when it is still missing.
inline bool ensureDir(fs::path p, std::string* why = nullptr) {
    if (!p.empty() && !p.has_filename()) p = p.parent_path();  // "a/b/" -> "a/b"
    if (p.empty() || isDir(p)) return true;
    std::error_code ec;
    fs::create_directories(p, ec);
    if (isDir(p)) return true;
    std::string reason = ec ? ec.message() : std::string("the folder was not created");
#if defined(_WIN32)
    std::vector<fs::path> chain;
    for (fs::path q = p; !q.empty() && !isDir(q); q = q.parent_path()) {
        chain.push_back(q);
        if (q == q.parent_path()) break;
    }
    for (auto it = chain.rbegin(); it != chain.rend(); ++it)
        if (!CreateDirectoryW(it->c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) {
            reason = winMessage(GetLastError());
            break;
        }
    if (isDir(p)) return true;
#endif
    if (why) *why = reason;
    return false;
}

// Reads a whole file; false (and `why`) when it cannot be opened.
inline bool readAll(const fs::path& p, std::vector<std::uint8_t>& out, std::string* why = nullptr) {
#if defined(_WIN32)
    std::FILE* f = _wfopen(p.c_str(), L"rb");
#else
    std::FILE* f = std::fopen(p.c_str(), "rb");
#endif
    if (!f) {
        if (why) *why = "cannot open " + toUtf8(p);
        return false;
    }
    out.clear();
    std::uint8_t buf[1 << 16];
    for (std::size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) out.insert(out.end(), buf, buf + n);
    const bool err = std::ferror(f) != 0;
    std::fclose(f);
    if (err && why) *why = "read error in " + toUtf8(p);
    return !err;
}

// Writes the bytes, flushes them to the disk and checks every step. No verification of the result here.
inline bool writeRaw(const fs::path& p, const std::vector<std::uint8_t>& bytes, std::string& why) {
#if defined(_WIN32)
    std::FILE* f = _wfopen(p.c_str(), L"wb");
#else
    std::FILE* f = std::fopen(p.c_str(), "wb");
#endif
    if (!f) {
        why = "cannot create " + toUtf8(p);
        return false;
    }
    bool ok = bytes.empty() || std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
    ok = std::fflush(f) == 0 && ok;
#if defined(_WIN32)
    ok = _commit(_fileno(f)) == 0 && ok;
#else
    ok = fsync(fileno(f)) == 0 && ok;
#endif
    ok = std::fclose(f) == 0 && ok;
    if (!ok) why = "writing failed (disk full or no permission?)";
    return ok;
}

// Moves a file or folder to `to`, replacing an existing FILE. Windows: MoveFileExW (copy + delete across drives,
// retried a few times for antivirus / indexer locks), then std::filesystem, then copy + delete for a file. TRUE when
// the destination exists and the source is gone afterwards, even if a call reported an error.
inline bool movePath(const fs::path& from, const fs::path& to, std::string& why) {
    const bool wasFile = isFile(from);
    auto done = [&] { return !safefs::exists(from) && safefs::exists(to); };
#if defined(_WIN32)
    for (int attempt = 0; attempt < 4; ++attempt) {
        if (MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED | MOVEFILE_WRITE_THROUGH) || done())
            return true;
        why = winMessage(GetLastError());
        Sleep(120u * (attempt + 1));
    }
#endif
    std::error_code ec;
    if (wasFile && isFile(to)) fs::remove(to, ec);  // (POSIX rename replaces; Windows std::rename may not)
    fs::rename(from, to, ec);
    if (!ec || done()) return true;
    why = ec.message();
    if (wasFile) {  // last resort: copy, check the size, delete the source
        std::uintmax_t a = 0, b = 0;
        fs::copy_file(from, to, fs::copy_options::overwrite_existing, ec);
        if (fileSize(from, a) && fileSize(to, b) && a == b) {
            fs::remove(from, ec);
            return true;
        }
    }
    return false;
}

// Test hook: replaces the real write (to simulate a disk that "succeeds" without writing).
struct WriteHooks {
    std::function<bool(const fs::path&, const std::vector<std::uint8_t>&, std::string&)> write;
};

// Atomic, verified save of `bytes` to `path`: temp file next to it, written and flushed, READ BACK and compared,
// moved over the target, the target read back and compared again. A failure leaves the old file and sets `why`.
inline bool writeFileVerified(const fs::path& path, const std::vector<std::uint8_t>& bytes, std::string& why,
                              const WriteHooks* hooks = nullptr) {
    if (path.empty()) {
        why = "no file name";
        return false;
    }
    std::string dirWhy;
    if (!ensureDir(path.parent_path(), &dirWhy)) {
        why = "cannot create the folder " + toUtf8(path.parent_path()) + " (" + dirWhy + ")";
        return false;
    }
#if defined(_WIN32)
    const std::string suffix = ".tmp" + std::to_string(_getpid());
#else
    const std::string suffix = ".tmp" + std::to_string(getpid());
#endif
    fs::path tmp = path;
    tmp += suffix;
    auto fail = [&](const std::string& what) {
        std::error_code ec;
        fs::remove(tmp, ec);
        why = what;
        return false;
    };
    std::string wWhy;
    const bool wrote = hooks && hooks->write ? hooks->write(tmp, bytes, wWhy) : writeRaw(tmp, bytes, wWhy);
    if (!wrote) return fail(wWhy.empty() ? "writing failed" : wWhy);
    auto matches = [&](const fs::path& p, std::string& problem) {
        if (!isFile(p)) {
            problem = "the file does not exist after writing";
            return false;
        }
        std::vector<std::uint8_t> back;
        std::string rWhy;
        if (!readAll(p, back, &rWhy)) {
            problem = rWhy;
            return false;
        }
        if (back.size() != bytes.size()) {
            problem = "only " + std::to_string(back.size()) + " of " + std::to_string(bytes.size()) + " bytes were written";
            return false;
        }
        if (back != bytes) {
            problem = "the data read back differs from what was written";
            return false;
        }
        return true;
    };
    std::string problem;
    if (!matches(tmp, problem)) return fail(problem);
    std::string mWhy;
    if (!movePath(tmp, path, mWhy)) return fail("cannot replace " + toUtf8(path) + " (" + mWhy + ")");
    if (!matches(path, problem)) {
        why = problem;
        return false;
    }
    return true;
}

}  // namespace d2k::platform::safefs
