#include "compiler.h"
#include "ir.h"
#include "ir_builder.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace rift {
namespace {

constexpr std::string_view kGeneratedIncludes =
    "#include <rift/native_runtime.h>\n"
    "#include <cmath>\n"
    "#include <cstdint>\n"
    "#include <cstdio>\n"
    "#include <exception>\n"
    "#include <limits>\n"
    "#include <string>\n"
    "#include <utility>\n"
    "#include <vector>\n";


std::uint64_t fnv1a64Update(std::uint64_t hash, std::string_view data)
{
    for (unsigned char c : data) {
        hash ^= c;
        hash *= 1099511628211ULL;
    }
    return hash;
}

std::uint64_t fnv1a64Init()
{
    return 14695981039346656037ULL;
}

std::string hex64(std::uint64_t value)
{
    static constexpr char digits[] = "0123456789abcdef";
    std::string out(16, '0');
    for (int i = 15; i >= 0; --i) {
        out[static_cast<std::size_t>(i)] = digits[value & 0xf];
        value >>= 4;
    }
    return out;
}

std::string readFileBytes(const std::filesystem::path& path)
{
    std::ifstream in(path, std::ios::binary);
    if (!in) return {};
    std::ostringstream oss;
    oss << in.rdbuf();
    return oss.str();
}

void writeFileBytes(const std::filesystem::path& path, std::string_view content)
{
    std::ofstream out(path, std::ios::binary);
    if (!out) throw std::runtime_error("Cannot write file: " + path.string());
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
}

std::string quoteArg(const std::string& s)
{
    return "\"" + s + "\"";
}

std::string fileFingerprint(const std::filesystem::path& path)
{
    std::error_code ec;
    const auto sz = std::filesystem::file_size(path, ec);
    const auto mt = std::filesystem::last_write_time(path, ec);
    return path.string() + "|" + std::to_string(ec ? 0ULL : static_cast<unsigned long long>(sz)) +
        "|" + std::to_string(ec ? 0LL : static_cast<long long>(mt.time_since_epoch().count()));
}

std::filesystem::path cacheRootDir()
{
    const auto dir = std::filesystem::temp_directory_path() / "rift_native_cache";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    return dir;
}

std::uint64_t currentProcessId()
{
#ifdef _WIN32
    return static_cast<std::uint64_t>(GetCurrentProcessId());
#else
    return 0;
#endif
}

std::uint64_t uniqueTempSeq()
{
    static std::atomic<std::uint64_t> seq{0};
    return seq.fetch_add(1, std::memory_order_relaxed);
}

#ifdef _WIN32
std::wstring widenUtf8(std::string_view input)
{
    if (input.empty()) return {};
    const int needed = MultiByteToWideChar(CP_UTF8, 0, input.data(), static_cast<int>(input.size()), nullptr, 0);
    if (needed <= 0) return {};
    std::wstring out(static_cast<std::size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, input.data(), static_cast<int>(input.size()), out.data(), needed);
    return out;
}

std::string narrowUtf8(const std::wstring& input)
{
    if (input.empty()) return {};
    const int needed = WideCharToMultiByte(CP_UTF8, 0, input.data(), static_cast<int>(input.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0) return {};
    std::string out(static_cast<std::size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, input.data(), static_cast<int>(input.size()), out.data(), needed, nullptr, nullptr);
    return out;
}

std::wstring quoteWinArg(const std::wstring& arg)
{
    if (!arg.empty() && arg.find_first_of(L" \t\n\v\"") == std::wstring::npos) return arg;
    std::wstring out;
    out.push_back(L'"');
    std::size_t backslashes = 0;
    for (wchar_t c : arg) {
        if (c == L'\\') {
            ++backslashes;
        } else if (c == L'"') {
            out.append(backslashes * 2 + 1, L'\\');
            out.push_back(L'"');
            backslashes = 0;
        } else {
            out.append(backslashes, L'\\');
            backslashes = 0;
            out.push_back(c);
        }
    }
    out.append(backslashes * 2, L'\\');
    out.push_back(L'"');
    return out;
}

std::string toUpperAscii(std::string_view input)
{
    std::string out;
    out.reserve(input.size());
    for (unsigned char c : input) out.push_back(static_cast<char>(std::toupper(c)));
    return out;
}

bool isMsvcEnvKey(std::string_view key)
{
    const std::string upper = toUpperAscii(key);
    static constexpr std::array<std::string_view, 11> exact = {
        "PATH", "INCLUDE", "LIB", "LIBPATH", "EXTERNAL_INCLUDE", "EXTERNAL_LIB",
        "PLATFORM", "DEVENVDIR", "COMMANDPROMPTTYPE", "FRAMEWORKVERSION", "FRAMEWORKVERSION64"
    };
    for (auto e : exact) {
        if (upper == e) return true;
    }
    static constexpr std::array<std::string_view, 8> prefixes = {
        "VC", "VS", "WINDOWS", "UNIVERSALCRT", "UCRT", "FRAMEWORK", "NETFX", "DXSDK"
    };
    for (auto p : prefixes) {
        if (upper.starts_with(p)) return true;
    }
    return false;
}

struct CaseInsensitiveLess {
    bool operator()(const std::wstring& a, const std::wstring& b) const noexcept
    {
        return _wcsicmp(a.c_str(), b.c_str()) < 0;
    }
};

std::wstring buildMergedEnvBlock(const std::vector<std::pair<std::string, std::string>>& overrides)
{
    if (overrides.empty()) return {};
    std::map<std::wstring, std::wstring, CaseInsensitiveLess> envMap;
    if (LPWCH raw = GetEnvironmentStringsW()) {
        for (const wchar_t* p = raw; *p; p += wcslen(p) + 1) {
            const std::wstring entry(p);
            const auto eq = entry.find(L'=');
            if (eq != std::wstring::npos && eq > 0) {
                envMap[entry.substr(0, eq)] = entry.substr(eq + 1);
            }
        }
        FreeEnvironmentStringsW(raw);
    }
    for (const auto& [k, v] : overrides) {
        envMap[widenUtf8(k)] = widenUtf8(v);
    }
    std::wstring block;
    for (const auto& [k, v] : envMap) {
        block += k;
        block.push_back(L'=');
        block += v;
        block.push_back(L'\0');
    }
    block.push_back(L'\0');
    return block;
}

int runProcessWin32(const std::wstring& exePath, const std::vector<std::wstring>& args,
    const std::vector<std::pair<std::string, std::string>>& envOverrides,
    bool captureStdoutOnError = false)
{
    std::wstring cmdLine = quoteWinArg(exePath);
    for (const auto& arg : args) {
        cmdLine.push_back(L' ');
        cmdLine += quoteWinArg(arg);
    }
    std::wstring envBlock = buildMergedEnvBlock(envOverrides);

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    HANDLE hReadPipe = nullptr;
    HANDLE hWritePipe = nullptr;
    if (captureStdoutOnError) {
        SECURITY_ATTRIBUTES sa{};
        sa.nLength = sizeof(sa);
        sa.bInheritHandle = TRUE;
        if (CreatePipe(&hReadPipe, &hWritePipe, &sa, 0)) {
            SetHandleInformation(hReadPipe, HANDLE_FLAG_INHERIT, 0);
            si.dwFlags = STARTF_USESTDHANDLES;
            si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
            si.hStdOutput = hWritePipe;
            si.hStdError = hWritePipe;
        }
    }

    PROCESS_INFORMATION pi{};
    const DWORD flags = envBlock.empty() ? 0 : CREATE_UNICODE_ENVIRONMENT;
    const BOOL ok = CreateProcessW(
        exePath.empty() ? nullptr : exePath.c_str(),
        cmdLine.data(),
        nullptr,
        nullptr,
        hWritePipe ? TRUE : FALSE,
        flags,
        envBlock.empty() ? nullptr : envBlock.data(),
        nullptr,
        &si,
        &pi);
    if (hWritePipe) CloseHandle(hWritePipe);
    if (!ok) {
        if (hReadPipe) CloseHandle(hReadPipe);
        throw std::runtime_error("Failed to launch process: " + narrowUtf8(exePath) +
            " (Win32 error " + std::to_string(GetLastError()) + ")");
    }
    std::string captured;
    if (hReadPipe) {
        char buf[4096];
        DWORD readBytes = 0;
        while (ReadFile(hReadPipe, buf, sizeof(buf), &readBytes, nullptr) && readBytes > 0) {
            captured.append(buf, readBytes);
        }
        CloseHandle(hReadPipe);
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD exitCode = 1;
    GetExitCodeProcess(pi.hProcess, &exitCode);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    if (exitCode != 0 && !captured.empty()) {
        std::fwrite(captured.data(), 1, captured.size(), stderr);
    }
    return static_cast<int>(exitCode);
}

std::wstring searchExeInPath(const std::wstring& exeName, const std::wstring* customPath = nullptr)
{
    const wchar_t* pathPtr = customPath ? customPath->c_str() : nullptr;
    DWORD needed = SearchPathW(pathPtr, exeName.c_str(), nullptr, 0, nullptr, nullptr);
    if (needed == 0) return {};
    std::wstring buf(needed, L'\0');
    DWORD written = SearchPathW(pathPtr, exeName.c_str(), nullptr, needed, buf.data(), nullptr);
    if (written == 0) return {};
    buf.resize(written);
    return buf;
}

struct MsvcToolchain {
    std::wstring clExe;
    std::vector<std::pair<std::string, std::string>> envOverrides;
};

std::string findWindowsVcVars64()
{
    const std::vector<std::filesystem::path> vsRoots = {
        "C:/Program Files/Microsoft Visual Studio",
        "C:/Program Files (x86)/Microsoft Visual Studio"
    };
    for (const auto& root : vsRoots) {
        std::error_code ec;
        if (!std::filesystem::exists(root, ec)) continue;
        for (const auto& ver : std::filesystem::directory_iterator(root, ec)) {
            if (!ver.is_directory()) continue;
            for (const auto& ed : std::filesystem::directory_iterator(ver.path(), ec)) {
                const auto bat = ed.path() / "VC" / "Auxiliary" / "Build" / "vcvars64.bat";
                if (std::filesystem::exists(bat, ec)) return bat.string();
            }
        }
    }
    return {};
}

bool parseCachedEnv(const std::string& text, std::vector<std::pair<std::string, std::string>>& out, std::wstring& outClExe)
{
    out.clear();
    outClExe.clear();
    std::wstring capturedPath;
    std::istringstream iss(text);
    std::string line;
    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const auto eq = line.find('=');
        if (eq == std::string::npos || eq == 0) continue;
        std::string key = line.substr(0, eq);
        std::string val = line.substr(eq + 1);
        if (toUpperAscii(key) == "PATH") capturedPath = widenUtf8(val);
        out.emplace_back(std::move(key), std::move(val));
    }
    if (capturedPath.empty()) return false;
    outClExe = searchExeInPath(L"cl.exe", &capturedPath);
    return !outClExe.empty();
}

const MsvcToolchain& resolveMsvcToolchain()
{
    static MsvcToolchain cached;
    static bool initialized = false;
    if (initialized) return cached;

    if (const std::wstring directCl = searchExeInPath(L"cl.exe"); !directCl.empty()) {
        cached.clExe = directCl;
        initialized = true;
        return cached;
    }

    const std::string vcvars = findWindowsVcVars64();
    if (vcvars.empty()) {
        throw std::runtime_error("Could not locate cl.exe or Visual Studio vcvars64.bat");
    }

    const std::string fp = fileFingerprint(vcvars);
    const std::uint64_t envHash = fnv1a64Update(fnv1a64Init(), fp);
    const auto cacheFile = cacheRootDir() / ("msvc_env_" + hex64(envHash) + ".txt");

    std::error_code ec;
    if (std::filesystem::exists(cacheFile, ec)) {
        const std::string text = readFileBytes(cacheFile);
        if (parseCachedEnv(text, cached.envOverrides, cached.clExe)) {
            initialized = true;
            return cached;
        }
    }

    // Cache miss: run vcvars64.bat once and persist the MSVC environment variables.
    const auto captureFile = cacheRootDir() / ("msvc_capture_" + std::to_string(currentProcessId()) + "_" +
        std::to_string(uniqueTempSeq()) + ".txt");
    const std::wstring cmdExe = searchExeInPath(L"cmd.exe");
    std::wstring rawCmd = quoteWinArg(cmdExe) + L" /c \"" + quoteWinArg(widenUtf8(vcvars)) + L" >nul && set\"";
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;
    HANDLE hOut = CreateFileW(captureFile.c_str(), GENERIC_WRITE, FILE_SHARE_READ, &sa,
        CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hOut == INVALID_HANDLE_VALUE) {
        throw std::runtime_error("Cannot create temporary file for MSVC environment capture");
    }
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    si.hStdOutput = hOut;
    si.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    PROCESS_INFORMATION pi{};
    const BOOL ok = CreateProcessW(cmdExe.c_str(), rawCmd.data(), nullptr, nullptr, TRUE, 0, nullptr, nullptr, &si, &pi);
    CloseHandle(hOut);
    if (!ok) {
        std::filesystem::remove(captureFile, ec);
        throw std::runtime_error("Failed to run vcvars64.bat");
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD exitCode = 1;
    GetExitCodeProcess(pi.hProcess, &exitCode);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);

    const std::string rawEnv = readFileBytes(captureFile);
    std::filesystem::remove(captureFile, ec);
    if (exitCode != 0) {
        throw std::runtime_error("vcvars64.bat failed (exit code " + std::to_string(exitCode) + ")");
    }

    std::ostringstream filtered;
    std::istringstream iss(rawEnv);
    std::string line;
    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const auto eq = line.find('=');
        if (eq == std::string::npos || eq == 0) continue;
        const std::string_view key(line.data(), eq);
        if (isMsvcEnvKey(key)) {
            filtered << line << '\n';
        }
    }
    const std::string filteredText = filtered.str();
    if (!parseCachedEnv(filteredText, cached.envOverrides, cached.clExe)) {
        throw std::runtime_error("vcvars64.bat did not expose cl.exe on PATH");
    }

    const auto tmpCache = cacheRootDir() / ("msvc_env_" + hex64(envHash) + "." + std::to_string(currentProcessId()) + ".tmp");
    writeFileBytes(tmpCache, filteredText);
    std::filesystem::rename(tmpCache, cacheFile, ec);
    if (ec) {
        std::filesystem::remove(tmpCache, ec);
    }

    initialized = true;
    return cached;
}

struct PchCache {
    std::filesystem::path dir;
    std::filesystem::path pchFile;
    std::filesystem::path objFile;
};

PchCache ensureMsvcPch(const MsvcToolchain& tc, const std::string& includeDir, const std::vector<std::wstring>& commonFlags)
{
    std::uint64_t hash = fnv1a64Init();
    hash = fnv1a64Update(hash, kGeneratedIncludes);
    hash = fnv1a64Update(hash, fileFingerprint(narrowUtf8(tc.clExe)));
    for (const auto& f : commonFlags) {
        hash = fnv1a64Update(hash, narrowUtf8(f));
        hash = fnv1a64Update(hash, "|");
    }
    static constexpr std::array<std::string_view, 5> headerFiles = {
        "native_runtime.h", "ast.h", "decimal.h", "integer.h", "utf.h"
    };
    const std::filesystem::path riftInc = std::filesystem::path(includeDir) / "rift";
    for (auto h : headerFiles) {
        hash = fnv1a64Update(hash, h);
        hash = fnv1a64Update(hash, readFileBytes(riftInc / h));
    }

    PchCache cache;
    cache.dir = cacheRootDir() / ("pch_" + hex64(hash));
    cache.pchFile = cache.dir / "rift_pch.pch";
    cache.objFile = cache.dir / "rift_pch.obj";
    const auto pchHeader = cache.dir / "rift_pch.h";
    const auto pchSource = cache.dir / "rift_pch.cpp";

    std::error_code ec;
    auto ready = [&](const std::filesystem::path& p) {
        return std::filesystem::exists(p, ec) && std::filesystem::file_size(p, ec) > 0;
    };
    if (ready(pchHeader) && ready(cache.pchFile) && ready(cache.objFile)) {
        return cache;
    }

    std::filesystem::create_directories(cache.dir, ec);
    if (!std::filesystem::exists(pchHeader, ec)) {
        writeFileBytes(pchHeader, std::string("#pragma once\n") + std::string(kGeneratedIncludes));
    }
    if (!std::filesystem::exists(pchSource, ec)) {
        writeFileBytes(pchSource, "#include \"rift_pch.h\"\n");
    }

    const std::string tag = std::to_string(currentProcessId()) + "_" + std::to_string(uniqueTempSeq());
    const auto tmpPch = cache.dir / ("rift_pch." + tag + ".pch");
    const auto tmpObj = cache.dir / ("rift_pch." + tag + ".obj");

    std::vector<std::wstring> args = commonFlags;
    args.push_back(L"/I" + widenUtf8(includeDir));
    args.push_back(L"/I" + widenUtf8(includeDir + "/rift"));
    args.push_back(L"/I" + cache.dir.wstring());
    args.push_back(L"/Ycrift_pch.h");
    args.push_back(L"/Fp" + tmpPch.wstring());
    args.push_back(L"/c");
    args.push_back(pchSource.wstring());
    args.push_back(L"/Fo" + tmpObj.wstring());

    const int rc = runProcessWin32(tc.clExe, args, tc.envOverrides, true);
    if (rc != 0) {
        std::filesystem::remove(tmpPch, ec);
        std::filesystem::remove(tmpObj, ec);
        throw std::runtime_error("Failed to build precompiled header (exit code " + std::to_string(rc) + ")");
    }

    // Rename PCH/OBJ atomically into place so concurrent builds don't corrupt each other.
    std::filesystem::rename(tmpPch, cache.pchFile, ec);
    if (ec) {
        if (!ready(cache.pchFile)) {
            std::filesystem::remove(cache.pchFile, ec);
            std::filesystem::rename(tmpPch, cache.pchFile, ec);
        } else {
            std::filesystem::remove(tmpPch, ec);
        }
    }
    std::filesystem::rename(tmpObj, cache.objFile, ec);
    if (ec) {
        if (!ready(cache.objFile)) {
            std::filesystem::remove(cache.objFile, ec);
            std::filesystem::rename(tmpObj, cache.objFile, ec);
        } else {
            std::filesystem::remove(tmpObj, ec);
        }
    }
    return cache;
}
#endif

} // namespace

std::string generateNativeCpp(const Program& program, const AnalysisResult& analysis)
{
    ir::IrProgram irProgram = ir::buildIr(program, analysis);
    ir::optimizeIr(irProgram);
    return ir::emitCppFromIr(irProgram, false);
}

void compileToNative(const Program& program, const CompileOptions& options)
{
    const AnalysisResult analysis = validateProgram(program);

    if (!options.emitCppPath.empty()) {
        const std::string cpp = generateNativeCpp(program, analysis);
        writeFileBytes(options.emitCppPath, cpp);
        if (options.outputPath.empty()) return;
    }

    if (options.outputPath.empty()) {
        throw std::runtime_error("No output path specified for native compilation");
    }

#ifdef RIFT_NATIVE_INCLUDE_DIR
    const std::string includeDir = RIFT_NATIVE_INCLUDE_DIR;
#else
    const std::string includeDir = "include";
#endif
#ifdef RIFT_NATIVE_LIB_PATH
    const std::string libPath = RIFT_NATIVE_LIB_PATH;
#else
    const std::string libPath = "";
#endif

    const std::filesystem::path outPath = std::filesystem::absolute(options.outputPath);
    const std::string tempTag = std::to_string(currentProcessId()) + "_" + std::to_string(uniqueTempSeq());
    const bool useMsvcPch =
#ifdef _WIN32
        options.emitCppPath.empty() && options.cxxCompiler.empty();
#else
        false;
#endif

    std::filesystem::path cppPath = options.emitCppPath.empty()
        ? (std::filesystem::temp_directory_path() / ("rift_native_" + outPath.stem().string() + "_" + tempTag + ".cpp"))
        : std::filesystem::absolute(options.emitCppPath);

    if (options.emitCppPath.empty()) {
        ir::IrProgram irProgram = ir::buildIr(program, analysis);
        ir::optimizeIr(irProgram);
        writeFileBytes(cppPath, ir::emitCppFromIr(irProgram, useMsvcPch));
    }

#ifdef _WIN32
    const std::filesystem::path objPath = std::filesystem::temp_directory_path() /
        ("rift_native_" + outPath.stem().string() + "_" + tempTag + ".obj");
    int rc = 1;
    if (options.cxxCompiler.empty()) {
        const MsvcToolchain& tc = resolveMsvcToolchain();
        std::vector<std::wstring> commonFlags = {
            L"/nologo",
            L"/std:c++latest",
            L"/EHsc",
#ifdef _DEBUG
            L"/MDd",
#else
            L"/MD",
#endif
            options.optimize ? L"/O2" : L"/Od"
        };
        std::vector<std::wstring> args = commonFlags;
        args.push_back(L"/I" + widenUtf8(includeDir));
        args.push_back(L"/I" + widenUtf8(includeDir + "/rift"));
        if (useMsvcPch) {
            const PchCache pch = ensureMsvcPch(tc, includeDir, commonFlags);
            args.push_back(L"/I" + pch.dir.wstring());
            args.push_back(L"/Yurift_pch.h");
            args.push_back(L"/Fp" + pch.pchFile.wstring());
            args.push_back(cppPath.wstring());
            args.push_back(pch.objFile.wstring());
        } else {
            args.push_back(cppPath.wstring());
        }
        if (!libPath.empty()) args.push_back(widenUtf8(libPath));
        args.push_back(L"/Fo" + objPath.wstring());
        args.push_back(L"/Fe" + outPath.wstring());
        rc = runProcessWin32(tc.clExe, args, tc.envOverrides, true);
    } else {
        std::string cmd = quoteArg(options.cxxCompiler) +
#ifdef _DEBUG
            " /nologo /std:c++latest /EHsc /MDd " + (options.optimize ? "/O2 " : "/Od ") +
#else
            " /nologo /std:c++latest /EHsc /MD " + (options.optimize ? "/O2 " : "/Od ") +
#endif
            "/I" + quoteArg(includeDir) + " " +
            "/I" + quoteArg(includeDir + "/rift") + " " +
            "/Fo" + quoteArg(objPath.string()) + " " +
            "/Fe" + quoteArg(outPath.string()) + " " +
            quoteArg(cppPath.string());
        if (!libPath.empty()) cmd += " " + quoteArg(libPath);
        rc = std::system(cmd.c_str());
    }

    if (!options.keepTempFiles) {
        std::error_code ec;
        std::filesystem::remove(objPath, ec);
    }
#else
    const std::string compiler = options.cxxCompiler.empty() ? "c++" : options.cxxCompiler;
    std::string cmd = compiler + " -std=c++23 " + (options.optimize ? "-O3 " : "-O0 ") +
        "-I" + quoteArg(includeDir) + " " +
        "-I" + quoteArg(includeDir + "/rift") + " " +
        quoteArg(cppPath.string());
    if (!libPath.empty()) cmd += " " + quoteArg(libPath);
    cmd += " -o " + quoteArg(outPath.string());
    const int rc = std::system(cmd.c_str());
#endif

    if (options.emitCppPath.empty() && !options.keepTempFiles) {
        std::error_code ec;
        std::filesystem::remove(cppPath, ec);
    }
    if (rc != 0) {
        throw std::runtime_error("Native compilation failed (exit code " + std::to_string(rc) + ")");
    }
}

} // namespace rift
