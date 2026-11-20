# Credits

Fire2D - 2D game engine. Its physics engine is named **Flint**
(flint stone: rigid bodies and tiles; struck sparks: contacts).

## Author

**Ykisl** - design, architecture, implementation.

## License

Fire2D is released under the MIT License, see [LICENSE](LICENSE). The vendored dependencies listed below keep their own licenses.

## AI Assistance

Significant parts of Fire2D were developed with assistance from **Claude** (Anthropic's AI assistant), used as a pair-programming partner across many sessions. Areas where AI assistance contributed include:

- Rigidbody2D physics solver (Sequential Impulses, warm-starting, Coulomb friction, manifold contacts)
- ParticleSystem with SubEmitters (Unity-style modules, multi-key curves/gradients)
- ShapeRenderer + curve tessellation (Bezier, Catmull-Rom)
- Tween system (DOTween-style chained API, Sequence/Parallel composition)
- AudioBus mixer + Tween::BusVolume
- Continuous Collision Detection (TOI sweep, bounce loop)
- LineBatch corner joins (Miter/Bevel/Round) with stroke materials/textures
- Various RHI improvements (TextureOrigin enum, NativeHandle interop)
- UV convention alignment across the engine (top-down V engine-wide, conditional flip at device boundary)
- Asset pipeline refinements (manifest `base` directive, Fire2DAtlasc/Fire2DFontc updates)
- Documentation, code review, debugging

Final architectural decisions, code review, and project direction belong to the human author. AI was a tool used iteratively - generating implementations, catching bugs, suggesting alternatives.

This file exists to keep the attribution honest and visible without cluttering git history.

## Vendored Dependencies

Third-party libraries used in Fire2D (all permissively licensed, bundled in `fire2dengine/src/ThirdParty/`, `fire2dengine/external/` and `tools/*/external/`):

- **GLFW** - window/input
- **glad** - OpenGL loader
- **stb_image / stb_truetype / stb_rect_pack** (Sean Barrett) - image decode, font rasterization, atlas packing
- **miniaudio** (David Reid) - audio device + decoders
- **stb_vorbis** (Sean Barrett) - Ogg Vorbis decoder
- **QOA** (Dominic Szablewski) - "Quite OK Audio" codec for baked `.fsnd` sounds
- **TinySoundFont** (tsf.h) - SF2 synthesizer
- **TinyMidiLoader** (tml.h) - MIDI parser
- **cgltf** (Johannes Kuhlmann) - glTF 2.0 reader in the Fire2DMeshc tool
- **ufbx** (Samuli Raivio) - FBX and OBJ reader in the Fire2DMeshc tool
- **glslang + SPIRV-Cross** - shader compilation pipeline

The **LZ4** compression format and the **xxHash** checksum (both by Yann Collet) are implemented in Fire2D's own code (`IO::Compression::Lz4`, `IO::XxHash32`) from their public specifications - no third-party code is involved, so a game does not ship a license for them.

Their respective licenses ship in `fire2dengine/external/<lib>/LICENSE` (or `LICENSE.md`) and `fire2dengine/src/ThirdParty/<lib>/LICENSE`; tool-only dependencies keep theirs next to their sources.

### Shipping a game

A game built on Fire2D links the engine and its runtime dependencies into the executable, so a binary distribution has to carry their license texts (MIT and BSD require it):

| Component | License | File |
|---|---|---|
| Fire2D | MIT | `LICENSE` |
| GLFW | zlib | `fire2dengine/external/glfw/LICENSE.md` |
| glad | MIT | `fire2dengine/src/ThirdParty/glad/LICENSE` |
| miniaudio | MIT-0 / public domain | `fire2dengine/src/ThirdParty/miniaudio/LICENSE` |
| stb_image, stb_truetype | MIT / public domain | `fire2dengine/src/ThirdParty/stb/LICENSE` |
| stb_vorbis | MIT / public domain | `fire2dengine/src/ThirdParty/stb_vorbis/LICENSE` |
| QOA | MIT | `fire2dengine/src/ThirdParty/qoa/LICENSE` |
| TinySoundFont, TinyMidiLoader | MIT | `fire2dengine/src/ThirdParty/tsf/LICENSE` |
| ANGLE (DLLs next to the exe, `angle` backend) | BSD-3-Clause | `fire2dengine/external/angle/win64/LICENSE` |

A static MinGW build also links the MinGW-w64 runtime and winpthreads; their licenses come with the toolchain (MSYS2: `ucrt64/share/licenses/crt`, `ucrt64/share/licenses/libwinpthread`).
