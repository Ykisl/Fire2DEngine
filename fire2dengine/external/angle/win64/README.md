# ANGLE (prebuilt, Windows x64)

Vendored **runtime DLLs** for the `angle` GLES context provider — i.e. the
EGL → D3D11 fallback used when the native WGL driver cannot create an
OpenGL ES 3.0 context (`WGL_ARB_create_context_es2_profile` missing: RDP,
Windows Update basic display driver, some Intel drivers).

| file | size | version |
|---|---|---|
| `libEGL.dll` | ~470 KB | ANGLE 2.1.28524 (git ab0c317c3e36) |
| `libGLESv2.dll` | ~7 MB | ANGLE 2.1.28524 (git ab0c317c3e36) |
| `d3dcompiler_47.dll` | ~4.6 MB | Microsoft D3D compiler (10.0.x) |

Provenance: taken from an Electron 2.x-era `ANGLE` distribution
(`<app>/libEGL.dll`, `<app>/libGLESv2.dll`, `<app>/d3dcompiler_47.dll`),
version confirmed via the DLL file properties
(`ProductName = "ANGLE libEGL Dynamic Link Library"`).
No import libraries are needed: GLFW loads `libEGL.dll` at runtime with
`LoadLibrary`, and the engine pins the local copy explicitly (see
`src/Platform/Window.cpp`, `PinLocalAngleDlls`) so a foreign `libEGL.dll`
from `PATH` (Oculus/Electron/...) can never be picked up by accident.

License: ANGLE is BSD-3-Clause — see `LICENSE` in this folder.
`d3dcompiler_47.dll` is redistributable per the Microsoft DirectX SDK /
Windows SDK redistribution terms (it is a DirectX runtime component).

## How it is used

Nothing links against these DLLs at build time. They are only **copied next to
the exe** by `fire2d_add_render_runtime(<target>)` when the `angle` backend is
enabled (see `cmake/Fire2DRenderBackends.cmake`), and at runtime the window
creation tries providers in the `FIRE2D_RHI_BACKENDS` order
(default: `gles3;angle` → native first, ANGLE as fallback).

## Updating

1. Take `libEGL.dll`, `libGLESv2.dll`, `d3dcompiler_47.dll` from a newer
   ANGLE build (Chrome/Electron bundle or a CI artifact of
   https://github.com/google/angle).
2. Replace the files here, keep the names.
3. Rebuild any target that calls `fire2d_add_render_runtime` (the POST_BUILD
   copy is `copy_if_different`, so changed DLLs are re-copied).
4. Smoke test both providers:
   `FIRE2D_GL_PROVIDER=native` and `FIRE2D_GL_PROVIDER=angle` — the log must
   print `GL context provider: native|angle` plus `GL_RENDERER=...`.
