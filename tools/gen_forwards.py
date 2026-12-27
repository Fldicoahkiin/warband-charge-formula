"""由游戏自带的 fmod DLL 生成代理 DLL 的转发表。

用法：python tools/gen_forwards.py loader/forwards_<名字>.h <原版 DLL>
只依赖标准库。
"""
import hashlib
import re
import struct
import sys

EXPORT_DIRECTORY = {0x014C: 96, 0x8664: 112}  # 机器类型 -> 导出目录项在可选头中的偏移


def exports(path, data):
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    machine, section_count = struct.unpack_from("<HH", data, pe + 4)
    if machine not in EXPORT_DIRECTORY:
        sys.exit(f"{path}: unsupported machine 0x{machine:04X}")
    optional_size = struct.unpack_from("<H", data, pe + 20)[0]
    optional = pe + 24
    directory = struct.unpack_from("<I", data, optional + EXPORT_DIRECTORY[machine])[0]
    sections = [struct.unpack_from("<IIII", data, optional + optional_size + 40 * i + 8) for i in range(section_count)]

    def offset(rva):
        for virtual_size, address, raw_size, raw in sections:
            if address <= rva < address + max(virtual_size, raw_size):
                return rva - address + raw
        sys.exit(f"{path}: RVA 0x{rva:X} is outside every section")

    base, _, name_count, _, names, ordinals = struct.unpack_from("<6I", data, offset(directory) + 16)
    for i in range(name_count):
        start = offset(struct.unpack_from("<I", data, offset(names) + 4 * i)[0])
        ordinal = struct.unpack_from("<H", data, offset(ordinals) + 2 * i)[0]
        yield data[start : data.index(b"\0", start)].decode("ascii"), base + ordinal


def main():
    output, source = sys.argv[1], sys.argv[2]
    with open(source, "rb") as file:
        data = file.read()
    lines = [
        "// 由 tools/gen_forwards.py 生成。来源的 SHA256：",
        f"//   {hashlib.sha256(data).hexdigest().upper()}",
        "// 包含前须定义 ORIGINAL，即改名保留的原版 DLL 的模块名。",
        "#pragma once",
    ]
    for name, ordinal in sorted(exports(source, data), key=lambda item: item[1]):
        if not re.fullmatch(r"[A-Za-z0-9_@?$]+", name):  # 名字会写进源码
            sys.exit(f"{source}: unexpected export name {name!r}")
        lines.append(f'#pragma comment(linker, "/export:{name}=" ORIGINAL ".{name},@{ordinal}")')
    with open(output, "w", encoding="utf-8", newline="\n") as file:
        file.write("\n".join(lines) + "\n")


if __name__ == "__main__":
    main()
