#pragma once

// dxcompiler.dll грузится один раз из каталога Fire2DShaderc.exe (не из PATH -
// чужая версия дала бы другие байты). Интерфейсы - из dxcapi.h (включает тот,
// кто вызывает методы).

struct IDxcCompiler3;
struct IDxcUtils;

namespace Fire2D::Shaderc {

struct DxcInstance {
    IDxcCompiler3* compiler = nullptr;
    IDxcUtils*     utils    = nullptr;
};

// Пустой (nullptr) - DXC нет (не Windows / нет DLL рядом с exe).
const DxcInstance& Dxc();

} // namespace Fire2D::Shaderc
