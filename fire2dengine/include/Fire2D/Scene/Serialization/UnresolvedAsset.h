#pragma once

#include <memory>
#include <string>
#include <string_view>
#include <typeinfo>

namespace Fire2D::IO::Serialization {

// Readers opt in per asset type. Ordinary scene readers still reject missing assets.
struct UnresolvedAssetPolicy {
    virtual ~UnresolvedAssetPolicy() = default;
    virtual bool PreserveUnresolvedAsset(const std::type_info& type, std::string_view key) const = 0;
};

// A null shared_ptr can own a control block. Store the key there so renderers
// see no resource, copies retain the reference and reset() really clears it.
// No dummy assets are registered in the manager or shared across projects.
class UnresolvedAsset {
    struct Key {
        std::string uri;
        void operator()(std::nullptr_t) const noexcept {}
    };
public:
    template<class T>
    static std::shared_ptr<T> Retain(const std::string& uri) {
        return std::shared_ptr<T>(nullptr, Key{uri});
    }

    template<class T>
    static std::string_view Uri(const std::shared_ptr<T>& value) {
        if (!value)
            if (const auto* key=std::get_deleter<Key>(value)) return key->uri;
        return {};
    }

    template<class T>
    static bool Empty(const std::shared_ptr<T>& value) {
        return !value && Uri(value).empty();
    }
};

} // namespace Fire2D::IO::Serialization
