#include "TestHarness.h"

#include <Fire2D/IO/Serialization/Iris.h>

#include <algorithm>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

namespace Iris = Fire2D::IO::Serialization::Iris;
using Iris::ReadStatus;

namespace {

constexpr Iris::FieldId kBool      = Iris::FieldIdOf("bool");
constexpr Iris::FieldId kInt       = Iris::FieldIdOf("int");
constexpr Iris::FieldId kUInt      = Iris::FieldIdOf("uint");
constexpr Iris::FieldId kFloat     = Iris::FieldIdOf("float");
constexpr Iris::FieldId kString    = Iris::FieldIdOf("string");
constexpr Iris::FieldId kBytes     = Iris::FieldIdOf("bytes");
constexpr Iris::FieldId kNull      = Iris::FieldIdOf("null");
constexpr Iris::FieldId kObjectRef = Iris::FieldIdOf("objectRef");
constexpr Iris::FieldId kAssetRef  = Iris::FieldIdOf("assetRef");
constexpr Iris::FieldId kEnum      = Iris::FieldIdOf("enum");
constexpr Iris::FieldId kMissing   = Iris::FieldIdOf("missing");
constexpr Iris::FieldId kTransform = Iris::FieldIdOf("transform");
constexpr Iris::FieldId kItems     = Iris::FieldIdOf("items");
constexpr Iris::FieldId kMatrix    = Iris::FieldIdOf("matrix");
constexpr Iris::FieldId kObjects   = Iris::FieldIdOf("objects");
constexpr Iris::FieldId kX         = Iris::FieldIdOf("x");
constexpr Iris::FieldId kY         = Iris::FieldIdOf("y");
constexpr Iris::FieldId kId        = Iris::FieldIdOf("id");

enum class SmallEnum : int8_t { Negative = -2, Positive = 7 };

std::vector<uint8_t> MakeScalars() {
    Iris::Writer w;
    CHECK(w.BeginObject());
    CHECK(w.Write(kBool, true));
    CHECK(w.Write(kInt, std::numeric_limits<int64_t>::min()));
    CHECK(w.Write(kUInt, std::numeric_limits<uint64_t>::max()));
    CHECK(w.Write(kFloat, 1.25));
    CHECK(w.Write(kString, "привет"));
    CHECK(w.Write(kBytes, std::vector<uint8_t>{ 0, 1, 2, 255 }));
    CHECK(w.WriteNull(kNull));
    CHECK(w.WriteObjectRef(kObjectRef, 42));
    CHECK(w.WriteAssetRef(kAssetRef, "fres://Textures/Hero"));
    CHECK(w.Write(kEnum, SmallEnum::Positive));
    CHECK(w.EndObject());
    return w.TakeData();
}

std::vector<uint8_t> MakeNested() {
    Iris::Writer w;
    CHECK(w.BeginObject());
    CHECK(w.BeginObject(kTransform));
    CHECK(w.Write(kX, 1.5f));
    CHECK(w.Write(kY, -2.0f));
    CHECK(w.EndObject());

    CHECK(w.BeginArray(kItems));
    CHECK(w.Write("sword"));
    CHECK(w.Write("shield"));
    CHECK(w.EndArray());

    CHECK(w.BeginArray(kMatrix));
    CHECK(w.BeginArray());
    CHECK(w.Write(1));
    CHECK(w.Write(2));
    CHECK(w.EndArray());
    CHECK(w.BeginArray());
    CHECK(w.Write(3));
    CHECK(w.Write(4));
    CHECK(w.EndArray());
    CHECK(w.EndArray());

    CHECK(w.BeginArray(kObjects));
    CHECK(w.BeginObject());
    CHECK(w.Write(kId, 7));
    CHECK(w.EndObject());
    CHECK(w.BeginObject());
    CHECK(w.Write(kId, 9));
    CHECK(w.EndObject());
    CHECK(w.EndArray());
    CHECK(w.EndObject());
    return w.TakeData();
}

void PatchU32(std::vector<uint8_t>& data, std::size_t offset, uint32_t value) {
    for (int i = 0; i < 4; ++i) data[offset + i] = static_cast<uint8_t>(value >> (i * 8));
}

void TestRoundTrip() {
    Test::Suite s("Iris/RoundTrip");
    const auto data = MakeScalars();
    CHECK(!data.empty());
    CHECK(data.size() > 32);

    Iris::Reader r(data);
    CHECK(r.BeginObject());
    std::string asset;
    CHECK(r.ReadAssetRef(kAssetRef, asset) == ReadStatus::Ok);
    CHECK(asset == "fres://Textures/Hero");

    int64_t i = 0;
    uint64_t u = 0;
    double f = 0;
    bool b = false;
    std::string text;
    std::vector<uint8_t> bytes;
    Iris::ObjectId object = 0;
    SmallEnum e = SmallEnum::Negative;
    CHECK(r.Read(kInt, i) == ReadStatus::Ok && i == std::numeric_limits<int64_t>::min());
    CHECK(r.Read(kUInt, u) == ReadStatus::Ok && u == std::numeric_limits<uint64_t>::max());
    CHECK(r.Read(kFloat, f) == ReadStatus::Ok && f == 1.25);
    CHECK(r.Read(kBool, b) == ReadStatus::Ok && b);
    CHECK(r.Read(kString, text) == ReadStatus::Ok && text == "привет");
    CHECK(r.Read(kBytes, bytes) == ReadStatus::Ok);
    CHECK(bytes == std::vector<uint8_t>({ 0, 1, 2, 255 }));
    CHECK(r.ReadNull(kNull) == ReadStatus::Ok);
    CHECK(r.ReadObjectRef(kObjectRef, object) == ReadStatus::Ok && object == 42);
    CHECK(r.Read(kEnum, e) == ReadStatus::Ok && e == SmallEnum::Positive);

    int missing = 77;
    Iris::FieldView missingView;
    CHECK(r.Find(kMissing, missingView) == ReadStatus::Missing);
    CHECK(r.Read(kMissing, missing) == ReadStatus::Missing);
    CHECK(missing == 77);

    Iris::FieldView raw;
    CHECK(r.Find(kString, raw) == ReadStatus::Ok);
    CHECK(raw.type == Iris::WireType::String);
    CHECK(raw.data.size() == text.size());
    CHECK(r.EndObject());
    CHECK(r.Finish());

    Iris::Writer emptyWriter;
    CHECK(emptyWriter.BeginObject());
    CHECK(emptyWriter.Write(Iris::FieldIdOf("emptyText"), std::string_view{}));
    CHECK(emptyWriter.Write(Iris::FieldIdOf("emptyBytes"), std::span<const uint8_t>{}));
    CHECK(emptyWriter.EndObject());
    const auto emptyData = emptyWriter.TakeData();
    Iris::Reader emptyReader(emptyData);
    CHECK(emptyReader.BeginObject());
    std::string emptyText = "unchanged";
    std::vector<uint8_t> emptyBytes{ 1 };
    CHECK(emptyReader.Read(Iris::FieldIdOf("emptyText"), emptyText) == ReadStatus::Ok);
    CHECK(emptyReader.Read(Iris::FieldIdOf("emptyBytes"), emptyBytes) == ReadStatus::Ok);
    CHECK(emptyText.empty());
    CHECK(emptyBytes.empty());
    CHECK(emptyReader.EndObject());
    CHECK(emptyReader.Finish());
}

void TestNested() {
    Test::Suite s("Iris/Nested");
    const auto data = MakeNested();
    CHECK(!data.empty());

    Iris::Reader r(data);
    CHECK(r.BeginObject());
    CHECK(r.BeginObject(kTransform) == ReadStatus::Ok);
    float x = 0, y = 0;
    CHECK(r.Read(kX, x) == ReadStatus::Ok && x == 1.5f);
    CHECK(r.Read(kY, y) == ReadStatus::Ok && y == -2.0f);
    CHECK(r.EndObject());

    CHECK(r.BeginArray(kItems) == ReadStatus::Ok);
    CHECK(r.ArraySize() == 2);
    std::string item;
    CHECK(r.ReadNext(item) == ReadStatus::Ok && item == "sword");
    CHECK(r.ReadNext(item) == ReadStatus::Ok && item == "shield");
    CHECK(r.EndArray());

    CHECK(r.BeginArray(kMatrix) == ReadStatus::Ok);
    CHECK(r.ArraySize() == 2);
    int expected = 1;
    for (int row = 0; row < 2; ++row) {
        CHECK(r.BeginArray());
        CHECK(r.ArraySize() == 2);
        for (int col = 0; col < 2; ++col) {
            int value = 0;
            CHECK(r.ReadNext(value) == ReadStatus::Ok && value == expected++);
        }
        CHECK(r.EndArray());
    }
    CHECK(r.EndArray());

    CHECK(r.BeginArray(kObjects) == ReadStatus::Ok);
    CHECK(r.BeginObject());
    int id = 0;
    CHECK(r.Read(kId, id) == ReadStatus::Ok && id == 7);
    CHECK(r.EndObject());
    CHECK(r.BeginObject());
    CHECK(r.Read(kId, id) == ReadStatus::Ok && id == 9);
    CHECK(r.EndObject());
    CHECK(r.EndArray());
    CHECK(r.EndObject());
    CHECK(r.Finish());
}

void TestRootArrayAndDeterminism() {
    Test::Suite s("Iris/RootArray");
    Iris::Writer w;
    CHECK(w.BeginArray());
    CHECK(w.Write(int32_t(10)));
    CHECK(w.Write(int32_t(20)));
    CHECK(w.WriteNull());
    CHECK(w.WriteObjectRef(99));
    CHECK(w.EndArray());
    const auto data = w.TakeData();
    CHECK(!data.empty());

    Iris::Reader r(data);
    CHECK(r.BeginArray());
    CHECK(r.ArraySize() == 4);
    int32_t value = 0;
    Iris::ObjectId object = 0;
    CHECK(r.ReadNext(value) == ReadStatus::Ok && value == 10);
    CHECK(r.ReadNext(value) == ReadStatus::Ok && value == 20);
    CHECK(r.ReadNextNull() == ReadStatus::Ok);
    CHECK(r.ReadNextObjectRef(object) == ReadStatus::Ok && object == 99);
    CHECK(r.EndArray());
    CHECK(r.Finish());
    CHECK(MakeScalars() == MakeScalars());
    CHECK(Iris::FieldIdOf("speed") == Iris::HashId("speed"));
    CHECK(Iris::FieldIdOf("speed") != Iris::FieldIdOf("maxHp"));
}

void TestErrors() {
    Test::Suite s("Iris/Errors");
    {
        Iris::Writer w;
        CHECK(!w.Write(kInt, 1));
        CHECK(w.TakeData().empty());
    }
    {
        Iris::Writer w;
        CHECK(w.BeginObject());
        CHECK(!w.Finish());
        CHECK(w.TakeData().empty());
    }
    {
        Iris::Reader r(std::span<const uint8_t>{});
        CHECK(!r.Valid());
        CHECK(!r.Finish());
    }
    {
        auto data = MakeScalars();
        data[0] = 'X';
        Iris::Reader r(data);
        CHECK(!r.Valid());
    }
    {
        auto data = MakeScalars();
        ++data[4];
        Iris::Reader r(data);
        CHECK(!r.Valid());
    }
    {
        auto data = MakeScalars();
        data.pop_back();
        Iris::Reader r(data);
        CHECK(!r.BeginObject());
    }
    {
        auto data = MakeScalars();
        Iris::Reader r(data);
        CHECK(r.BeginObject());
        std::string text;
        CHECK(r.Read(kInt, text) == ReadStatus::Error);
    }
    {
        auto data = MakeScalars();
        Iris::Reader r(data);
        CHECK(r.BeginObject());
        int8_t small = 0;
        CHECK(r.Read(kInt, small) == ReadStatus::Error);
    }
    {
        Iris::Writer w;
        CHECK(w.BeginObject());
        CHECK(w.Write(kFloat, std::numeric_limits<double>::max()));
        CHECK(w.EndObject());
        const auto data = w.TakeData();
        Iris::Reader r(data);
        CHECK(r.BeginObject());
        float value = 0;
        CHECK(r.Read(kFloat, value) == ReadStatus::Error);
    }
    {
        Iris::Writer w;
        CHECK(w.BeginObject());
        CHECK(w.Write(kInt, 1));
        CHECK(w.Write(kInt, 2));
        CHECK(w.EndObject());
        const auto data = w.TakeData();
        Iris::Reader r(data);
        CHECK(r.BeginObject());
        int value = 0;
        CHECK(r.Read(kInt, value) == ReadStatus::Error);
    }
    {
        auto data = MakeScalars();
        PatchU32(data, 22, 100);
        Iris::Reader r(data);
        CHECK(r.BeginObject());
        int64_t value = 0;
        CHECK(r.Read(kInt, value) == ReadStatus::Error);
    }
    {
        auto data = MakeScalars();
        data.push_back(0);
        Iris::Reader r(data);
        CHECK(r.BeginObject());
        CHECK(r.EndObject());
        CHECK(!r.Finish());
    }
    {
        auto data = MakeScalars();
        Iris::Reader r(data);
        CHECK(r.BeginObject());
        CHECK(!r.Finish());
    }
}

} // namespace

void RunIrisTests() {
    TestRoundTrip();
    TestNested();
    TestRootArrayAndDeterminism();
    TestErrors();
}
