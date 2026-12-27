// 插件入口：加载时定位并改写减速公式，战斗中每次撞击求值一次，配置文件改动后自动重新读取。
#include <windows.h>

#include <cstdarg>
#include <cstdio>
#include <string>

#include "config.h"
#include "game.h"

#define CHARGE_FORMULA_VERSION "1.0.0"

namespace charge {
namespace {

constexpr ULONGLONG kReloadInterval = 500;  // 毫秒

struct Plugin {
    std::wstring folder;
    FILE* log = nullptr;
    Target target;
    Config config;
    FILETIME config_time{};
    ULONGLONG checked = 0;
    bool enabled = false;  // 已有能用的公式
    bool failed = false;   // 读到过意外的内存，本次游戏不再介入
} plugin;

void log(const char* format, ...) {
    if (!plugin.log) return;
    SYSTEMTIME now;
    GetLocalTime(&now);
    std::fprintf(plugin.log, "%02d:%02d:%02d.%03d ", now.wHour, now.wMinute, now.wSecond, now.wMilliseconds);
    va_list arguments;
    va_start(arguments, format);
    std::vfprintf(plugin.log, format, arguments);
    va_end(arguments);
    std::fputc('\n', plugin.log);
    std::fflush(plugin.log);
}

std::wstring path(const wchar_t* name) { return plugin.folder + name; }

bool read_file(const std::wstring& name, std::string& text) {
    FILE* file = _wfsopen(name.c_str(), L"rb", _SH_DENYNO);
    if (!file) return false;
    char buffer[4096];
    text.clear();
    while (std::size_t size = std::fread(buffer, 1, sizeof buffer, file)) text.append(buffer, size);
    std::fclose(file);
    return true;
}

// 文件的修改时间变了才重新读。新内容有错时继续用原来的公式。
void reload_config() {
    std::wstring name = path(L"charge_formula.ini");
    WIN32_FILE_ATTRIBUTE_DATA info;
    std::string text, error;
    if (!GetFileAttributesExW(name.c_str(), GetFileExInfoStandard, &info)) return;
    if (CompareFileTime(&info.ftLastWriteTime, &plugin.config_time) == 0) return;
    if (!read_file(name, text)) return;  // 编辑器正在保存，下次再读
    plugin.config_time = info.ftLastWriteTime;
    if (parse_config(text, plugin.config, error)) {
        log("using formula '%s'", plugin.config.use.c_str());
        plugin.enabled = true;
    } else {
        log("charge_formula.ini: %s", error.c_str());
        log(plugin.enabled ? "still using formula '%s'" : "no formula is active, the game keeps its own", plugin.config.use.c_str());
    }
}

void on_contact(const Registers& registers, float* keep) {
    ULONGLONG now = GetTickCount64();
    if (now - plugin.checked >= kReloadInterval) {
        plugin.checked = now;
        reload_config();
    }
    if (!plugin.enabled) return;
    Contact contact;
    if (!read_contact(plugin.target, registers, keep, contact)) return;
    Decision decision = plugin.config.decide(contact.hit);
    *contact.keep = decision.keep;
    if (!decision.rear) *contact.rear = 0;
    if (plugin.config.log_hits) {
        char line[kMaxInputs * 40];
        std::size_t size = 0;
        for (const Input& input : inputs()) {
            int added = std::snprintf(line + size, sizeof line - size, " %.*s=%.6g", int(input.name.size()), input.name.data(), input.value(contact.hit));
            size += std::size_t(added);
            if (size >= sizeof line) break;
        }
        // 人马的地址在一场战斗里不变，用来区分是哪一匹马
        log("hit horse=%zX%s -> keep=%.6g rear=%d", std::size_t(contact.horse), line, decision.keep, int(decision.rear));
    }
}

// 读到意外的内存时停用插件，游戏继续用自己的公式。
void __cdecl guarded_contact(const Registers& registers, float* keep) {
    if (plugin.failed) return;
    __try {
        on_contact(registers, keep);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        plugin.failed = true;
        log("ERROR: exception 0x%08lX while reading a hit, the plugin is off until the game restarts", GetExceptionCode());
    }
}

void start() {
    wchar_t name[MAX_PATH * 4];
    DWORD length = GetModuleFileNameW(nullptr, name, DWORD(std::size(name)));
    plugin.folder.assign(name, length);
    std::wstring program = plugin.folder.substr(plugin.folder.find_last_of(L'\\') + 1);
    plugin.folder.resize(plugin.folder.size() - program.size());
    plugin.log = _wfsopen(path(L"charge_formula.log").c_str(), L"w", _SH_DENYWR);
    log("charge_formula " CHARGE_FORMULA_VERSION " in %ls", program.c_str());

    auto* base = reinterpret_cast<const std::uint8_t*>(GetModuleHandleW(nullptr));
    auto* headers = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
    Image image{base, headers->OptionalHeader.SizeOfImage, reinterpret_cast<std::uintptr_t>(base)};
    std::string error;
    if (!locate(image, plugin.target, error)) {
        log("this program is not supported: %s. Nothing was changed.", error.c_str());
        return;
    }
    reload_config();
    if (!plugin.config_time.dwLowDateTime) log("charge_formula.ini was not found next to the program, the game keeps its own formula");
    if (!install(plugin.target.abi, std::uintptr_t(plugin.target.hook), plugin.target.covered, guarded_contact, error)) {
        log("could not hook the game: %s. Nothing was changed.", error.c_str());
        return;
    }
    log("ready: %s, hook at +0x%zX", charge::name(plugin.target.abi), std::size_t(plugin.target.hook - image.base));
}

}  // namespace
}  // namespace charge

extern "C" __declspec(dllexport) const char* __cdecl charge_formula_version() { return CHARGE_FORMULA_VERSION; }

BOOL WINAPI DllMain(HINSTANCE, DWORD reason, void*) {
    if (reason == DLL_PROCESS_ATTACH) charge::start();
    return TRUE;
}
