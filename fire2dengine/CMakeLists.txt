include(GenerateExportHeader)

set(FIRE2D_SOURCES
    src/Core/Action.cpp
    src/Core/Application.cpp
    src/Core/FramePacer.cpp
    src/Core/GraphicsBootstrap.cpp
    src/Core/AssetManager.cpp
    src/Core/AssetManagerRayTracing.cpp
    src/Core/Log.cpp
    src/Core/ProjectSettings.cpp
    src/Core/Time.cpp
    src/Graphics/Blit.cpp
    src/Graphics/BuiltinShaders.cpp
    src/Graphics/EngineConstants.cpp
    src/Graphics/InstanceConstants.cpp
    src/Graphics/Text/Font.cpp
    src/Graphics/GraphicsContext.cpp
    src/Graphics/Material.cpp
    src/IO/Material/MaterialData.cpp
    src/Graphics/Mesh.cpp
    src/Graphics/MeshSkin.cpp
    src/Graphics/Model.cpp
    src/Graphics/Skeleton.cpp
    src/Graphics/Skinning.cpp
    src/Graphics/LightConstants.cpp
    src/Graphics/OccluderStencil.cpp
    src/Graphics/Primitives.cpp
    src/Graphics/RayTracing/RayTracingAccelerationStructure.cpp
    src/Graphics/RayTracing/RayTracingShader.cpp
    src/Graphics/RenderContext.cpp
    src/Graphics/Shader.cpp
    src/Graphics/SpriteBatch.cpp
    src/Graphics/SpriteCorners.cpp
    src/Graphics/LineBatch.cpp
    src/Graphics/DiffuseProbe.cpp
    src/Graphics/ReflectionProbe.cpp
    src/Graphics/PreparedEnvironment.cpp
    src/Graphics/Texture.cpp
    src/Graphics/TextureDecode.cpp
    src/Graphics/TextureFormatSupport.cpp
    src/Graphics/RenderTexture.cpp
    src/Graphics/ReadbackResult.cpp
    src/Graphics/SceneColorGrab.cpp
    src/Graphics/DepthGrab.cpp
    src/Graphics/ShadowCascades.cpp
    src/Graphics/ShadowMap.cpp
    src/Graphics/HDRColor.cpp
    src/Graphics/PostProcess/BloomRenderer.cpp
    src/Graphics/AmbientOcclusionRenderer.cpp
    src/Graphics/PostProcess/VolumetricFogRenderer.cpp
    src/Graphics/Volume/VolumeComponent.cpp
    src/Graphics/Volume/VolumeProfile.cpp
    src/Graphics/Volume/VolumeStack.cpp
    src/Core/FrameProfiler.cpp
    src/Graphics/LensFlareData.cpp
    src/Graphics/LensFlareRenderer.cpp
    src/Scene/LensFlare.cpp
    src/Graphics/PostProcess/ColorGrading.cpp
    src/Graphics/PostProcess/ColorGradingLutRenderer.cpp
    src/Graphics/RenderLayerMask.cpp
    src/Graphics/PostProcess/PostBlitter.cpp
    src/Graphics/PostProcess/PostFxMask.cpp
    src/Graphics/PostProcess/PostProcessContext.cpp
    src/Graphics/PostProcess/PostProcessStack.cpp
    src/Debug/Debug.cpp
    src/Render/RenderHost.cpp
    src/Render/RenderPipeline.cpp
    src/Render/SkyboxPass.cpp
    src/Render/ShadowPass.cpp
    src/Render/DepthNormalsPass.cpp
    src/Render/RenderResolution.cpp
    src/Input/Input.cpp
    src/Input/Gamepad.cpp
    src/Input/GamepadDb.cpp
    src/Input/GamepadManager.cpp
    src/Input/ActionRegistry.cpp
    src/Input/ControlReader.cpp
    src/Input/InputAction.cpp
    src/Input/InputActionMap.cpp
    src/Input/InputControl.cpp
    src/Input/InputPrompts.cpp
    src/Input/InputRebind.cpp
    src/Input/Drivers/DualSenseProtocol.cpp
    src/Input/Drivers/DualSenseDriver.cpp
    src/Input/Hid/HidGamepadDevice.cpp
    src/Input/Hid/HidGamepadBackend.cpp
    src/Input/Backends/XInputBackend.cpp
    src/Platform/Window.cpp
    src/Platform/SystemPreferences.cpp
    src/Localization/Language.cpp
    src/Localization/Locale.cpp
    src/ThirdParty/stb_image.cpp
    src/ThirdParty/stb_image_write.cpp
    src/ThirdParty/miniaudio_impl.cpp
    src/ThirdParty/tsf_impl.cpp
    src/Audio/AudioEngine.cpp
    src/Audio/AudioAnalysis.cpp
    src/Audio/AudioClip.cpp
    src/Audio/SoundDecoder.cpp
    src/Audio/OneShotVoice.cpp
    src/Audio/AudioHandle.cpp
    src/Audio/SoundFont.cpp
    src/Audio/MidiTrack.cpp
    src/Audio/Resampler.cpp
    src/Audio/AudioStream.cpp
    src/IO/Sound/SoundCook.cpp
    src/Audio/Spatializer/PanSpatializer.cpp
    src/Tilemap/Tileset.cpp
    src/Tilemap/Tilemap.cpp
    src/Tilemap/TilemapRenderer.cpp
    src/Tilemap/TilemapCollider.cpp
    src/Scene/Scene.cpp
    src/Scene/SceneManager.cpp
    src/Scene/Component.cpp
    src/Scene/GameObject.cpp
    src/Scene/Camera.cpp
    src/Scene/AudioListener.cpp
    src/Scene/AudioSource.cpp
    src/Scene/Behaviour.cpp
    src/Scene/BehaviourManager.cpp
    src/Scene/FixedBehaviourManager.cpp
    src/Scene/LateBehaviourManager.cpp
    src/Scene/RendererManager.cpp
    src/Scene/Renderer.cpp
    src/Scene/SpriteRenderer.cpp
    src/Scene/LineRenderer.cpp
    src/Scene/MeshRenderer.cpp
    src/Scene/SkinnedMeshRenderer.cpp
    src/Scene/BuiltinPassDraw.cpp
    src/Scene/BuiltinPassDraw.h
    src/Scene/PlanarReflection.cpp
    src/Scene/SpringBone.cpp
    src/Scene/SpringBoneCollider.cpp
    src/Scene/RayTracingInstances.cpp
    src/Scene/Light.cpp
    src/Scene/ForwardLightGrid.cpp
    src/Scene/Volume.cpp
    src/Scene/VolumeManager.cpp
    src/Scene/TextRenderer.cpp
    src/Scene/Animator.cpp
    src/Scene/KinematicBody2D.cpp
    src/Scene/ShapeRenderer.cpp
    src/IO/Mesh/MeshTangents.cpp
    src/IO/Shader/RayTracingShaderSerialization.cpp
    src/IO/Shader/ShaderSerialization.cpp
    src/UI/RectTransform.cpp
    src/UI/Canvas.cpp
    src/UI/GraphicContext.cpp
    src/UI/Image.cpp
    src/UI/NineSlice.cpp
    src/UI/SDFTextBatch.cpp
    src/UI/EventSystem.cpp
    src/UI/Selectable.cpp
    src/UI/Button.cpp
    src/UI/Toggle.cpp
    src/UI/TextInput.cpp
    src/UI/Slider.cpp
    src/UI/Scrollbar.cpp
    src/UI/Layout/LayoutGroup.cpp
    src/UI/Layout/ContentSizeFitter.cpp
    src/UI/Layout/HorizontalLayoutGroup.cpp
    src/UI/Layout/VerticalLayoutGroup.cpp
    src/UI/Layout/GridLayoutGroup.cpp
    src/UI/Text/Text.cpp
    src/UI/Text/TextLayout.cpp
    src/UI/Text/RichText.cpp
    src/Physics/PhysicsWorld.cpp
    src/Physics/Integrator.cpp
    src/Physics/ContactSolver.cpp
    src/Physics/ContactEvents.cpp
    src/Physics/Ccd.cpp
    src/Physics/NarrowphaseCircle.cpp
    src/Physics/NarrowphasePolygon.cpp
    src/Physics/NarrowphaseDispatch.cpp
    src/Physics/RayPrimitives.cpp
    src/Physics/Queries.cpp
    src/Physics/Sweep.cpp
    src/Physics/PhysicsGlobals.cpp
    src/Physics/UniformGrid.cpp
    src/Physics/Body2D.cpp
    src/Physics/Rigidbody2D.cpp
    src/IO/DirMount.cpp
    src/IO/FileSystem.cpp
    src/IO/FresMount.cpp
    src/IO/FpckReader.cpp
    src/IO/AssetManifest.cpp
    src/IO/AsyncManifestLoader.cpp
    src/IO/ThreadPool.cpp
    src/Graphics/SpriteAtlas.cpp
    src/Graphics/SpriteAnimation.cpp
    src/Scene/SpriteAnimator.cpp
    src/Animation/CubicBezier.cpp
    src/Animation/Easing.cpp
    src/Animation/HumanBodyBones.cpp
    src/Animation/TweenHandle.cpp
    src/Animation/TweenManager.cpp
    src/Animation/Tween.cpp
    src/Animation/SequenceHandle.cpp
    src/Particles/ParticleCurve.cpp
    src/Particles/ParticleGradient.cpp
    src/Particles/ParticleSystem.cpp
    src/RHI/OpenGL/GLES3Device.cpp
    src/RHI/OpenGL/GLES3DeviceTimers.cpp
    src/RHI/CreateDevice.cpp
    src/RHI/DeviceFeature.cpp
    src/RHI/OpenGL/GLES3Shader.cpp
    src/RHI/OpenGL/GLES3Buffer.cpp
    src/RHI/OpenGL/GLES3Pipeline.cpp
    src/RHI/OpenGL/GLES3Texture.cpp
    src/RHI/OpenGL/GLES3RenderTarget.cpp
)

set(FIRE2D_HEADERS
    include/Fire2D/Fire2D.h
    include/Fire2D/Sprite.h
    include/Fire2D/Core/Action.h
    include/Fire2D/Core/Application.h
    include/Fire2D/Core/ApplicationEvent.h
    include/Fire2D/Core/ObjectLifetime.h
    include/Fire2D/Core/WeakRef.h
    include/Fire2D/Core/AssetManager.h
    include/Fire2D/Core/Log.h
    include/Fire2D/Core/LogCapture.h
    include/Fire2D/Graphics/BaseCamera.h
    include/Fire2D/Graphics/Color.h
    include/Fire2D/Graphics/Text/Font.h
    include/Fire2D/Graphics/Text/FontGlyph.h
    include/Fire2D/Graphics/Text/FontType.h
    include/Fire2D/Graphics/GraphicsContext.h
    include/Fire2D/Graphics/Material.h
    include/Fire2D/Graphics/Mesh.h
    include/Fire2D/Graphics/Primitives.h
    include/Fire2D/Graphics/Shader.h
    include/Fire2D/Graphics/Sprite.h
    include/Fire2D/Graphics/SpriteBatch.h
    include/Fire2D/Graphics/SpriteCorners.h
    include/Fire2D/Graphics/LineBatch.h
    include/Fire2D/Graphics/LineJoin.h
    include/Fire2D/Graphics/Stroke.h
    include/Fire2D/Graphics/Shape.h
    include/Fire2D/Graphics/Texture.h
    include/Fire2D/Graphics/TextureFormatSupport.h
    include/Fire2D/Graphics/RenderTexture.h
    include/Fire2D/Graphics/SceneColorGrab.h
    include/Fire2D/Graphics/DepthGrab.h
    include/Fire2D/Graphics/ShadowCascades.h
    include/Fire2D/Graphics/ShadowMap.h
    include/Fire2D/Graphics/AmbientOcclusion.h
    include/Fire2D/Graphics/AmbientOcclusionQuality.h
    include/Fire2D/Graphics/AmbientOcclusionRenderer.h
    include/Fire2D/Graphics/HDRColor.h
    include/Fire2D/Graphics/TonemappingMode.h
    include/Fire2D/Graphics/PostProcess/PostEffect.h
    include/Fire2D/Graphics/RayTracing/RayTracingAccelerationStructure.h
    include/Fire2D/Graphics/RayTracing/RayTracingInstanceSettings.h
    include/Fire2D/Graphics/RayTracing/RayTracingSceneLayout.h
    include/Fire2D/Graphics/RayTracing/RayTracingShader.h
    include/Fire2D/Graphics/PostProcess/MaterialEffect.h
    include/Fire2D/Graphics/PostProcess/PostProcessContext.h
    include/Fire2D/Graphics/PostProcess/PostProcessStack.h
    include/Fire2D/Graphics/PostProcess/Bloom.h
    include/Fire2D/Graphics/PostProcess/ColorAdjustments.h
    include/Fire2D/Graphics/PostProcess/Tonemapping.h
    include/Fire2D/Graphics/PostProcess/VolumetricFog.h
    include/Fire2D/Graphics/PostProcess/VolumetricFogRenderer.h
    include/Fire2D/Graphics/Volume/VolumeComponent.h
    include/Fire2D/Graphics/Volume/VolumeInterpolate.h
    include/Fire2D/Graphics/Volume/VolumeParameter.h
    include/Fire2D/Graphics/Volume/VolumeProfile.h
    include/Fire2D/Graphics/Volume/VolumeStack.h
    include/Fire2D/Graphics/PostProcess/PostBlitter.h
    include/Fire2D/Debug/Debug.h
    include/Fire2D/Graphics/Vertex.h
    include/Fire2D/Graphics/VertexLayout.h
    include/Fire2D/Graphics/VertexAttributes.h
    include/Fire2D/Input/DualSense.h
    include/Fire2D/Input/Drivers/DualSenseProtocol.h
    include/Fire2D/Input/Gamepad.h
    include/Fire2D/Input/GamepadDb.h
    include/Fire2D/Input/GamepadDevice.h
    include/Fire2D/Input/GamepadTypes.h
    include/Fire2D/Input/Input.h
    include/Fire2D/Input/InputAction.h
    include/Fire2D/Input/InputActionMap.h
    include/Fire2D/Input/InputBinding.h
    include/Fire2D/Input/InputControl.h
    include/Fire2D/Input/InputDeviceKind.h
    include/Fire2D/Input/InputPrompts.h
    include/Fire2D/Input/InputRebind.h
    include/Fire2D/Input/Keys.h
    include/Fire2D/Input/Touch.h
    include/Fire2D/Input/TouchPhase.h
    include/Fire2D/Math/Math.h
    include/Fire2D/Math/Mathf.h
    include/Fire2D/Math/Vec2.h
    include/Fire2D/Math/Vec3.h
    include/Fire2D/Math/Vec4.h
    include/Fire2D/Math/Mat3.h
    include/Fire2D/Math/Mat4.h
    include/Fire2D/Math/Quat.h
    include/Fire2D/Math/Rect.h
    include/Fire2D/Math/Bounds.h
    include/Fire2D/Math/Plane.h
    include/Fire2D/Math/Frustum.h
    include/Fire2D/Math/ITransform.h
    include/Fire2D/Platform/Android.h
    include/Fire2D/Platform/AndroidJni.h
    include/Fire2D/Platform/AndroidPlugins.h
    include/Fire2D/Platform/GraphicsOutput.h
    include/Fire2D/Platform/Window.h
    include/Fire2D/Platform/PlatformTime.h
    include/Fire2D/Platform/PlatformPaths.h
    include/Fire2D/Platform/FileDialog.h
    include/Fire2D/Platform/SystemPreferences.h
    include/Fire2D/Platform/SystemTheme.h
    include/Fire2D/Localization/Language.h
    include/Fire2D/Localization/Locale.h
    include/Fire2D/UI/Button.h
    include/Fire2D/UI/Canvas.h
    include/Fire2D/UI/EventSystem.h
    include/Fire2D/UI/Graphic.h
    include/Fire2D/UI/Image.h
    include/Fire2D/UI/PointerHandler.h
    include/Fire2D/UI/RectTransform.h
    include/Fire2D/UI/SDFTextBatch.h
    include/Fire2D/UI/Selectable.h
    include/Fire2D/UI/Slider.h
    include/Fire2D/UI/Scrollbar.h
    include/Fire2D/UI/Text.h
    include/Fire2D/UI/Toggle.h
    include/Fire2D/UI/Text/RichText.h
    include/Fire2D/UI/Text/Utf8.h
    include/Fire2D/UI/VertexSDFText.h
    include/Fire2D/UI/Layout/LayoutPadding.h
    include/Fire2D/UI/Layout/LayoutGroup.h
    include/Fire2D/UI/Layout/HorizontalLayoutGroup.h
    include/Fire2D/UI/Layout/VerticalLayoutGroup.h
    include/Fire2D/UI/Layout/GridLayoutGroup.h
    include/Fire2D/UI/Layout/ContentSizeFitter.h
    include/Fire2D/UI/Layout/ILayoutElement.h
    include/Fire2D/Scene/Behaviour.h
    include/Fire2D/Scene/BehaviourManager.h
    include/Fire2D/Scene/Component.h
    include/Fire2D/Scene/ComponentList.h
    include/Fire2D/Scene/RenderStats.h
    include/Fire2D/Scene/FixedBehaviourManager.h
    include/Fire2D/Scene/IEnabled.h
    include/Fire2D/Scene/LateBehaviourManager.h
    include/Fire2D/Scene/Renderer.h
    include/Fire2D/Scene/RendererOrder.h
    include/Fire2D/Scene/RendererManager.h
    include/Fire2D/Scene/SpriteRenderer.h
    include/Fire2D/Scene/LineRenderer.h
    include/Fire2D/Scene/MeshRenderer.h
    include/Fire2D/Scene/RayTracingInstances.h
    include/Fire2D/Scene/ShapeRenderer.h
    include/Fire2D/Scene/Camera.h
    include/Fire2D/Scene/AudioListener.h
    include/Fire2D/Scene/AudioSource.h
    include/Fire2D/Scene/GameObject.h
    include/Fire2D/Scene/Scene.h
    include/Fire2D/Scene/SceneApp.h
    include/Fire2D/Physics/Collider.h
    include/Fire2D/Physics/CircleCollider.h
    include/Fire2D/Physics/BoxCollider.h
    include/Fire2D/Physics/CapsuleCollider.h
    include/Fire2D/Physics/PolygonCollider.h
    include/Fire2D/Physics/ICompositeCollider.h
    include/Fire2D/Physics/PhysicsWorld.h
    include/Fire2D/Physics/UniformGrid.h
    include/Fire2D/Physics/Contact.h
    include/Fire2D/Physics/Rigidbody2D.h
    include/Fire2D/IO/Crc32.h
    include/Fire2D/IO/FileSystem.h
    include/Fire2D/IO/FpckReader.h
    include/Fire2D/IO/FresMount.h
    include/Fire2D/IO/IMount.h
    include/Fire2D/IO/AssetManifest.h
    include/Fire2D/IO/AsyncManifestLoader.h
    include/Fire2D/IO/ThreadPool.h
    include/Fire2D/IO/Sprite/SpriteRect.h
    include/Fire2D/IO/Sprite/SpriteAtlasData.h
    include/Fire2D/IO/Sprite/SpriteAtlasSerialization.h
    include/Fire2D/IO/Sprite/SpriteData.h
    include/Fire2D/IO/Sprite/SpriteSerialization.h
    include/Fire2D/IO/Sprite/Layout/FsaHeader.h
    include/Fire2D/IO/Sprite/Layout/FsaSpriteEntry.h
    include/Fire2D/IO/Sprite/Layout/FsprHeader.h
    include/Fire2D/IO/Sound/AudioClipData.h
    include/Fire2D/IO/Sound/AudioClipSerialization.h
    include/Fire2D/IO/Sound/Layout/FsndHeader.h
    include/Fire2D/IO/Sound/Layout/SoundFlags.h
    include/Fire2D/IO/Sound/SoundCodec.h
    include/Fire2D/IO/Sound/SoundLoadType.h
    include/Fire2D/IO/Sound/SoundCook.h
    include/Fire2D/IO/Font/FontAtlasReference.h
    include/Fire2D/IO/Font/FontCharacter.h
    include/Fire2D/IO/Font/FontData.h
    include/Fire2D/IO/Font/FontKerningPair.h
    include/Fire2D/IO/Font/FontSerialization.h
    include/Fire2D/IO/Font/Layout/FntFlags.h
    include/Fire2D/IO/Font/Layout/FntGlyph.h
    include/Fire2D/IO/Font/Layout/FntHeader.h
    include/Fire2D/Graphics/AtlasSprite.h
    include/Fire2D/Graphics/SpriteAtlas.h
    include/Fire2D/Graphics/AnimationLoopMode.h
    include/Fire2D/Graphics/SpriteAnimation.h
    include/Fire2D/Graphics/SpriteAnimationFrame.h
    include/Fire2D/Scene/SpriteAnimator.h
    include/Fire2D/Scene/Animator.h
    include/Fire2D/Scene/AnimatorState.h
    include/Fire2D/Scene/AnimatorTransition.h
    include/Fire2D/Animation/Easing.h
    include/Fire2D/Animation/Tween.h
    include/Fire2D/Animation/TweenHandle.h
    include/Fire2D/Animation/TweenImpl.h
    include/Fire2D/Animation/TweenLoopType.h
    include/Fire2D/Animation/TweenManager.h
    include/Fire2D/Animation/SequenceHandle.h
    include/Fire2D/Animation/SequenceImpl.h
    include/Fire2D/IO/Fpck/Fpck.h
    include/Fire2D/IO/Fpck/FpckCodec.h
    include/Fire2D/IO/Fpck/FpckEntry.h
    include/Fire2D/IO/Fpck/FpckHeader.h
    include/Fire2D/IO/Fres/Fres.h
    include/Fire2D/IO/Fres/FresAssetEntry.h
    include/Fire2D/IO/Fres/FresFpckEntry.h
    include/Fire2D/IO/Fres/FresFpckFlags.h
    include/Fire2D/IO/Fres/FresHeader.h
    include/Fire2D/IO/Texture/TextureData.h
    include/Fire2D/IO/Texture/TextureFilterChoice.h
    include/Fire2D/IO/Texture/TextureFormat.h
    include/Fire2D/IO/Texture/TextureSerialization.h
    include/Fire2D/IO/Texture/ImageConversion.h
    include/Fire2D/IO/Texture/Layout/TextureFlags.h
    include/Fire2D/IO/Texture/Layout/TextureHeader.h
    include/Fire2D/IO/Mesh/MeshData.h
    include/Fire2D/IO/Mesh/ModelData.h
    include/Fire2D/IO/Mesh/ModelMaterial.h
    include/Fire2D/IO/Mesh/ModelTexture.h
    include/Fire2D/IO/Mesh/ModelSerialization.h
    include/Fire2D/IO/Mesh/Layout/FmeshHeader.h
    include/Fire2D/IO/Texture/Codec/BlockCompression.h
    include/Fire2D/IO/Texture/Codec/Bc7.h
    include/Fire2D/IO/Texture/Codec/Bc6h.h
    include/Fire2D/IO/Manifest/Manifest.h
    include/Fire2D/IO/Manifest/ManifestAssetType.h
    include/Fire2D/IO/Manifest/ManifestEntry.h
    include/Fire2D/IO/Manifest/ManifestTextureFlags.h
    include/Fire2D/IO/Manifest/ManifestHeader.h
    include/Fire2D/Audio/AudioBus.h
    include/Fire2D/Audio/AudioEngine.h
    include/Fire2D/Audio/AudioVoice.h
    include/Fire2D/Audio/AudioClip.h
    include/Fire2D/Audio/OneShotVoice.h
    include/Fire2D/Audio/AudioHandle.h
    include/Fire2D/Audio/AudioPlayParams.h
    include/Fire2D/Audio/SoundFont.h
    include/Fire2D/Audio/MidiTrack.h
    include/Fire2D/Audio/Resampler.h
    include/Fire2D/Audio/AudioStream.h
    include/Fire2D/Audio/AudioRolloffMode.h
    include/Fire2D/Audio/RolloffCurve.h
    include/Fire2D/Audio/ListenerState.h
    include/Fire2D/Audio/VoiceSpatial.h
    include/Fire2D/Audio/VoiceRampState.h
    include/Fire2D/Audio/Spatializer/ISpatializer.h
    include/Fire2D/Audio/Spatializer/PanSpatializer.h
    include/Fire2D/Tilemap/TileBehavior.h
    include/Fire2D/Tilemap/Tileset.h
    include/Fire2D/Tilemap/Tilemap.h
    include/Fire2D/Tilemap/TilemapCollider.h
    include/Fire2D/Particles/ColorOverLifetime.h
    include/Fire2D/Particles/EmissionModule.h
    include/Fire2D/Particles/Particle.h
    include/Fire2D/Particles/ParticleCurve.h
    include/Fire2D/Particles/ParticleGradient.h
    include/Fire2D/Particles/ParticleInitModule.h
    include/Fire2D/Particles/ParticleSystem.h
    include/Fire2D/Particles/RenderModule.h
    include/Fire2D/Particles/RotationOverLifetime.h
    include/Fire2D/Particles/ShapeModule.h
    include/Fire2D/Particles/SizeOverLifetime.h
    include/Fire2D/Particles/SubEmitterModule.h
    include/Fire2D/Particles/VelocityOverLifetime.h
    include/Fire2D/IO/Shader/ShaderBinaryTarget.h
    include/Fire2D/IO/Shader/ShaderData.h
    include/Fire2D/IO/Shader/ShaderPass.h
    include/Fire2D/IO/Shader/ShaderProgramBlobs.h
    include/Fire2D/IO/Shader/ShaderProperty.h
    include/Fire2D/IO/Shader/ShaderRenderState.h
    include/Fire2D/IO/Shader/ShaderSamplerBinding.h
    include/Fire2D/IO/Shader/ShaderSerialization.h
    include/Fire2D/IO/Shader/ShaderTextureOptions.h
    include/Fire2D/IO/Shader/ShaderUboField.h
    include/Fire2D/IO/Shader/ShaderVariant.h
    include/Fire2D/IO/Shader/SubShader.h
    include/Fire2D/IO/Shader/Layout/SerializedRenderState.h
    include/Fire2D/IO/Shader/Layout/SerializedVertexFormat.h
    include/Fire2D/IO/Shader/RayTracingBinding.h
    include/Fire2D/IO/Shader/RayTracingConstant.h
    include/Fire2D/IO/Shader/RayTracingHitGroup.h
    include/Fire2D/IO/Shader/RayTracingShaderData.h
    include/Fire2D/IO/Shader/RayTracingShaderSerialization.h
    include/Fire2D/RHI/RHITypes.h
    include/Fire2D/RHI/TextureOrigin.h
    include/Fire2D/RHI/IShader.h
    include/Fire2D/RHI/IBuffer.h
    include/Fire2D/RHI/IPipeline.h
    include/Fire2D/RHI/ITexture.h
    include/Fire2D/RHI/IRenderTarget.h
    include/Fire2D/RHI/IRenderDevice.h
    include/Fire2D/RHI/DeviceInitInfo.h
    include/Fire2D/RHI/DeviceFeature.h
    include/Fire2D/RHI/IAccelerationStructure.h
    include/Fire2D/RHI/IRayTracingPipeline.h
    include/Fire2D/RHI/RayTracingDispatchDesc.h
    include/Fire2D/RHI/RayTracingPipelineDesc.h
    include/Fire2D/RHI/RayTracingTypes.h
    include/Fire2D/RHI/SamplerDesc.h
    src/RHI/OpenGL/GLHeaders.h
    src/RHI/OpenGL/GLES3Device.h
    src/RHI/OpenGL/GLES3Shader.h
    src/RHI/OpenGL/GLES3Buffer.h
    src/RHI/OpenGL/GLES3Pipeline.h
    src/RHI/OpenGL/GLES3Texture.h
)

if(FIRE2D_SHARED)
    add_library(Fire2DEngine SHARED ${FIRE2D_SOURCES} ${FIRE2D_HEADERS})
    target_compile_definitions(Fire2DEngine PRIVATE FIRE2D_BUILD_DLL)
else()
    add_library(Fire2DEngine STATIC ${FIRE2D_SOURCES} ${FIRE2D_HEADERS})
    target_compile_definitions(Fire2DEngine PUBLIC FIRE2D_STATIC)
endif()

add_library(Fire2D::Engine ALIAS Fire2DEngine)

# Какие бэкенды собраны (родной GLES / ANGLE / Direct3D 12). Порядок выбора - в
# рантайме, задаётся FIRE2D_RHI_BACKENDS (см. cmake/Fire2DRenderBackends.cmake).
set(FIRE2D_ENGINE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
fire2d_apply_render_backends(Fire2DEngine)

generate_export_header(Fire2DEngine
    BASE_NAME FIRE2D
    EXPORT_FILE_NAME ${CMAKE_CURRENT_BINARY_DIR}/include/Fire2D/Fire2DExport.h
)

target_include_directories(Fire2DEngine
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
)

# ---- Vendored single-header libs ----
# stb (image / rect_pack / truetype), miniaudio, TinySoundFont (tsf + tml) -
# headers лежат в src/ThirdParty/<lib>/. Implementations - отдельные .cpp
# wrapper'ы (stb_image.cpp, miniaudio_impl.cpp, tsf_impl.cpp) уже в
# FIRE2D_SOURCES выше.
set(_FIRE2D_TP "${CMAKE_CURRENT_SOURCE_DIR}/src/ThirdParty")
target_include_directories(Fire2DEngine PRIVATE
    "${_FIRE2D_TP}/stb"
    "${_FIRE2D_TP}/miniaudio"
    "${_FIRE2D_TP}/tsf"
)

# ---- Window backend + GL loader ----
if(ANDROID)
    target_sources(Fire2DEngine PRIVATE
        src/Platform/Android/AndroidJni.cpp
        src/Platform/Android/AndroidPlugins.cpp
        src/Platform/Android/WindowBackend_Android.cpp)
    target_include_directories(Fire2DEngine PRIVATE
        "${ANDROID_NDK}/sources/android/native_app_glue")
    target_link_libraries(Fire2DEngine PRIVATE android EGL log)
else()
    target_sources(Fire2DEngine PRIVATE
        src/Platform/GLFW/WindowBackend_GLFW.cpp
        src/Platform/GLFW/InputMapping_GLFW.cpp
        src/Input/Backends/GlfwGamepadBackend.cpp)
    target_compile_definitions(Fire2DEngine PRIVATE FIRE2D_HAS_GLFW)
endif()

if(EMSCRIPTEN)
    # Порт GLFW3 идёт внутри Emscripten; символы GL - тоже.
    target_link_options(Fire2DEngine PUBLIC
        "-sUSE_GLFW=3"
        "-sMIN_WEBGL_VERSION=2"
        "-sMAX_WEBGL_VERSION=2"
        "-sFULL_ES3=1"
    )
else()
    if(NOT ANDROID)
        # Vendored 3.4 - external/glfw/ (без docs/tests/examples).
        set(GLFW_BUILD_DOCS      OFF CACHE BOOL "" FORCE)
        set(GLFW_BUILD_TESTS     OFF CACHE BOOL "" FORCE)
        set(GLFW_BUILD_EXAMPLES  OFF CACHE BOOL "" FORCE)
        set(GLFW_INSTALL         OFF CACHE BOOL "" FORCE)
        add_subdirectory(external/glfw EXCLUDE_FROM_ALL)
        target_link_libraries(Fire2DEngine PRIVATE glfw)
    endif()

    # ---- glad (OpenGL ES 3.0 loader) - pre-generated, без Python/XML ----
    # gles2.c/gles2.h сгенерированы glad 2.0.6 один раз offline для
    # api=gles2=3.0. Если понадобится другой API/extensions - перегенерить
    # на glad.sh и заменить src/include в src/ThirdParty/glad/.
    add_library(glad_gles2 STATIC "${_FIRE2D_TP}/glad/src/gles2.c")
    target_include_directories(glad_gles2 PUBLIC
        $<BUILD_INTERFACE:${_FIRE2D_TP}/glad/include>)
    set_target_properties(glad_gles2 PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_link_libraries(Fire2DEngine PUBLIC glad_gles2)
    target_compile_definitions(Fire2DEngine PUBLIC FIRE2D_USE_GLAD)
endif()

# MSVC: оконный .exe (WIN32_EXECUTABLE - Release-демо, fire2d_setup_target) по
# умолчанию стартует с WinMain; приложения Fire2D пишут int main() - как под
# MinGW (-mwindows), поэтому точка входа - mainCRTStartup. Консольные .exe и DLL
# не трогаются.
target_link_options(Fire2DEngine INTERFACE
    "$<$<AND:$<CXX_COMPILER_ID:MSVC>,$<STREQUAL:$<TARGET_PROPERTY:TYPE>,EXECUTABLE>,$<BOOL:$<TARGET_PROPERTY:WIN32_EXECUTABLE>>>:/ENTRY:mainCRTStartup>")

# MSVC: заголовки движка - UTF-8; PUBLIC - чтобы и код игры читал их как UTF-8
# (в кодовых страницах вроде cp932 байты UTF-8 в комментарии могут "съесть" перевод строки).
target_compile_options(Fire2DEngine PUBLIC "$<$<COMPILE_LANG_AND_ID:CXX,MSVC>:/utf-8>")
if(MSVC)
    target_compile_options(Fire2DEngine PRIVATE /W4 /permissive-)
else()
    target_compile_options(Fire2DEngine PRIVATE -Wall -Wextra -Wpedantic)
    # Реализации вендорных single-header библиотек - без предупреждений движка.
    set_source_files_properties(
        src/ThirdParty/stb_image.cpp src/ThirdParty/stb_image_write.cpp
        src/ThirdParty/miniaudio_impl.cpp src/ThirdParty/tsf_impl.cpp
        PROPERTIES COMPILE_OPTIONS "-w")
endif()

# Сжатие движка (IO::Compression, свой LZ4; см. cmake/Fire2DCompression.cmake).
# PUBLIC: игры зовут IO::Compression::Lz4 напрямую. Та же библиотека - у Fire2DPackc.
target_link_libraries(Fire2DEngine PUBLIC Fire2DCompression)

# Блочное сжатие текстур (BC7 / BC6H, см. cmake/Fire2DTextureCodec.cmake): распаковка на CPU.
target_link_libraries(Fire2DEngine PUBLIC Fire2DTextureCodec)

# Сериализация (IO::Serialization::Json, см. cmake/Fire2DSerialization.cmake). PUBLIC - для игр.
target_link_libraries(Fire2DEngine PUBLIC Fire2DSerialization)

# Vendored аудио-кодеки (см. cmake/Fire2DSoundCodec.cmake): QOA + stb_vorbis -
# декод .fsnd, Vorbis-бэкенд miniaudio, SF3 у TinySoundFont.
target_link_libraries(Fire2DEngine PRIVATE Fire2DSoundCodec)

# DWM API (Windows only) - DwmGetCompositionTimingInfo используется GLES3Device
# для VBLANK-anchored timing (см. GLES3Device::GetTime). Закрывает gap
# OpenGL vs DXGI present timing без переписывания backend'а.
# winmm - timeBeginPeriod(1): точность sleep_for для frame pacing'а
# (см. Application::InitInfrastructure).
if(WIN32 AND NOT EMSCRIPTEN)
    target_link_libraries(Fire2DEngine PRIVATE dwmapi winmm)
endif()

# Платформенный фасад тайминга (Fire2D::Platform) - per-OS translation unit.
# Application/Window зовут фасад, сами без #ifdef по ОС. Win32 = high-res
# waitable timer + DwmFlush; generic = sleep_for + busy-spin (Linux/Mac/web).
if(WIN32 AND NOT EMSCRIPTEN)
    target_sources(Fire2DEngine PRIVATE src/Platform/Win32/PlatformTime_Win32.cpp)
else()
    target_sources(Fire2DEngine PRIVATE src/Platform/Generic/PlatformTime_Generic.cpp)
endif()

# Платформенный фасад путей (Fire2D::Platform - persistent/data/temp). Общая
# композиция (PlatformPaths.cpp) всегда; per-OS примитивы - translation unit.
target_sources(Fire2DEngine PRIVATE src/Platform/PlatformPaths.cpp)
if(ANDROID)
    target_sources(Fire2DEngine PRIVATE src/Platform/Android/PlatformPaths_Android.cpp)
elseif(WIN32 AND NOT EMSCRIPTEN)
    target_sources(Fire2DEngine PRIVATE src/Platform/Win32/PlatformPaths_Win32.cpp)
else()
    target_sources(Fire2DEngine PRIVATE src/Platform/Generic/PlatformPaths_Generic.cpp)
endif()

# HID-транспорт геймпадов (свои драйверы: DualSense...). Win32 = SetupAPI +
# hid.dll + CM_Register_Notification (hot-plug); прочие платформы - пустой
# транспорт (геймпады через GLFW; Linux hidraw / macOS IOKit - позже).
# XInput грузится динамически (xinput1_4/1_3/9_1_0) - без линковки.
if(WIN32 AND NOT EMSCRIPTEN)
    target_sources(Fire2DEngine PRIVATE src/Input/Hid/HidTransport_Win32.cpp)
    target_link_libraries(Fire2DEngine PRIVATE hid setupapi cfgmgr32)
else()
    target_sources(Fire2DEngine PRIVATE src/Input/Hid/HidTransport_Null.cpp)
endif()

# Платформенный фасад файловых диалогов (Fire2D::Platform::OpenFileDialog).
# Win32 = Common Item Dialog (COM: ole32/uuid, SHCreateItemFromParsingName:
# shell32); прочие платформы - Unsupported.
if(WIN32 AND NOT EMSCRIPTEN)
    target_sources(Fire2DEngine PRIVATE src/Platform/Win32/FileDialog_Win32.cpp)
    target_link_libraries(Fire2DEngine PRIVATE ole32 uuid shell32)
else()
    target_sources(Fire2DEngine PRIVATE src/Platform/Generic/FileDialog_Generic.cpp)
endif()

# Платформенный фасад настроек пользователя ОС (Fire2D::Platform::GetSystemLocale /
# GetSystemTheme). Win32 = GetUserPreferredUILanguages + реестр (advapi32);
# прочие - Linux: язык из окружения; web/Android/macOS - Unsupported.
if(WIN32 AND NOT EMSCRIPTEN)
    target_sources(Fire2DEngine PRIVATE src/Platform/Win32/SystemPreferences_Win32.cpp)
    target_link_libraries(Fire2DEngine PRIVATE advapi32)
else()
    target_sources(Fire2DEngine PRIVATE src/Platform/Generic/SystemPreferences_Generic.cpp)
endif()

# -----------------------------------------------------------------------------
# Built-in shaders. Компилируются Fire2DShaderc при билде и встраиваются как
# C++ массивы байт в Fire2DEngine.lib - игре не нужно таскать .fgs.
# -----------------------------------------------------------------------------
if(TARGET Fire2DShaderc)
    # Пути относительные к fire2dengine/ (CALLER's CMAKE_CURRENT_SOURCE_DIR).
    # Это позволяет engine'у работать как submodule в parent project'е.
    fire2d_add_shader(TARGET Fire2DEngine SHADER shaders/Sprite.shader)
    fire2d_add_shader(TARGET Fire2DEngine SHADER shaders/Line.shader)
    fire2d_add_shader(TARGET Fire2DEngine SHADER shaders/SDF_Text.shader)
    fire2d_add_shader(TARGET Fire2DEngine SHADER shaders/FinalPost.shader)
    fire2d_add_shader(TARGET Fire2DEngine SHADER shaders/Blit.shader)
    fire2d_add_shader(TARGET Fire2DEngine SHADER shaders/ColorGradingLut.shader)
    fire2d_add_shader(TARGET Fire2DEngine SHADER shaders/MaskResolve.shader)
    fire2d_add_shader(TARGET Fire2DEngine SHADER shaders/Unlit.shader)
    fire2d_add_shader(TARGET Fire2DEngine SHADER shaders/Refraction.shader)
    fire2d_add_shader(TARGET Fire2DEngine SHADER shaders/Skybox.shader)
    fire2d_add_shader(TARGET Fire2DEngine SHADER shaders/SimpleLit.shader)
    fire2d_add_shader(TARGET Fire2DEngine SHADER shaders/Lit.shader)
    fire2d_add_shader(TARGET Fire2DEngine SHADER shaders/ShadowCaster.shader)
    fire2d_add_shader(TARGET Fire2DEngine SHADER shaders/ShadowCasterTwoSided.shader)
    fire2d_add_shader(TARGET Fire2DEngine SHADER shaders/DepthNormals.shader)
    fire2d_add_shader(TARGET Fire2DEngine SHADER shaders/DepthNormalsTwoSided.shader)
    fire2d_add_shader(TARGET Fire2DEngine SHADER shaders/AmbientOcclusion.shader)
    fire2d_add_shader(TARGET Fire2DEngine SHADER shaders/Bloom.shader)
    fire2d_add_shader(TARGET Fire2DEngine SHADER shaders/VolumetricFog.shader)
    fire2d_add_shader(TARGET Fire2DEngine SHADER shaders/LensFlare.shader)
endif()

# -----------------------------------------------------------------------------
# Default window icon. Fire2DIconc встраивает assets/Fire2D_Icon_app.png (256)
# как C++ байт-массив kIcon_Default (F2DI-блоб, 16/32/48 RGBA8) в Fire2DEngine
# - даёт zero-config иконку любому таргету, линкующему Fire2D::Engine (тот же
# приём, что kShader_Sprite). FIRE2D_HAS_DEFAULT_ICON говорит Window.cpp, что
# символ есть (при FIRE2D_BUILD_TOOLS=OFF дефолта нет → GLFW-иконка).
# -----------------------------------------------------------------------------
if(TARGET Fire2DIconc AND NOT ANDROID)
    set(_icon_default_cpp "${CMAKE_CURRENT_BINARY_DIR}/Fire2D_DefaultIcon.cpp")
    add_custom_command(
        OUTPUT "${_icon_default_cpp}"
        COMMAND $<TARGET_FILE:Fire2DIconc>
                --input "${CMAKE_CURRENT_SOURCE_DIR}/assets/Fire2D_Icon_app.png"
                --emit-cpp "${_icon_default_cpp}" --symbol Default --sizes 16,32,48
        DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/Fire2D_Icon_app.png" Fire2DIconc
        COMMENT "Fire2DIconc: embed default window icon (kIcon_Default)"
        VERBATIM)
    target_sources(Fire2DEngine PRIVATE "${_icon_default_cpp}")
    target_compile_definitions(Fire2DEngine PRIVATE FIRE2D_HAS_DEFAULT_ICON)
endif()
