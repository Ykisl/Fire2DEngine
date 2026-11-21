#pragma once

#include "Fire2D/Fire2DExport.h"
#include "Fire2D/Math/Math.h"
#include "Fire2D/RHI/IRenderDevice.h"
#include "Fire2D/Shading/ShaderAsset.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string_view>
#include <vector>

namespace Fire2D::Graphics {
using namespace Math;

// Высокоуровневая обёртка: vertex + fragment шейдеры + pipeline в одной
// сущности. Скрывает RHI-бойлерплейт и текущее устройство - прикладной
// код работает с цельной «программой» без ссылок на device.
//
// Единственный путь создания - из распарсенного .fgs (Fire2DShaderc собирает
// его из .shader HLSL в мульти-таргет blob). Никакого backend-специфичного
// GLSL/MSL/HLSL в C++: и движковые built-in'ы (Sprite/Line/SDF_Text), и
// пользовательские шейдеры авторятся одинаково через .shader → fire2d_add_shader.
class FIRE2D_EXPORT Shader {
public:
    // Создать из распарсенного .fgs. Биндит engine built-ins через UBO.
    //
    // Vertex layout по умолчанию берётся из reflection (записан в .fgs
    // packager'ом из SPIR-V VS-stage_inputs). Если нужно custom packing
    // (padding, interleaved data) - передай свой; пустой attributes означает
    // «использовать reflected».
    //
    // Возвращает nullptr, если в asset нет подходящего target'а под
    // активный RHI device.
    static std::shared_ptr<Shader> FromBinary(
        const Shading::ShaderAsset& asset,
        const RHI::VertexLayout&    overrideLayout = {});

    // Удобный shortcut: прочитать .fgs с диска + создать pipeline.
    // По умолчанию vertex layout берётся из reflection. Передавай свой только
    // если нужно non-default packing.
    static std::shared_ptr<Shader> FromFile(
        const std::string&       path,
        const RHI::VertexLayout& overrideLayout = {});

    // Удобный shortcut: распарсить .fgs-blob из памяти + создать pipeline.
    // Схлопывает ParseShaderBinary + FromBinary - для embed'нутых .fgs-массивов
    // из fire2d_add_shader (kShader_*). Layout по умолчанию из reflection.
    static std::shared_ptr<Shader> FromMemory(
        const std::uint8_t*      data,
        std::size_t              size,
        const RHI::VertexLayout& overrideLayout = {});

    Shader(const Shader&)            = delete;
    Shader& operator=(const Shader&) = delete;
    ~Shader();

    // Пересобрать все pipeline'ы из нового asset'а. Старые pipeline'ы
    // освобождаются, новые встают на их места. Все Material'ы, держащие
    // shared_ptr<Shader>, продолжают работать - внутри они дёргают новые
    // pipeline'ы автоматически.
    //
    // Возвращает false при любой ошибке (asset невалиден / pipeline link
    // не прошёл и т.п.) - в этом случае старые pipeline'ы остаются на месте,
    // и шейдер продолжает работать как до вызова.
    bool ReloadPipelines(const Shading::ShaderAsset& asset);

    // Делает указанный pass этого шейдера активным.
    //   passIdx     - индекс pass'а (см. PassCount()). 0 - первый/единственный.
    //   keywordMask - multi_compile-маска (см. KeywordBit).
    // Без аргументов - baseline pass 0 / mask 0.
    void Bind()                                                  { Bind(0, 0); }
    void Bind(uint64_t keywordMask)                              { Bind(0, keywordMask); }
    void Bind(uint32_t passIdx, uint64_t keywordMask);

    // Число pass'ов в активном SubShader'е. Для single-pass = 1.
    uint32_t PassCount() const { return (uint32_t)m_PassPipelines.size(); }

    // Отсечение граней pass'а (`cull` в .shader). Off - двусторонний материал:
    // его тень встроенный отбрасыватель рисует тоже обеими сторонами.
    RHI::CullMode PassCullMode(uint32_t passIdx) const {
        return passIdx < m_PassCull.size() ? m_PassCull[passIdx] : RHI::CullMode::Back;
    }

    // Возвращает bit position keyword'а в keywordMask (1 << index).
    // 0, если keyword не объявлен в .shader - Enable/Disable на таком имени
    // не делают ничего (можно безопасно вызывать).
    uint64_t KeywordBit(std::string_view name) const;

    // --- Глобальные keyword'ы --------------------------------------------
    // Влияют на ВСЕ Material'ы / Shader'ы при выборе variant'а. Полезно для
    // game-wide настроек: QUALITY_LOW, FOG_ON, HDR - один вызов меняет
    // поведение всей сцены без перебора материалов.
    //
    // Если конкретный шейдер не объявил keyword в multi_compile, для него
    // это no-op (бит не существует → не влияет на mask).
    FIRE2D_EXPORT static void EnableGlobalKeyword (std::string_view name);
    FIRE2D_EXPORT static void DisableGlobalKeyword(std::string_view name);
    FIRE2D_EXPORT static bool IsGlobalKeywordEnabled(std::string_view name);

    // Привязать текстурный юнит к sampler-uniform'у по имени (glUniform1i).
    // GLSL ES 3.0 не поддерживает layout(binding=N) для sampler'ов, поэтому
    // sampler-слоты ассоциируются этой per-name записью (см. Material::ApplyPass).
    // Все прочие uniform'ы идут через EngineConstants/MaterialConstants UBO.
    void SetInt(const char* name, int v);

    // Baseline pipeline (pass 0, mask=0). Для специфичного variant'а - Bind(...).
    RHI::IPipeline*               Pipeline()   const {
        if (m_PassPipelines.empty() || m_PassPipelines[0].empty()) return nullptr;
        return m_PassPipelines[0][0].get();
    }
    const std::vector<Shading::UboField>&  MaterialFields() const { return m_MaterialFields; }
    uint32_t                      MaterialUboSize() const { return m_MaterialUboSize; }
    const std::vector<Shading::SamplerBinding>& Samplers() const { return m_Samplers; }
    // Property metadata из .shader - Material использует для автозаполнения
    // дефолтов при создании.
    const std::vector<Shading::ShaderProperty>& Properties() const { return m_Properties; }

    // Render queue из `tags { "Queue" = ... }` активного SubShader'а (Unity-
    // parity: Background=1000, Geometry=2000, AlphaTest=2450, Transparent=3000,
    // Overlay=4000, + оффсет "Geometry+10"=2010, + сырой int). НЕТ тега →
    // Geometry(2000), как в Unity (opaque-by-default). Material с дефолтным
    // (-1) renderQueue берёт ЭТО значение; явный SetRenderQueue его перебивает.
    int RenderQueue() const { return m_RenderQueue; }

private:
    Shader() = default;

    // Структура: внешний array - pass, внутренний - variant (keywordMask).
    // Для multi-pass шейдера m_PassPipelines.size() = N, каждый внутренний
    // массив длины 2^K где K - число keyword'ов в pass'е.
    std::vector<std::vector<std::unique_ptr<RHI::IShader>>>   m_PassVertexShaders;
    std::vector<std::vector<std::unique_ptr<RHI::IShader>>>   m_PassFragmentShaders;
    std::vector<std::vector<std::unique_ptr<RHI::IPipeline>>> m_PassPipelines;
    // MVP: keywords/properties/UBO-layout общие для всех pass'ов одного
    // шейдера (HLSL prefix инжектится одинаково). Если когда-то понадобятся
    // per-pass keywords - добавим внешний массив.
    std::vector<std::string>                     m_Keywords;     // bit → name

    // UBO-reflection: Material'у нужны эти поля, чтобы знать куда писать
    // значения и какой текстурный slot использовать.
    uint32_t                            m_MaterialUboSize = 0;
    std::vector<Shading::UboField>      m_MaterialFields;
    std::vector<Shading::SamplerBinding> m_Samplers;    // объединение по всем pass'ам
    std::vector<Shading::ShaderProperty> m_Properties;
    std::vector<RHI::CullMode>           m_PassCull;
    int                                 m_RenderQueue = 2000;  // из Queue-тега; дефолт Geometry
};

} // namespace Fire2D::Graphics
