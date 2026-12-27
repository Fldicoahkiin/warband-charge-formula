# 参考资料

文档正文里的 `[编号]` 指向这里，每条写明它支撑了什么。

1. <a id="ref-1"></a>Ruslan-700，[WSE2-Releases](https://github.com/Ruslan-700/WSE2-Releases)。WSE2 的发布包与更新日志。发布包附带各程序的符号文件（`.pdb`），引擎的函数名、字段名和 `fHorseBumpMinSpeed` 等配置项的含义由此确认。
2. <a id="ref-2"></a>Microsoft，[EXPORTS](https://learn.microsoft.com/en-us/cpp/build/reference/exports)，C++ 文档。导出项可以写成 `导出名=另一个模块.函数名`，代理 DLL 的转发表用的就是这种写法。
3. <a id="ref-3"></a>Microsoft，[Dynamic-Link Library Best Practices](https://learn.microsoft.com/en-us/windows/win32/dlls/dynamic-link-library-best-practices)，Win32 文档。`DllMain` 里不应调用 `LoadLibrary`，所以代理 DLL 用导入表带起插件。
4. <a id="ref-4"></a>Microsoft，[x64 calling convention](https://learn.microsoft.com/en-us/cpp/build/x64-calling-convention)，C++ 文档。跳板需要保存哪些寄存器，由它决定。
5. <a id="ref-5"></a>cmpxchg8b、K700 等，[Warband Script Enhancer](https://sourceforge.net/projects/warband-script-enhancer/)。WSE 的源码包含原版战团的结构体定义，用来核对从原版程序里取出的字段。
6. <a id="ref-6"></a>TaleWorlds，Mount & Blade: Warband Module System 1.171，随官方模组开发包发布。技能编号（骑术是 24）和物品的冲撞属性来自其中的 `header_skills.py` 与 `module_items.py`。
