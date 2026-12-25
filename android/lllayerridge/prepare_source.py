#!/usr/bin/env python3
"""Apply the reviewed NDK portability patch to LLLayerRidge v0.1.2."""
from pathlib import Path
import sys

root = Path(sys.argv[1]).resolve()

compat = r'''#pragma once
#include <atomic>
#include <functional>
#include <memory>
#include <thread>
#include <type_traits>
#include <utility>
namespace horizon::threading {
struct stop_state { std::atomic_bool requested{false}; };
class stop_token {
public:
    stop_token() = default;
    explicit stop_token(std::shared_ptr<stop_state> s) : state_(std::move(s)) {}
    bool stop_requested() const noexcept { return state_ && state_->requested.load(std::memory_order_acquire); }
private:
    std::shared_ptr<stop_state> state_;
};
class jthread {
public:
    jthread() noexcept = default;
    template<class F> requires std::is_invocable_v<std::decay_t<F>&, stop_token>
    explicit jthread(F&& f) : state_(std::make_shared<stop_state>()),
        thread_([s=state_,fn=std::forward<F>(f)]() mutable { std::invoke(fn,stop_token{s}); }) {}
    jthread(const jthread&) = delete;
    jthread& operator=(const jthread&) = delete;
    jthread(jthread&& o) noexcept : state_(std::move(o.state_)),thread_(std::move(o.thread_)) {}
    jthread& operator=(jthread&& o) noexcept {
        if(this!=&o){ request_stop(); if(thread_.joinable())thread_.join(); state_=std::move(o.state_);thread_=std::move(o.thread_); }
        return *this;
    }
    ~jthread(){ request_stop(); if(thread_.joinable())thread_.join(); }
    bool request_stop() noexcept { return state_ && !state_->requested.exchange(true,std::memory_order_acq_rel); }
    bool joinable() const noexcept { return thread_.joinable(); }
    void join(){thread_.join();}
private:
    std::shared_ptr<stop_state> state_;
    std::thread thread_;
};
}
'''
(root/'src/lod_core/include/horizon/lod_core/threading_compat.hpp').write_text(compat)

thread_files = [
 'src/lod_storage/src/lmdb_sync.hpp',
 'src/leveldb_importer/src/world_importer.cpp',
 'src/leveldb_importer/src/bedrock_leveldb.cpp',
 'src/leveldb_importer/include/horizon/leveldb_importer/bedrock_leveldb.hpp',
 'src/leveldb_importer/include/horizon/leveldb_importer/world_importer.hpp',
 'src/lod_engine/src/lod_engine.cpp',
 'src/lod_engine/src/stream_mesh_workers.hpp',
 'src/lod_engine/src/stream_mesh_workers.cpp',
]
for rel in thread_files:
    p=root/rel; s=p.read_text()
    s=s.replace('std::stop_token','horizon::threading::stop_token').replace('std::jthread','horizon::threading::jthread')
    inc='#include "horizon/lod_core/threading_compat.hpp"\n'
    if 'threading_compat.hpp' not in s:
        lines=s.splitlines(keepends=True); i=1 if lines and lines[0].startswith('#pragma once') else 0
        lines.insert(i,inc); s=''.join(lines)
    p.write_text(s)

# stop_token-aware condition_variable_any is not present in all target NDK libc++ builds.
lmdb=root/'src/lod_storage/src/lmdb_sync.hpp'; s=lmdb.read_text()
s=s.replace('timer_.wait_for(lock, stop, std::chrono::seconds(12), [] { return false; });\n                flush();',
            'timer_.wait_for(lock, std::chrono::seconds(12));\n                if (!stop.stop_requested()) flush();')
s=s.replace('thread_.request_stop();\n        thread_.join();','thread_.request_stop();\n        timer_.notify_all();\n        thread_.join();')
lmdb.write_text(s)

# Port the remaining stop-aware waits in the upstream LOD import coordinator.
engine = root/'src/lod_engine/src/lod_engine.cpp'
s = engine.read_text()
replacements = [
    ('if (importSpace.wait(lock, stop, [&] { return incomingSections.size() < 4; }))',
     'importSpace.wait(lock, [&] { return stop.stop_requested() || incomingSections.size() < 4; });\n            if (!stop.stop_requested() && incomingSections.size() < 4)'),
    ('if (importSpace.wait(lock,stop,[&]{ return incomingSections.size()<4; }))',
     'importSpace.wait(lock, [&] { return stop.stop_requested() || incomingSections.size() < 4; });\n            if (!stop.stop_requested() && incomingSections.size() < 4)'),
    ('if (importSpace.wait(lock, stop, [&] { return incoming.size() < 64; }))',
     'importSpace.wait(lock, [&] { return stop.stop_requested() || incoming.size() < 64; });\n            if (!stop.stop_requested() && incoming.size() < 64)'),
    ('timer.wait_for(lock, stop, 500ms, [] { return false; });',
     'timer.wait_for(lock, 500ms);'),
]
for old, new in replacements:
    if old in s:
        s = s.replace(old, new)
engine.write_text(s)

# NDK libc++ also lacks stop_token overloads for the LOD mesh-worker condition variables.
stream = root/'src/lod_engine/src/stream_mesh_workers.cpp'
s = stream.read_text()
old = 'if (!available_.wait(lock, stop, [&] { return !jobs_.empty(); }) || stop.stop_requested()) return;'
new = 'available_.wait(lock, [&] { return stop.stop_requested() || !jobs_.empty(); });\n            if (stop.stop_requested()) return;'
assert s.count(old) == 1, 'mesh-worker available wait source changed'
s = s.replace(old, new)
old = 'if (!cacheReady_.wait(lock, stop, [&] { return !cacheWrites_.empty(); })) return;'
new = 'cacheReady_.wait(lock, [&] { return stop.stop_requested() || !cacheWrites_.empty(); });\n            if (stop.stop_requested() && cacheWrites_.empty()) return;'
assert s.count(old) == 1, 'mesh cache writer wait source changed'
s = s.replace(old, new)
old = 'cacheReady_.wait_for(lock,stop,std::chrono::milliseconds(250),[&] {return cacheWrites_.size() >= 32;});'
new = 'cacheReady_.wait_for(lock, std::chrono::milliseconds(250), [&] { return stop.stop_requested() || cacheWrites_.size() >= 32; });'
assert s.count(old) == 1, 'mesh cache writer timed wait source changed'
s = s.replace(old, new)
stream.write_text(s)

# POSIX cache lease / rename / unlink implementation; Windows behavior remains untouched.
cache=root/'src/lod_storage/src/cache_library.cpp'; s=cache.read_text()
s=s.replace('#include <windows.h>\n','#ifdef _WIN32\n#include <windows.h>\n#else\n#include <cerrno>\n#include <fcntl.h>\n#include <sys/file.h>\n#include <sys/stat.h>\n#include <unistd.h>\n#endif\n')
s=s.replace('namespace {\nbool cacheName','namespace {\nfs::path withSuffix(fs::path p,const char* suffix){p+=suffix;return p;}\nbool cacheName')
old='''    for (const auto &suffix : {L"", L"-wal", L"-shm", L"-journal", L"-lock"}) {
        const auto file = fs::path(path.wstring() + suffix);
        const auto flags = GetFileAttributesW(file.c_str());
        if (flags == INVALID_FILE_ATTRIBUTES) {
            if (!*suffix || GetLastError() != ERROR_FILE_NOT_FOUND)
                throw std::runtime_error("Cache file unavailable");
        } else if (flags & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY)) {
            throw std::runtime_error("Cache path is not a regular file");
        }
    }
'''
new='''    for (const char* suffix : {"", "-wal", "-shm", "-journal", "-lock"}) {
        const auto file = withSuffix(path,suffix);
#ifdef _WIN32
        const auto flags=GetFileAttributesW(file.c_str());
        if(flags==INVALID_FILE_ATTRIBUTES){if(!*suffix||GetLastError()!=ERROR_FILE_NOT_FOUND)throw std::runtime_error("Cache file unavailable");}
        else if(flags&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY))throw std::runtime_error("Cache path is not a regular file");
#else
        struct stat info{};
        if(::lstat(file.c_str(),&info)!=0){if(*suffix&&errno==ENOENT)continue;throw std::runtime_error("Cache file unavailable");}
        if(!S_ISREG(info.st_mode))throw std::runtime_error("Cache path is not a regular file");
#endif
    }
'''
assert old in s, 'cache checkedFile source changed'
s=s.replace(old,new)
old='''CacheLease::CacheLease(const fs::path &file) {
    const auto name = file.wstring() + L".lock";
    handle_ =
        CreateFileW(name.c_str(), GENERIC_READ | DELETE, 0, nullptr, OPEN_ALWAYS,
                    FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (handle_ == INVALID_HANDLE_VALUE)
        throw std::runtime_error("Cache is in use");
}
CacheLease::~CacheLease() {
    CloseHandle(handle_);
}
'''
new='''CacheLease::CacheLease(const fs::path &file) {
#ifdef _WIN32
    const auto name=file.wstring()+L".lock";
    handle_=CreateFileW(name.c_str(),GENERIC_READ|DELETE,0,nullptr,OPEN_ALWAYS,
        FILE_ATTRIBUTE_TEMPORARY|FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_DELETE_ON_CLOSE,nullptr);
    if(handle_==INVALID_HANDLE_VALUE)throw std::runtime_error("Cache is in use");
#else
    auto name=file;name += ".lock";
    const int fd=::open(name.c_str(),O_CREAT|O_CLOEXEC|O_RDWR,0600);
    if(fd<0)throw std::runtime_error("Cannot open cache lease");
    if(::flock(fd,LOCK_EX|LOCK_NB)!=0){::close(fd);throw std::runtime_error("Cache is in use");}
    handle_=reinterpret_cast<void*>(static_cast<std::intptr_t>(fd)+1);
#endif
}
CacheLease::~CacheLease(){
#ifdef _WIN32
    if(handle_&&handle_!=INVALID_HANDLE_VALUE)CloseHandle(handle_);
#else
    if(handle_){int fd=static_cast<int>(reinterpret_cast<std::intptr_t>(handle_)-1);(void)::flock(fd,LOCK_UN);(void)::close(fd);}
#endif
}
'''
assert old in s, 'CacheLease source changed'
s=s.replace(old,new)
s=s.replace('fs::path(path.wstring() + suffix)','withSuffix(path,suffix)')
s=s.replace('''        if (!MoveFileExW(file.c_str(),dst.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))
            throw std::runtime_error("Cannot replace destination cache");''','''#ifdef _WIN32
        if(!MoveFileExW(file.c_str(),dst.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))throw std::runtime_error("Cannot replace destination cache");
#else
        if(::rename(file.c_str(),dst.c_str())!=0)throw std::runtime_error("Cannot replace destination cache");
#endif''')
s=s.replace('''        fs::remove(fs::path(target.wstring()+L"-lock"));
        if (!DeleteFileW(target.c_str())) throw std::runtime_error("Cache deletion failed");''','''        fs::remove(withSuffix(target,"-lock"));
#ifdef _WIN32
        if(!DeleteFileW(target.c_str()))throw std::runtime_error("Cache deletion failed");
#else
        if(::unlink(target.c_str())!=0)throw std::runtime_error("Cache deletion failed");
#endif''')
s=s.replace('fs::exists(fs::path(target.wstring() + L"-wal")) || fs::exists(fs::path(target.wstring() + L"-journal"))','fs::exists(withSuffix(target,"-wal")) || fs::exists(withSuffix(target,"-journal"))')
s=s.replace('''    if (!DeleteFileW(target.c_str()))
        throw std::runtime_error("Cache deletion failed");''','''#ifdef _WIN32
    if(!DeleteFileW(target.c_str()))throw std::runtime_error("Cache deletion failed");
#else
    if(::unlink(target.c_str())!=0)throw std::runtime_error("Cache deletion failed");
#endif''')
if "fs::path withSuffix(" not in s:
    anchor = "namespace fs = std::filesystem;\nusing namespace offline_io;\nnamespace {\n"
    assert anchor in s, "cache namespace anchor changed"
    s = s.replace(anchor, anchor + "fs::path withSuffix(fs::path p,const char* suffix){p+=suffix;return p;}\nfs::path withSuffix(fs::path p,const wchar_t* suffix){for(;*suffix;++suffix)p+=static_cast<char>(*suffix);return p;}\n", 1)

# The byte-count loop only appends ASCII suffixes; use narrow literals on Android.
s = s.replace('for (const auto &suffix : {L"", L"-wal", L"-shm", L"-journal"}) {\n        std::error_code ec;\n        const auto size = fs::file_size(withSuffix(path,suffix), ec);',
                'for (const auto &suffix : {"", "-wal", "-shm", "-journal"}) {\n        std::error_code ec;\n        const auto size = fs::file_size(withSuffix(path,suffix), ec);')

cache.write_text(s)

# NDK libc++ lacks std::format; fmt is already an upstream package dependency for Android.
for rel in ['src/lod_engine/src/lod_engine.cpp','src/lod_engine/src/voxel_stream.cpp']:
    p=root/rel;s=p.read_text().replace('#include <format>','#include <fmt/format.h>').replace('std::format(','fmt::format(');p.write_text(s)

# Reconfigure the portable project targets for the NDK without building D3D12 / LeviLamina Windows code.
x=root/'xmake.lua';s=x.read_text()
for line in ['set_allowedplats("windows")\n','set_allowedarchs("x64")\n','set_toolchains("clang-cl")\n','set_runtimes("MD")\n','add_cxxflags("/W4", "/utf-8", {tools = {"clang_cl", "cl"}})\n']:
    s=s.replace(line,'')
s=s.replace('add_requires("lmdb 0.9.31")','add_requires("lmdb 0.9.31", "fmt 11.2.0")')
s=s.replace('    add_files("src/lod_engine/src/*.cpp")','    add_files("src/lod_engine/src/*.cpp")\n    add_packages("fmt", {public = true})')
if 'target("lllayerridge_android")' not in s:
    s += '''\n\ntarget("lllayerridge_android")\n    set_kind("shared")\n    add_deps("lod_engine")\n    add_packages("fmt", "nlohmann_json")\n    add_includedirs("android/lllayerridge/src")\n    add_includedirs(os.getenv("PRELOADER_ANDROID_ROOT") .. "/include")\n    add_files("android/lllayerridge/src/*.cpp")\n    add_links("preloader")\n    add_linkdirs(os.getenv("PRELOADER_LIB_DIR"))\n    add_syslinks("log", "android", "EGL", "GLESv3", "dl")\n    add_defines("HORIZON_ANDROID_PORT=1", 'HORIZON_VERSION="0.1.2-android-dev"')\n    add_cxxflags("-fvisibility=hidden", "-fvisibility-inlines-hidden", "-Wall", "-Wextra")\n    set_targetdir("android/lllayerridge/out")\n    set_basename("lllayerridge_android")\ntarget_end()\n'''
x.write_text(s)
print('Prepared Android port sources:',root)

# Final NDK libc++ fallback for condition-variable stop-token waits.
stream = root/'src/lod_engine/src/stream_mesh_workers.cpp'
s = stream.read_text()
s = s.replace('if (!available_.wait(lock, stop, [&] { return !jobs_.empty(); }) || stop.stop_requested()) return;', 'available_.wait_for(lock, std::chrono::milliseconds(250), [&] { return stop.stop_requested() || !jobs_.empty(); });\n            if (stop.stop_requested()) return;')
s = s.replace('if (!cacheReady_.wait(lock, stop, [&] { return !cacheWrites_.empty(); })) return;', 'cacheReady_.wait_for(lock, std::chrono::milliseconds(250), [&] { return stop.stop_requested() || !cacheWrites_.empty(); });\n            if (stop.stop_requested() && cacheWrites_.empty()) return;')
s = s.replace('cacheReady_.wait_for(lock,stop,std::chrono::milliseconds(250),[&] {return cacheWrites_.size() >= 32;});', 'cacheReady_.wait_for(lock, std::chrono::milliseconds(250), [&] { return stop.stop_requested() || cacheWrites_.size() >= 32; });')
if 'available_.wait(lock, stop,' in s or 'cacheReady_.wait(lock, stop,' in s or 'wait_for(lock,stop,' in s:
    raise SystemExit('Unpatched stop-token wait remains in stream_mesh_workers.cpp')
stream.write_text(s)


# Use narrow filesystem suffixes on POSIX. The upstream code used wchar_t suffixes
# because it was Windows-only; Android's std::filesystem::path is UTF-8/native char.
cache = root/'src/lod_storage/src/cache_library.cpp'
s = cache.read_text()
s = s.replace(
    'for (const auto &suffix : {L"", L"-wal", L"-shm", L"-journal", L"-lock"})',
    'for (const char* suffix : {"", "-wal", "-shm", "-journal", "-lock"})')
s = s.replace(
    'for (const auto &suffix : {L"", L"-wal", L"-shm", L"-journal"})',
    'for (const char* suffix : {"", "-wal", "-shm", "-journal"})')
if 'for (const auto &suffix : {L""' in s:
    raise SystemExit('Wide-character suffix list remains in cache_library.cpp')
cache.write_text(s)


# The LevelDB importer also has one stop-token condition_variable_any wait.
# Android libc++ does not implement that overload; use a periodic predicate wait.
p = root/'src/leveldb_importer/src/world_importer.cpp'
s = p.read_text()
old = 'if (!wake.wait(lock, token, [&] { return !jobs.empty(); })) return;'
new = '''if (!wake.wait_for(lock, std::chrono::milliseconds(250),
                                               [&] { return token.stop_requested() || !jobs.empty(); }))
                                continue;
                            if (token.stop_requested()) return;'''
assert s.count(old) == 1, 'LevelDB importer stop-aware wait source changed'
s = s.replace(old, new)
if 'wake.wait(lock, token,' in s or 'wake.wait_for(lock, token,' in s:
    raise SystemExit('Unpatched stop-token wait remains in world_importer.cpp')
p.write_text(s)

# Apply position-independent code to all upstream objects. The Android plugin is a
# shared library, so every object pulled from the portable static libraries must be PIC.
x = root/'xmake.lua'
s = x.read_text()
needle = 'set_languages("cxx20")'
if 'add_cxxflags("-fPIC", {force = true})' not in s:
    assert needle in s, 'Upstream xmake language configuration changed'
    s = s.replace(needle, needle + '\nadd_cxxflags("-fPIC", {force = true})', 1)
x.write_text(s)
