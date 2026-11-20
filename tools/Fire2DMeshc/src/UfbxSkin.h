#pragma once

// Скелет и шейпкеи из сцены ufbx (FBX).
//
// Кости - поддеревья арматур, на которые ссылаются кластеры скинов включённых
// мешей: от кости-кластера вверх до узла прямо под корнем сцены, затем всё
// поддерево, кроме узлов-мешей. Так в скелет попадают и кости без весов
// (концевые, промежуточные, сам узел арматуры) - их ждёт ретаргетинг анимации.

#include "ImportScene.h"

#include "ufbx.h"

#include <string>
#include <unordered_map>
#include <vector>

namespace Fire2D::Meshc {

class UfbxSkeleton {
public:
    // Кости включённых мешей -> out.bones. false - скинов нет (статическая
    // модель, out не тронут).
    bool Build(const std::vector<const ufbx_node*>& meshNodes, float scale, bool verbose,
               ImportScene& out);

    bool Empty() const { return m_Bones.empty(); }
    int  BoneOf(const ufbx_node* node) const;   // -1 - не кость

    // Веса вершины меша (vertex - индекс в mesh->vertices[]). Меш без скина
    // под костью привязывается к ближайшей кости-предку целиком.
    void VertexWeights(const ufbx_node* meshNode, uint32_t vertex, ImportVertex& v) const;

private:
    int RigidBoneOf(const ufbx_node* meshNode) const;

    std::unordered_map<const ufbx_node*, int> m_Bones;
};

// Шейпкеи меша в пространство модели. pointBase - сквозной номер первой точки
// меша; одноимённые каналы сливаются (byName: имя -> индекс в out.blendShapes).
// Смещения короче 0.01 мм (шум экспорта) отбрасываются.
void ImportUfbxBlendShapes(const ufbx_node* meshNode, uint32_t pointBase,
                           const ImportOptions& opts, ImportScene& out,
                           std::unordered_map<std::string, int>& byName);

} // namespace Fire2D::Meshc
