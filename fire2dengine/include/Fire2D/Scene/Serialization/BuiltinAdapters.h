#pragma once

#include "WeakRefAdapter.h"
#include "Fire2D/Graphics/Color.h"
#include "Fire2D/Graphics/RenderLayerMask.h"
#include "Fire2D/Math/Vec3.h"
#include "Fire2D/Math/Rect.h"
#include "Fire2D/UI/Navigation.h"

namespace Fire2D::IO::Serialization {

template <>
struct FieldAdapter<Fire2D::RenderLayerMask> {
    static bool Write(FieldId id, const Fire2D::RenderLayerMask& mask, Writer& writer) {
        // An omitted mask means all layers in existing camera documents.
        return mask.value == Fire2D::RenderLayerMask::Everything().value || writer.Write(id, mask.value);
    }
    static ReadStatus Read(FieldId id, Fire2D::RenderLayerMask& mask, Reader& reader) {
        return reader.Read(id, mask.value);
    }
};

template <>
struct FieldAdapter<Fire2D::Math::Vec3> {
    static bool Write(FieldId id, const Fire2D::Math::Vec3& v, Writer& writer) {
        return writer.BeginObject(id) && writer.Write(FieldIdOf("x"), v.x) &&
               writer.Write(FieldIdOf("y"), v.y) && writer.Write(FieldIdOf("z"), v.z) &&
               writer.EndObject();
    }
    static ReadStatus Read(FieldId id, Fire2D::Math::Vec3& v, Reader& reader) {
        const auto begin = reader.BeginObject(id);
        if (begin != ReadStatus::Ok) return begin;
        if (reader.Read(FieldIdOf("x"), v.x) != ReadStatus::Ok ||
            reader.Read(FieldIdOf("y"), v.y) != ReadStatus::Ok ||
            reader.Read(FieldIdOf("z"), v.z) != ReadStatus::Ok) return ReadStatus::Error;
        return reader.EndObject() ? ReadStatus::Ok : ReadStatus::Error;
    }
};

template <>
struct FieldAdapter<Fire2D::Color> {
    static bool Write(FieldId id, const Fire2D::Color& value, Writer& writer) {
        return writer.BeginObject(id) &&
               writer.Write(FieldIdOf("r"), value.r) && writer.Write(FieldIdOf("g"), value.g) &&
               writer.Write(FieldIdOf("b"), value.b) && writer.Write(FieldIdOf("a"), value.a) &&
               writer.EndObject();
    }

    static ReadStatus Read(FieldId id, Fire2D::Color& value, Reader& reader) {
        const ReadStatus begin = reader.BeginObject(id);
        if (begin != ReadStatus::Ok) return begin;
        if (reader.Read(FieldIdOf("r"), value.r) != ReadStatus::Ok ||
            reader.Read(FieldIdOf("g"), value.g) != ReadStatus::Ok ||
            reader.Read(FieldIdOf("b"), value.b) != ReadStatus::Ok ||
            reader.Read(FieldIdOf("a"), value.a) != ReadStatus::Ok) return ReadStatus::Error;
        return reader.EndObject() ? ReadStatus::Ok : ReadStatus::Error;
    }
};

template <>
struct FieldAdapter<Fire2D::Math::Vec2> {
    static bool Write(FieldId id, const Math::Vec2& value, Writer& writer) {
        return writer.BeginObject(id) && writer.Write(FieldIdOf("x"), value.x) &&
               writer.Write(FieldIdOf("y"), value.y) && writer.EndObject();
    }

    static ReadStatus Read(FieldId id, Math::Vec2& value, Reader& reader) {
        const ReadStatus begin = reader.BeginObject(id);
        if (begin != ReadStatus::Ok) return begin;
        if (reader.Read(FieldIdOf("x"), value.x) != ReadStatus::Ok ||
            reader.Read(FieldIdOf("y"), value.y) != ReadStatus::Ok) return ReadStatus::Error;
        return reader.EndObject() ? ReadStatus::Ok : ReadStatus::Error;
    }
};

template <>
struct FieldAdapter<Fire2D::Math::Vec4> {
    static bool Write(FieldId id, const Math::Vec4& value, Writer& writer) {
        return writer.BeginObject(id) && writer.Write(FieldIdOf("x"), value.x) &&
               writer.Write(FieldIdOf("y"), value.y) && writer.Write(FieldIdOf("z"), value.z) &&
               writer.Write(FieldIdOf("w"), value.w) && writer.EndObject();
    }

    static ReadStatus Read(FieldId id, Math::Vec4& value, Reader& reader) {
        const ReadStatus begin = reader.BeginObject(id);
        if (begin != ReadStatus::Ok) return begin;
        if (reader.Read(FieldIdOf("x"), value.x) != ReadStatus::Ok ||
            reader.Read(FieldIdOf("y"), value.y) != ReadStatus::Ok ||
            reader.Read(FieldIdOf("z"), value.z) != ReadStatus::Ok ||
            reader.Read(FieldIdOf("w"), value.w) != ReadStatus::Ok) return ReadStatus::Error;
        return reader.EndObject() ? ReadStatus::Ok : ReadStatus::Error;
    }
};

template <>
struct FieldAdapter<Fire2D::Math::Rect> {
    static bool Write(FieldId id, const Math::Rect& value, Writer& writer) {
        return writer.BeginObject(id) && writer.Write(FieldIdOf("x"), value.x) &&
               writer.Write(FieldIdOf("y"), value.y) && writer.Write(FieldIdOf("width"), value.width) &&
               writer.Write(FieldIdOf("height"), value.height) && writer.EndObject();
    }

    static ReadStatus Read(FieldId id, Math::Rect& value, Reader& reader) {
        const ReadStatus begin = reader.BeginObject(id);
        if (begin != ReadStatus::Ok) return begin;
        if (reader.Read(FieldIdOf("x"), value.x) != ReadStatus::Ok ||
            reader.Read(FieldIdOf("y"), value.y) != ReadStatus::Ok ||
            reader.Read(FieldIdOf("width"), value.width) != ReadStatus::Ok ||
            reader.Read(FieldIdOf("height"), value.height) != ReadStatus::Ok) return ReadStatus::Error;
        return reader.EndObject() ? ReadStatus::Ok : ReadStatus::Error;
    }
};

template <>
struct FieldAdapter<Fire2D::UI::Navigation> {
    static bool Write(FieldId id, const Fire2D::UI::Navigation& value, Writer& writer) {
        if (!writer.BeginObject(id)) return false;
        Error error;
        if (!TypeRegistry::Instance().Write(TypeIdOf("fire2d.navigation"), &value, writer, error)) return false;
        return writer.EndObject();
    }

    static ReadStatus Read(FieldId id, Fire2D::UI::Navigation& value, Reader& reader) {
        const ReadStatus begin = reader.BeginObject(id);
        if (begin != ReadStatus::Ok) return begin;
        Error error;
        if (!TypeRegistry::Instance().Read(TypeIdOf("fire2d.navigation"), &value, reader, error))
            return ReadStatus::Error;
        return reader.EndObject() ? ReadStatus::Ok : ReadStatus::Error;
    }
};

} // namespace Fire2D::IO::Serialization
