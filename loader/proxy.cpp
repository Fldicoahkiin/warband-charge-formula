// 代理 DLL：占用游戏本来就会加载的 fmod 库的名字，把所有调用转给改名保留的原版，并带起插件。
// FORWARDS 是转发表的文件名，ORIGINAL 是原版 DLL 改名后的模块名，都由 CMakeLists.txt 给出。
#include <windows.h>

#include FORWARDS

extern "C" __declspec(dllimport) const char* __cdecl charge_formula_version();

// 用到了插件导出的函数，系统加载代理 DLL 时就会先加载插件
BOOL WINAPI DllMain(HINSTANCE, DWORD, void*) { return charge_formula_version() != nullptr; }
