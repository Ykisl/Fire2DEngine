// Отражение DXIL-библиотеки: функции (виды шейдеров), ресурсы, поля cbuffer'ов.

#include "DxilReflection.h"
#include "DxcLoader.h"

#include <algorithm>

std::string Fire2D::Shaderc::UndecorateDxilName(const std::string& name) {
    // MSVC-декорирование экспорта: "\x01?Name@@YAXXZ".
    if (name.size() > 2 && name[0] == '\x01' && name[1] == '?') {
        const std::size_t at = name.find('@', 2);
        return name.substr(2, at == std::string::npos ? std::string::npos : at - 2);
    }
    return name;
}

#if defined(_WIN32)

#include "DxcCom.h"

#include <d3d12shader.h>

namespace Fire2D::Shaderc {

namespace {

// D3D_SHADER_VARIABLE_TYPE числами: в d3dcommon.h MinGW нет 16/64-битных типов SM 6.2+.
DxilBaseType BaseType(D3D_SHADER_VARIABLE_TYPE t) {
    switch (uint32_t(t)) {
        case 3: case 39: case 50: case 51: case 52: case 60:   // float, double, min*float, float16
            return DxilBaseType::Float;
        case 2: case 53: case 54: case 58: case 61:            // int, min12/16int, int16, int64
            return DxilBaseType::Int;
        case 19: case 55: case 59: case 62:                    // uint, min16uint, uint16, uint64
            return DxilBaseType::UInt;
        case 1:                                                // bool
            return DxilBaseType::Bool;
        default:
            return DxilBaseType::Other;
    }
}

// Переменная (или поле структуры - рекурсивно, "s.field") в список.
void AddVariable(ID3D12ShaderReflectionType* type, const std::string& name, uint32_t offset, uint32_t size,
                 std::vector<DxilVariable>& out) {
    D3D12_SHADER_TYPE_DESC td{};
    if (!type || FAILED(type->GetDesc(&td))) return;
    if (td.Class == D3D_SVC_STRUCT) {
        if (td.Elements > 0) return;   // массивы структур - не адресуются по имени (v1)
        for (UINT m = 0; m < td.Members; ++m) {
            ID3D12ShaderReflectionType* member = type->GetMemberTypeByIndex(m);
            D3D12_SHADER_TYPE_DESC md{};
            if (!member || FAILED(member->GetDesc(&md))) continue;
            const char* memberName = type->GetMemberTypeName(m);
            AddVariable(member, name + "." + (memberName ? memberName : "?"), offset + md.Offset, 0, out);
        }
        return;
    }
    if (td.Class != D3D_SVC_SCALAR && td.Class != D3D_SVC_VECTOR &&
        td.Class != D3D_SVC_MATRIX_ROWS && td.Class != D3D_SVC_MATRIX_COLUMNS)
        return;
    DxilVariable v;
    v.name     = name;
    v.offset   = offset;
    v.size     = size ? size : td.Rows * td.Columns * 4;
    v.baseType = BaseType(td.Type);
    v.rows     = td.Rows;
    v.columns  = td.Columns;
    v.elements = td.Elements;
    v.rowMajor = td.Class == D3D_SVC_MATRIX_ROWS;
    out.push_back(std::move(v));
}

} // namespace

std::expected<DxilLibraryInfo, DxilError> ReflectDxilLibrary(const std::vector<uint8_t>& reflection) {
    IDxcUtils* utils = Dxc().utils;
    if (!utils) return std::unexpected(DxilError{ "DXC utils are not available" });
    if (reflection.empty()) return std::unexpected(DxilError{ "DXC returned no reflection data" });

    DxcBuffer buffer{ reflection.data(), reflection.size(), 0 };
    DxcPtr<ID3D12LibraryReflection> lib;
    if (FAILED(utils->CreateReflection(&buffer, kIID_ID3D12LibraryReflection, reinterpret_cast<void**>(&lib))) || !lib)
        return std::unexpected(DxilError{ "cannot read DXIL library reflection" });
    D3D12_LIBRARY_DESC ld{};
    lib->GetDesc(&ld);

    DxilLibraryInfo info;
    for (UINT f = 0; f < ld.FunctionCount; ++f) {
        ID3D12FunctionReflection* fn = lib->GetFunctionByIndex(INT(f));
        D3D12_FUNCTION_DESC fd{};
        if (!fn || FAILED(fn->GetDesc(&fd))) continue;
        info.functions.push_back({ UndecorateDxilName(fd.Name ? fd.Name : ""),
                                   DxilShaderKind(D3D12_SHVER_GET_TYPE(fd.Version)) });

        for (UINT r = 0; r < fd.BoundResources; ++r) {
            D3D12_SHADER_INPUT_BIND_DESC bd{};
            if (FAILED(fn->GetResourceBindingDesc(r, &bd)) || !bd.Name) continue;
            const auto same = [&](const DxilResource& x) { return x.name == bd.Name; };
            if (std::any_of(info.resources.begin(), info.resources.end(), same)) continue;
            info.resources.push_back({ bd.Name, uint32_t(bd.Type), uint32_t(bd.Dimension), bd.BindPoint,
                                       bd.BindCount, bd.Space });
        }
        for (UINT c = 0; c < fd.ConstantBuffers; ++c) {
            ID3D12ShaderReflectionConstantBuffer* cb = fn->GetConstantBufferByIndex(c);
            D3D12_SHADER_BUFFER_DESC cd{};
            if (!cb || FAILED(cb->GetDesc(&cd)) || !cd.Name || cd.Type != D3D_CT_CBUFFER) continue;
            const auto same = [&](const DxilConstantBuffer& x) { return x.name == cd.Name; };
            if (std::any_of(info.constantBuffers.begin(), info.constantBuffers.end(), same)) continue;
            DxilConstantBuffer out;
            out.name = cd.Name;
            out.size = cd.Size;
            for (UINT v = 0; v < cd.Variables; ++v) {
                ID3D12ShaderReflectionVariable* var = cb->GetVariableByIndex(v);
                D3D12_SHADER_VARIABLE_DESC vd{};
                if (!var || FAILED(var->GetDesc(&vd)) || !vd.Name) continue;
                AddVariable(var->GetType(), vd.Name, vd.StartOffset, vd.Size, out.variables);
            }
            info.constantBuffers.push_back(std::move(out));
        }
    }
    return info;
}

} // namespace Fire2D::Shaderc

#else

namespace Fire2D::Shaderc {

std::expected<DxilLibraryInfo, DxilError> ReflectDxilLibrary(const std::vector<uint8_t>&) {
    return std::unexpected(DxilError{ "DXIL reflection is only available on Windows hosts" });
}

} // namespace Fire2D::Shaderc

#endif
