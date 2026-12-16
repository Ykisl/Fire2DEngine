#include "Fire2D/Scene/Serialization/SceneSerializer.h"

#include "Fire2D/IO/Serialization/Reader.h"
#include "Fire2D/IO/Serialization/TypeRegistry.h"
#include "Fire2D/IO/Serialization/Writer.h"
#include "Fire2D/Scene/Behaviour.h"
#include "Fire2D/Scene/Serialization/ReferenceContext.h"
#include "Fire2D/Scene/Serialization/SceneTypeRegistry.h"

#include <algorithm>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace Fire2D {
namespace {

using IO::Serialization::Error;
using IO::Serialization::FieldId;
using IO::Serialization::FieldIdOf;
using IO::Serialization::ObjectId;
using IO::Serialization::Reader;
using IO::Serialization::ReadStatus;
using IO::Serialization::TypeId;
using IO::Serialization::TypeIdOf;
using IO::Serialization::TypeRegistry;
using IO::Serialization::Writer;

constexpr FieldId kFormat     = FieldIdOf("format");
constexpr FieldId kVersion    = FieldIdOf("version");
constexpr FieldId kRenderSettings = FieldIdOf("renderSettings");
constexpr TypeId kSettingsType = TypeIdOf("fire2d.render_settings");
constexpr FieldId kObjects    = FieldIdOf("objects");
constexpr FieldId kId         = FieldIdOf("id");
constexpr FieldId kType       = FieldIdOf("type");
constexpr FieldId kName       = FieldIdOf("name");
constexpr FieldId kParent     = FieldIdOf("parent");
constexpr FieldId kActive     = FieldIdOf("active");
constexpr FieldId kTransform  = FieldIdOf("transform");
constexpr FieldId kPosition   = FieldIdOf("localPosition");
constexpr FieldId kRotation   = FieldIdOf("localRotation");
constexpr FieldId kScale      = FieldIdOf("localScale");
constexpr FieldId kComponents = FieldIdOf("components");
constexpr FieldId kEnabled    = FieldIdOf("enabled");
constexpr FieldId kData       = FieldIdOf("data");
constexpr FieldId kX          = FieldIdOf("x");
constexpr FieldId kY          = FieldIdOf("y");
constexpr FieldId kZ          = FieldIdOf("z");
constexpr FieldId kW          = FieldIdOf("w");
constexpr uint32_t kSceneVersion = 1;
constexpr char kSceneFormat[] = "fire2d.scene";

bool Fail(Error& error, std::string message, std::size_t offset = 0) {
    error.offset = offset;
    error.message = std::move(message);
    return false;
}

bool Check(bool condition, Error& error, std::string message) {
    return condition || Fail(error, std::move(message));
}

template <class T>
bool ReadRequired(Reader& reader, FieldId id, T& value, Error& error) {
    const ReadStatus status = reader.Read(id, value);
    if (status == ReadStatus::Ok) return true;
    if (status == ReadStatus::Missing) return Fail(error, "required field is missing");
    return Fail(error, reader.LastError().message.empty() ? "failed to read field" : reader.LastError().message,
                reader.LastError().offset);
}

bool ReadRequiredRef(Reader& reader, FieldId id, ObjectId& value, Error& error) {
    const ReadStatus status = reader.ReadObjectRef(id, value);
    if (status == ReadStatus::Ok) return true;
    if (status == ReadStatus::Missing) return Fail(error, "required object reference is missing");
    return Fail(error, reader.LastError().message, reader.LastError().offset);
}

void EnsureBuiltins() {
    RegisterBuiltinSceneTypes();
}

bool WriteVec3(Writer& writer, FieldId id, const Math::Vec3& value, Error& error) {
    if (!Check(writer.BeginObject(id), error, "failed to begin Vec3")) return false;
    if (!Check(writer.Write(kX, value.x) && writer.Write(kY, value.y) && writer.Write(kZ, value.z),
               error, "failed to write Vec3")) return false;
    return Check(writer.EndObject(), error, "failed to end Vec3");
}

bool WriteQuat(Writer& writer, FieldId id, const Math::Quat& value, Error& error) {
    if (!Check(writer.BeginObject(id), error, "failed to begin Quat")) return false;
    if (!Check(writer.Write(kX, value.x) && writer.Write(kY, value.y) &&
               writer.Write(kZ, value.z) && writer.Write(kW, value.w), error, "failed to write Quat")) return false;
    return Check(writer.EndObject(), error, "failed to end Quat");
}

bool ReadVec3(Reader& reader, FieldId id, Math::Vec3& value, Error& error) {
    const ReadStatus begin = reader.BeginObject(id);
    if (begin == ReadStatus::Missing) return true;
    if (begin == ReadStatus::Error) return Fail(error, "invalid Vec3");
    if (!ReadRequired(reader, kX, value.x, error) || !ReadRequired(reader, kY, value.y, error) ||
        !ReadRequired(reader, kZ, value.z, error)) return false;
    return Check(reader.EndObject(), error, "failed to end Vec3");
}

bool ReadQuat(Reader& reader, FieldId id, Math::Quat& value, Error& error) {
    const ReadStatus begin = reader.BeginObject(id);
    if (begin == ReadStatus::Missing) return true;
    if (begin == ReadStatus::Error) return Fail(error, "invalid Quat");
    if (!ReadRequired(reader, kX, value.x, error) || !ReadRequired(reader, kY, value.y, error) ||
        !ReadRequired(reader, kZ, value.z, error) || !ReadRequired(reader, kW, value.w, error)) return false;
    return Check(reader.EndObject(), error, "failed to end Quat");
}

bool WriteTransform(Writer& writer, const GameObject& object, Error& error) {
    if (!Check(writer.BeginObject(kTransform), error, "failed to begin transform")) return false;
    if (!WriteVec3(writer, kPosition, object.transform.localPosition, error) ||
        !WriteQuat(writer, kRotation, object.transform.localRotation, error) ||
        !WriteVec3(writer, kScale, object.transform.localScale, error)) return false;
    return Check(writer.EndObject(), error, "failed to end transform");
}

bool ReadTransform(Reader& reader, GameObject& object, Error& error) {
    const ReadStatus begin = reader.BeginObject(kTransform);
    if (begin == ReadStatus::Missing) return true;
    if (begin == ReadStatus::Error) return Fail(error, "invalid transform");
    if (!ReadVec3(reader, kPosition, object.transform.localPosition, error) ||
        !ReadQuat(reader, kRotation, object.transform.localRotation, error) ||
        !ReadVec3(reader, kScale, object.transform.localScale, error)) return false;
    return Check(reader.EndObject(), error, "failed to end transform");
}

bool WriteReflectedData(Writer& writer, TypeId type, const void* object, Error& error) {
    if (!Check(writer.BeginObject(kData), error, "failed to begin reflected data")) return false;
    if (!TypeRegistry::Instance().Write(type, object, writer, error)) return false;
    return Check(writer.EndObject(), error, "failed to end reflected data");
}

bool ReadReflectedData(Reader& reader, TypeId type, void* object, Error& error) {
    const ReadStatus begin = reader.BeginObject(kData);
    if (begin == ReadStatus::Missing) return true;
    if (begin == ReadStatus::Error) return Fail(error, "invalid reflected data");
    if (!TypeRegistry::Instance().Read(type, object, reader, error)) return false;
    return Check(reader.EndObject(), error, "failed to end reflected data");
}

bool WriteComponents(Writer& writer, GameObject& object, SceneWriteContext& context, Error& error) {
    if (!Check(writer.BeginArray(kComponents), error, "failed to begin components")) return false;
    bool ok = true;
    object.ForEachComponent([&](Component& component) {
        if (!ok) return;
        const SceneTypeInfo* type = SceneTypeRegistry::Instance().Find(typeid(component));
        if (!type || type->kind != SceneTypeKind::Component) {
            ok = Fail(error, "component type is not registered");
            return;
        }
        context.ownerType = type->id;
        const ObjectId componentId = context.ids.at(&component);
        if (!Check(writer.BeginObject(), error, "failed to begin component") ||
            !Check(writer.Write(kId, componentId) && writer.Write(kType, type->id),
                   error, "failed to write component identity")) {
            ok = false;
            return;
        }
        if (const auto* enabled = dynamic_cast<const IEnabled*>(&component)) {
            if (!Check(writer.Write(kEnabled, enabled->IsEnabled()), error, "failed to write enabled state")) {
                ok = false;
                return;
            }
        }
        if (!WriteReflectedData(writer, type->id, &component, error)) {
            ok = false;
            return;
        }
        ok = Check(writer.EndObject(), error, "failed to end component");
    });
    if (!ok) return false;
    return Check(writer.EndArray(), error, "failed to end components");
}

bool AssignObjectIds(GameObject& object, ObjectId& nextId, SceneWriteContext& context) {
    context.ids.emplace(&object, nextId++);
    object.ForEachComponent([&](Component& component) {
        context.ids.emplace(&component, nextId++);
    });
    for (GameObject* child : object.GetChildren())
        if (child && child->IsAlive()) AssignObjectIds(*child, nextId, context);
    return true;
}

bool WriteObject(Writer& writer, GameObject& object, ObjectId parentId, SceneWriteContext& context, Error& error) {
    const SceneTypeInfo* type = SceneTypeRegistry::Instance().Find(typeid(object));
    if (!type || type->kind != SceneTypeKind::GameObject)
        return Fail(error, "GameObject type is not registered");
    context.owner = &object;
    context.ownerType = type->id;
    const ObjectId objectId = context.ids.at(&object);
    if (!Check(writer.BeginObject(), error, "failed to begin GameObject") ||
        !Check(writer.Write(kId, objectId) && writer.Write(kType, type->id) &&
               writer.Write(kName, object.name), error, "failed to write GameObject identity") ||
        !Check(writer.WriteObjectRef(kParent, parentId) && writer.Write(kActive, object.IsActiveSelf()),
               error, "failed to write GameObject state") ||
        !WriteTransform(writer, object, error) ||
        !WriteReflectedData(writer, type->id, &object, error) ||
        !WriteComponents(writer, object, context, error)) return false;
    if (!Check(writer.EndObject(), error, "failed to end GameObject")) return false;
    for (GameObject* child : object.GetChildren()) {
        if (child && child->IsAlive() && !WriteObject(writer, *child, objectId, context, error)) return false;
    }
    return true;
}

struct LoadedObject {
    GameObject* object = nullptr;
    ObjectId id = 0;
    ObjectId parentId = 0;
    bool active = true;
};

bool ReadComponents(Reader& reader, GameObject& object, std::vector<Component*>& loaded,
                    std::unordered_set<ObjectId>& usedIds, SceneReadContext& context, Error& error) {
    const ReadStatus begin = reader.BeginArray(kComponents);
    if (begin == ReadStatus::Missing) return true;
    if (begin == ReadStatus::Error) return Fail(error, "invalid components array");
    const uint32_t count = reader.ArraySize();
    for (uint32_t i = 0; i < count; ++i) {
        if (!Check(reader.BeginObject(), error, "invalid component record")) return false;
        ObjectId id = 0;
        TypeId typeId = 0;
        if (!ReadRequired(reader, kId, id, error) || !ReadRequired(reader, kType, typeId, error)) return false;
        if (!Check(id != 0 && usedIds.insert(id).second, error, "duplicate or zero object/component id")) return false;
        const SceneTypeInfo* type = SceneTypeRegistry::Instance().Find(typeId);
        if (!type || type->kind != SceneTypeKind::Component)
            return Fail(error, "component type is not registered");
        Component* component = type->createComponent(object);
        if (!Check(component != nullptr, error, "component factory rejected the object")) return false;
        context.targets[id] = { nullptr, component };

        bool enabled = true;
        const ReadStatus enabledStatus = reader.Read(kEnabled, enabled);
        if (enabledStatus == ReadStatus::Error) return Fail(error, "invalid enabled state");
        if (auto* state = dynamic_cast<IEnabled*>(component)) state->SetEnabledDeferred(enabled);
        if (!ReadReflectedData(reader, typeId, component, error)) return false;
        if (!Check(reader.EndObject(), error, "failed to end component")) return false;
        loaded.push_back(component);
    }
    return Check(reader.EndArray(), error, "failed to end components");
}

bool ValidateParents(const std::vector<LoadedObject>& objects,
                     const std::unordered_map<ObjectId, std::size_t>& byId, Error& error) {
    for (const auto& object : objects) {
        if (object.parentId != 0 && byId.find(object.parentId) == byId.end())
            return Fail(error, "parent id does not exist");
        std::unordered_set<ObjectId> path;
        ObjectId current = object.parentId;
        while (current != 0) {
            if (!path.insert(current).second) return Fail(error, "cycle in the GameObject hierarchy");
            current = objects[byId.at(current)].parentId;
        }
    }
    return true;
}

} // namespace

bool SceneSerializer::Write(Scene& scene, Writer& writer, Error& error) {
    error = {};
    EnsureBuiltins();
    scene.FlushPending();
    SceneWriteContext context;
    ObjectId nextId = 1;
    for (GameObject* root : scene.GetRootGameObjects())
        if (root && root->IsAlive()) AssignObjectIds(*root, nextId, context);
    writer.SetUserData(&context);
    if (!Check(writer.BeginObject(), error, "failed to begin scene") ||
        !Check(writer.Write(kFormat, kSceneFormat) && writer.Write(kVersion, kSceneVersion),
               error, "failed to write scene header")) return false;
    // Keep an untouched legacy scene byte-identical across a load/save.
    if (scene.renderSettings != RenderSettings{}) {
        if (!Check(writer.BeginObject(kRenderSettings), error, "failed to begin render settings") ||
            !TypeRegistry::Instance().Write(kSettingsType, &scene.renderSettings, writer, error) ||
            !Check(writer.EndObject(), error, "failed to end render settings")) return false;
    }
    if (!Check(writer.BeginArray(kObjects), error, "failed to begin scene objects")) return false;
    for (GameObject* root : scene.GetRootGameObjects()) {
        if (root && root->IsAlive() && !WriteObject(writer, *root, 0, context, error)) return false;
    }
    return Check(writer.EndArray(), error, "failed to end scene objects") &&
           Check(writer.EndObject(), error, "failed to end scene") &&
           Check(writer.Finish(), error, "failed to finish scene");
}

std::unique_ptr<Scene> SceneSerializer::Read(Reader& reader, Error& error) {
    error = {};
    EnsureBuiltins();
    SceneReadContext context;
    reader.SetUserData(&context);
    if (!Check(reader.BeginObject(), error, "invalid scene document")) return nullptr;
    std::string format;
    uint32_t version = 0;
    if (!ReadRequired(reader, kFormat, format, error) || !ReadRequired(reader, kVersion, version, error)) return nullptr;
    if (!Check(format == kSceneFormat, error, "document is not a Fire2D scene") ||
        !Check(version == kSceneVersion, error, "unsupported scene version")) return nullptr;

    auto scene = std::make_unique<Scene>();
    // Older scenes omit the block and inherit the engine defaults.
    const auto settings = reader.BeginObject(kRenderSettings);
    if (!Check(settings != ReadStatus::Error, error, "invalid render settings")) return nullptr;
    if (settings == ReadStatus::Ok &&
        (!TypeRegistry::Instance().Read(kSettingsType, &scene->renderSettings, reader, error) ||
         !Check(reader.EndObject(), error, "invalid render settings"))) return nullptr;
    std::vector<LoadedObject> objects;
    std::unordered_map<ObjectId, std::size_t> byId;
    std::unordered_set<ObjectId> usedIds;
    std::vector<Component*> loadedComponents;

    const ReadStatus begin = reader.BeginArray(kObjects);
    if (!Check(begin == ReadStatus::Ok, error, "scene has no objects array")) return nullptr;
    const uint32_t count = reader.ArraySize();
    for (uint32_t i = 0; i < count; ++i) {
        if (!Check(reader.BeginObject(), error, "invalid GameObject record")) return nullptr;
        LoadedObject loaded;
        TypeId typeId = 0;
        if (!ReadRequired(reader, kId, loaded.id, error) || !ReadRequired(reader, kType, typeId, error)) return nullptr;
        if (!Check(loaded.id != 0 && usedIds.insert(loaded.id).second, error, "duplicate or zero GameObject id")) return nullptr;
        const SceneTypeInfo* type = SceneTypeRegistry::Instance().Find(typeId);
        if (!type || type->kind != SceneTypeKind::GameObject) {
            Fail(error, "GameObject type is not registered");
            return nullptr;
        }
        loaded.object = type->createGameObject(*scene);
        if (!Check(loaded.object != nullptr, error, "GameObject factory failed")) return nullptr;
        context.targets[loaded.id] = { loaded.object, nullptr };
        if (!ReadRequired(reader, kName, loaded.object->name, error) ||
            !ReadRequiredRef(reader, kParent, loaded.parentId, error)) return nullptr;
        if (!ReadRequired(reader, kActive, loaded.active, error) ||
            !ReadTransform(reader, *loaded.object, error) ||
            !ReadReflectedData(reader, typeId, loaded.object, error) ||
            !ReadComponents(reader, *loaded.object, loadedComponents, usedIds, context, error)) return nullptr;
        if (!Check(reader.EndObject(), error, "failed to end GameObject")) return nullptr;
        byId.emplace(loaded.id, objects.size());
        objects.push_back(loaded);
    }
    if (!Check(reader.EndArray(), error, "failed to end scene objects") ||
        !Check(reader.EndObject(), error, "failed to end scene") ||
        !Check(reader.Finish(), error, reader.LastError().message.empty() ? "invalid scene trailer" : reader.LastError().message) ||
        !ValidateParents(objects, byId, error)) return nullptr;
    for (auto& resolve : context.pending)
        if (!resolve(context, error)) return nullptr;

    for (auto& loaded : objects) {
        GameObject* parent = loaded.parentId == 0 ? nullptr : objects[byId.at(loaded.parentId)].object;
        loaded.object->m_Parent = parent;
        if (parent) parent->m_Children.push_back(loaded.object);
        loaded.object->m_ActiveSelf = loaded.active;
    }
    for (auto& loaded : objects) loaded.object->OnInit();
    for (Component* component : loadedComponents) component->OnAttach();
    return scene;
}

} // namespace Fire2D
