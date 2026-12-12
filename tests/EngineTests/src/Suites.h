#pragma once

// Точки входа suite'ов EngineTests (по файлу на подсистему). Каждая определена
// в своём .cpp, вызывается из Main.cpp. Добавляешь suite -> объявляешь тут +
// вызываешь в Main + добавляешь .cpp в CMakeLists.

void RunLogTests();
void RunActionTests();     // Action<Args...> - делегат как в C#: функции/методы/лямбды, += / -=, вызов, изменения во время вызова
void RunEasingTests();      // Animation::Easing - 16 кривых + CubicBezier + HumanBodyBones
void RunTileShapeTests();   // Tilemap TileShape surface-height/edge-interval math
void RunMathTests();        // Vec2/3/4, Mat3/4, Quat, Rect, Mathf
void RunColorTests();       // Color hex/lerp + sRGB<->linear + ColorPipeline
void RunJsonParseTests();   // Json::Parse: принять/отклонить, числа, позиции ошибок, JSONC, глубина, повтор ключей, порча
void RunJsonValueTests();   // Json::Value: безопасное чтение, сборка, вывод, Pointer (RFC 6901), Merge Patch (RFC 7386)
void RunJsonMappingTests(); // FIRE2D_JSON / _NAMED / _ENUM: все типы полей, ошибки с путём, строгие режимы, политика имён
void RunJsonFileTests();    // Json::SaveFile / LoadFile (атомарно, LZ4) + Assets::LoadJson
void RunLocalizationTests();  // Localization::Language / Locale (таблица, разбор тегов) + Platform::GetSystemLocale / GetSystemTheme
void RunCompressionTests(); // IO::Compression::Lz4 (эталонные образцы, правила формата, порча, .fpck) + XxHash32
void RunTextureCodecTests(); // IO::Bc7 / Bc6h / BlockCompression: раскладка блоков, качество, half
void RunIoTests();          // Crc32 / Fpck / Fres / FileSystem (Mount/Unmount, DirMount overlay) / Manifest
void RunDeviceFeatureTests();     // RHI::DeviceFeature: имена
void RunFrameTests();
void RunGraphicsOutputTests();    // IGraphicsOutput: feature-флаги, размер и GL-контекст
void RunRayTracingAssetTests();   // .frt: формат, отражение фикстур, раскладка вершин
void RunShaderBinaryTests();// ParseShaderBinary (.fgs) + VertexLayout reflection
void RunTextureDecodeTests();// .ftex DecodeFromMemory + PngDecode/FlipPixelsY
void RunAssetCacheTests();  // AssetManager keep-alive + sprite registry + ReadAssetBytes
void RunManifestTests();    // параметры texture-записей манифеста (кук + чтение)
void RunComponentTests();   // несколько компонентов одного типа, DisallowMultipleComponent, порядок
void RunSceneGraphTests();  // Transform chain, component, Destroy cascade, lifecycle
void RunBehaviourTests();   // Behaviour : Component (Unity-parity) - IsEnabled() + lifecycle skip
void RunGameObjectActiveTests(); // GameObject.SetActive / activeSelf / activeInHierarchy cascade
void RunLifetimeTests();    // флаг жизни объектов: WeakRef, Action без методов уничтоженных, твины / Sequence / EventSystem после удаления
void RunDestroyTests();     // отложенный Destroy: поиск (GetComponent/GetChildren/Find*) и тики не видят уничтоженное
void RunManagerTests();     // Unity-like manager-based dispatch: ComponentList + 4 managers + Register/Unregister/OnEnable/OnDisable
void RunRendererTests();    // Renderer base: name-hiding pin, sort defaults, RenderQueue, polymorphic collect
void RunSpriteGeometryTests(); // Sprite real world-space geometry: Quat offset->real Z + perspectiveStrength defaults
void RunFrustumTests();     // Math::Plane / Frustum (ortho, perspective, обе конвенции глубины, AABB) + BaseCamera::ViewFrustum
void RunCullingTests();     // frustum culling в Scene::Render + RenderStats + WorldBounds встроенных рендереров
void RunTilemapTests();     // GridToWorld/WorldToGrid, LoadFromGrid Y-flip, chunk storage
void RunSpriteAnimTests();  // SpriteAnimation + SpriteAnimator advance
void RunAnimatorTests();    // Animator FSM
void RunTweenTests();       // Tween core tick + LazyStart + Sequence
void RunRectTransformTests();// RectTransform GetRect anchor/pivot/scale
void RunLayoutTests();      // Horizontal/Vertical/Grid + ContentSizeFitter
void RunRichTextTests();    // RichText ParseStyledText + DecodeUtf8Char
void RunUiLogicTests();     // CanvasScaler KAT, HitTest, Selectable/Slider/Toggle
void RunPathsTests();       // ProjectSettings (F2PS) + Platform paths (persistent/data/temp)
void RunPostProcessTests(); // Camera InvViewProj + EngineConstants layout + PostProcessStack scheduling/API
void RunPostFxMaskTests();  // OccluderStencil bit-semantics + excludeFromPostFx + mask plumbing
void RunSpriteMaterialTests(); // SpriteRenderer.material default-null contract + field round-trip
void RunInstancingTests();  // Phase 2 GPU instancing: InstanceConstants layout + chunking
void RunCameraHelperTests(); // BaseCamera SetOrthographic/SetPerspective/SetPosition/LookAt + Camera::CreateOrthographic/CreatePerspective
void RunClipConventionTests(); // Mat4::Ortho/Perspective zeroToOne (GL [-1,1] vs [0,1]) + GL regression + camera null-device fallback
void RunRenderResolutionTests(); // ComputePresentViewport: Integer/Fit/Stretch present-rect + degenerate sizes
void RunAudioTests();       // Spatial audio DSP: PanSpatializer pan/attenuation + offline-render (InitHeadless) blend/mono-downmix + OneShotVoice transport + RolloffCurve
void RunAudioStreamTests(); // Resampler (DC/frequency/anti-aliasing/frame count) + AudioStream (priming, underrun, overflow, drift)
void RunAudioPlayTests();   // pitch (voice/bus/live), Resampler kernel cache, AudioPlayParams (random/delay/scheduled/start/fades/limits/cooldown), audible Time, Tween::Pitch
void RunAtlasCookTests();
void RunFontCookTests();    // Fire2DFontc fixtures: лист (mono/color/monospace), BMFont, TTF pixel/sdf - .fnt v3   // Fire2DAtlasc fixtures: готовый лист (image + rect + grid) как есть и с repack
void RunReflectionMathTests(); // Mat4::Reflection, косая проекция, зеркальная камера
void RunAudioAnalysisTests(); // БПФ, окна, GetOutputData / GetSpectrumData микса
void RunVolumeTests();       // Volume: смешивание параметров, профиль, стек, VolumeManager (priority, вес, формы, слои)
void RunHdrTests();          // HDRColor, CPU-эталон тонмапперов и цветокоррекции
void RunShadowCascadeTests(); // каскады карты теней: срезы в сферах, привязка к текселям, атлас
void RunSpringBoneTests();  // SpringBone: гравитация, immobile, предел угла, коллайдеры, сброс
void RunSkinningTests();    // .fmesh v2 (скелет/веса/шейпкеи/uv1) из Skinned.fbx + CPU-скиннинг
void RunMeshTests();
void RunTangentTests();     // MikkTSpace: своя реализация против эталона Blender, квад/зеркало, RecalculateTangents, скиннинг        // .fmesh parse + Fire2DMeshc fixtures (glTF/OBJ/FBX) + Bounds + Light/LightConstants + MeshRenderer materials + SimpleLit reflection
void RunSoundAssetTests();  // .fsnd <-> AudioClipData + AudioClip::Create (PCM16/QOA/Vorbis, rate at load, loop) + voice resample + Fire2DSoundc fixtures
void RunGamepadTests();     // GamepadDb (VID/PID, подписи, LED, GUID) + протокол DualSense (вход/калибровка/выход/CRC/эффекты) + слоты (защёлки, deadzone, вибрация, переподключение)
void RunTouchTests();       // Touch: primary mouse, multi-touch, cancel, fast tap
void RunTouchFastTapTest();
void RunTouchTapSlopTest();
void RunInputActionTests(); // действия: InputControl текст/имена/иконки, клавиатура и виртуальные геймпады, составные привязки, схемы, переназначения (save/load, InputRebind), UI-навигация (FindSelectable, EventSystem)
