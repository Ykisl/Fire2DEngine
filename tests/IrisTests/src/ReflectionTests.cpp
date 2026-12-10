#include "TestHarness.h"

#include <Fire2D/IO/Serialization.h>
#include <Fire2D/IO/Serialization/Iris.h>

#include <cstdint>
#include <string>
#include <vector>

namespace Serialization = Fire2D::IO::Serialization;
namespace Iris = Fire2D::IO::Serialization::Iris;
using Serialization::ReadStatus;

namespace ReflectionGame {

enum class Mode : uint16_t { Slow = 1, Fast = 2 };

class Entity {
    FIRE2D_SERIALIZABLE(Entity, "tests.entity")
public:
    int32_t id = 5;
    FIRE2D_SERIALIZE_FIELD(id)
};

class Player : public Entity {
    FIRE2D_SERIALIZABLE_BASE(Player, Entity, "tests.player")
public:
    float speed = 1.5f;
    FIRE2D_SERIALIZE_FIELD(speed)
    std::string name = "hero";
    FIRE2D_SERIALIZE_FIELD(name)
    std::vector<int32_t> scores{ 1, 2 };
    FIRE2D_SERIALIZE_FIELD(scores)
    Mode mode = Mode::Slow;
    FIRE2D_SERIALIZE_ENUM_FIELD(mode, Slow, Fast)

    bool Hidden() const { return m_Hidden; }
    void SetHidden(bool value) { m_Hidden = value; }

private:
    bool m_Hidden = false;
    FIRE2D_SERIALIZE_FIELD(m_Hidden)
};

class CollisionA {
    FIRE2D_SERIALIZABLE(CollisionA, "tests.collision")
};

class CollisionB {
    FIRE2D_SERIALIZABLE(CollisionB, "tests.collision")
};

class BadFields {
    FIRE2D_SERIALIZABLE(BadFields, "tests.bad_fields")
public:
    int first = 0;
    FIRE2D_SERIALIZE_FIELD_ID(first, 42)
    int second = 0;
    FIRE2D_SERIALIZE_FIELD_ID(second, 42)
};

struct Other {
    virtual ~Other() = default;
    int padding = 0;
};

class MultipleInheritance : public Other, public Entity {
    FIRE2D_SERIALIZABLE_BASE(MultipleInheritance, Entity, "tests.multiple_inheritance")
};

struct LateType {
    int32_t value = 0;
};

} // namespace ReflectionGame

namespace {

using ReflectionGame::Player;

std::vector<uint8_t> WritePlayer(const Player& player, bool& ok) {
    Iris::Writer iris;
    Serialization::Writer& writer = iris;
    ok = writer.BeginObject();
    Serialization::Error error;
    ok = ok && Serialization::TypeRegistry::Instance().Write(Player::Fire2DTypeId(), &player, writer, error);
    ok = ok && writer.EndObject() && writer.Finish();
    CHECK_MSG(error.message.empty(), error.message.c_str());
    return iris.TakeData();
}

void TestRegistration() {
    Test::Suite s("Reflection/Registration");
    auto& registry = Serialization::TypeRegistry::Instance();
    CHECK(ReflectionGame::Entity::Fire2DTypeRegistered);
    CHECK(ReflectionGame::Player::Fire2DTypeRegistered);
    CHECK(ReflectionGame::CollisionA::Fire2DTypeRegistered);
    CHECK(!ReflectionGame::CollisionB::Fire2DTypeRegistered);
    CHECK(ReflectionGame::BadFields::Fire2DTypeRegistered);
    CHECK(ReflectionGame::BadFields::Fire2DFieldRegistered_first);
    CHECK(!ReflectionGame::BadFields::Fire2DFieldRegistered_second);
    CHECK(!registry.LastError().empty());

    const auto* player = registry.Find(Player::Fire2DTypeId());
    CHECK(player != nullptr);
    CHECK(player && player->baseId == ReflectionGame::Entity::Fire2DTypeId());
    CHECK(player && player->fields.size() == 5);
    CHECK(player && player->fields[0].id < player->fields[1].id);

    const Serialization::FieldInfo* speedField = nullptr;
    if (player) {
        for (const auto& field : player->fields)
            if (field.name == "speed") speedField = &field;
    }
    CHECK(speedField && speedField->valueType == &typeid(float));
    Player accessible;
    CHECK(speedField && speedField->get && speedField->getMutable);
    if (speedField && speedField->get && speedField->getMutable) {
        CHECK(speedField->get(&accessible) == &accessible.speed);
        *static_cast<float*>(speedField->getMutable(&accessible)) = 7.25f;
        CHECK(accessible.speed == 7.25f);
    }

    const Serialization::FieldInfo* modeField = nullptr;
    if (player) {
        for (const auto& field : player->fields)
            if (field.name == "mode") modeField = &field;
    }
    CHECK(modeField && modeField->enumInfo.has_value());
    CHECK(modeField && modeField->enumInfo && modeField->enumInfo->values.size() == 2);
    if (modeField && modeField->enumInfo && modeField->enumInfo->values.size() == 2) {
        CHECK(modeField->enumInfo->values[0].name == "Slow");
        CHECK(modeField->enumInfo->values[0].value == 1);
        CHECK(modeField->enumInfo->values[1].name == "Fast");
        CHECK(modeField->enumInfo->values[1].value == 2);
        CHECK(modeField->enumInfo->get(&accessible.mode) == 1);
        modeField->enumInfo->set(&accessible.mode, 2);
        CHECK(accessible.mode == ReflectionGame::Mode::Fast);
    }

    const Iris::FieldId lateId = Iris::TypeIdOf("tests.late_type");
    CHECK(registry.RegisterField(lateId, "value", &ReflectionGame::LateType::value));
    CHECK(registry.RegisterType<ReflectionGame::LateType>(lateId, "tests.late_type"));
    const auto* late = registry.Find(lateId);
    CHECK(late && late->fields.size() == 1);
}

void TestRoundTrip() {
    Test::Suite s("Reflection/RoundTrip");
    Player input;
    input.id = 42;
    input.speed = 8.0f;
    input.name = "Игрок";
    input.scores = { 3, 1, 4, 1, 5 };
    input.mode = ReflectionGame::Mode::Fast;
    input.SetHidden(true);

    bool ok = false;
    const auto data = WritePlayer(input, ok);
    CHECK(ok && !data.empty());
    CHECK(data == WritePlayer(input, ok));

    Iris::Reader iris(data);
    Serialization::Reader& reader = iris;
    CHECK(reader.BeginObject());
    Player output;
    Serialization::Error error;
    CHECK(Serialization::TypeRegistry::Instance().Read(Player::Fire2DTypeId(), &output, reader, error));
    CHECK(reader.EndObject());
    CHECK(reader.Finish());
    CHECK(error.message.empty());
    CHECK(output.id == 42);
    CHECK(output.speed == 8.0f);
    CHECK(output.name == "Игрок");
    CHECK(output.scores == std::vector<int32_t>({ 3, 1, 4, 1, 5 }));
    CHECK(output.mode == ReflectionGame::Mode::Fast);
    CHECK(output.Hidden());
}

void TestDefaultsAndUnknownFields() {
    Test::Suite s("Reflection/Defaults");
    Iris::Writer writer;
    CHECK(writer.BeginObject());
    CHECK(writer.Write(Iris::FieldIdOf("id"), 9));
    CHECK(writer.Write(Iris::FieldIdOf("futureField"), "preserved by a future scene layer"));
    CHECK(writer.EndObject());
    const auto data = writer.TakeData();

    Iris::Reader reader(data);
    CHECK(reader.BeginObject());
    Player output;
    Serialization::Error error;
    CHECK(Serialization::TypeRegistry::Instance().Read(Player::Fire2DTypeId(), &output, reader, error));
    CHECK(output.id == 9);
    CHECK(output.speed == 1.5f);
    CHECK(output.name == "hero");
    CHECK(output.scores == std::vector<int32_t>({ 1, 2 }));
    CHECK(output.mode == ReflectionGame::Mode::Slow);
    CHECK(!output.Hidden());
    CHECK(reader.EndObject());
    CHECK(reader.Finish());
}

void TestBaseCastAndErrors() {
    Test::Suite s("Reflection/BaseCast");
    ReflectionGame::MultipleInheritance input;
    input.id = 77;
    Iris::Writer writer;
    CHECK(writer.BeginObject());
    Serialization::Error error;
    CHECK(Serialization::TypeRegistry::Instance().Write(
        ReflectionGame::MultipleInheritance::Fire2DTypeId(), &input, writer, error));
    CHECK(writer.EndObject());
    const auto data = writer.TakeData();

    Iris::Reader reader(data);
    CHECK(reader.BeginObject());
    ReflectionGame::MultipleInheritance output;
    CHECK(Serialization::TypeRegistry::Instance().Read(
        ReflectionGame::MultipleInheritance::Fire2DTypeId(), &output, reader, error));
    CHECK(output.id == 77);
    CHECK(reader.EndObject());
    CHECK(reader.Finish());

    const std::vector<uint8_t> empty;
    Iris::Reader emptyReader(empty);
    CHECK(!Serialization::TypeRegistry::Instance().Read(0, &output, emptyReader, error));
    CHECK(!error.message.empty());
}

} // namespace

void RunReflectionTests() {
    TestRegistration();
    TestRoundTrip();
    TestDefaultsAndUnknownFields();
    TestBaseCastAndErrors();
}
