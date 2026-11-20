# DirectX Shader Compiler (prebuilt, Windows x64)

Vendored **build-time** compiler for the DXIL target of `Fire2DShaderc`
(Direct3D 12 shaders, Shader Model 6.x - including DXR ray tracing shaders,
which the old FXC / `d3dcompiler_47.dll` cannot compile). Games never ship it:
`.fgs` blobs carry the finished DXIL bytecode.

| file | size | version |
|---|---|---|
| `bin/x64/dxcompiler.dll` | ~22 MB | DXC v1.9.2609 (release `dxc_2026_09_29`) |
| `inc/dxcapi.h`, `inc/dxcerrors.h`, `inc/d3d12shader.h` | headers | same release |

Provenance: https://github.com/microsoft/DirectXShaderCompiler/releases/tag/v1.9.2609
(`dxc_2026_09_29.zip`, `bin/x64/` and `inc/`).

`dxil.dll` (the separate signing library, under a Microsoft proprietary
license) is **not** needed and not vendored: DXC 1.9 validates and signs DXIL
itself - the container hash is byte-identical with and without `dxil.dll`.

License: `dxcompiler.dll` and the headers are LLVM Release License /
MIT (Microsoft) - see `LICENSE-LLVM.txt` and `LICENCE-MIT.txt` in this folder.

## How it is used

`Fire2DShaderc` loads `dxcompiler.dll` at runtime (`LoadLibrary` +
`DxcCreateInstance`, COM API from `inc/dxcapi.h`); nothing links against it.
CMake copies the DLL next to `Fire2DShaderc.exe`. Without the DLL the tool
still builds every other target and reports the DXIL target as unavailable.

## Updating

1. Download a newer `dxc_*.zip` from the DXC releases page.
2. Replace `bin/x64/dxcompiler.dll` and the three headers, keep the names.
3. Rebuild: every `.fgs` is re-cooked with the new compiler.
