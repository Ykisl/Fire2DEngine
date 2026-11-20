#include "Fire2D/Scene/GameObject.h"

#include "Fire2D/Core/Log.h"

#if defined(__GNUC__)
#include <cxxabi.h>
#include <cstdlib>
#endif

namespace Fire2D {

namespace {

// Имя типа для сообщений: "Rigidbody2D", а не "N6Fire2D11Rigidbody2DE" (GCC)
// или "class Fire2D::Rigidbody2D" (MSVC). Пространство имён движка срезается.
std::string TypeName(const std::type_info& type) {
    std::string name = type.name();
#if defined(__GNUC__)
    int status = 0;
    if (char* demangled = abi::__cxa_demangle(name.c_str(), nullptr, nullptr, &status)) {
        if (status == 0) name = demangled;
        std::free(demangled);
    }
#endif
    for (const char* prefix : { "class ", "struct " })
        if (name.rfind(prefix, 0) == 0) name.erase(0, std::char_traits<char>::length(prefix));
    if (name.rfind("Fire2D::", 0) == 0) name.erase(0, 8);
    return name;
}

} // namespace

void GameObject::ReportDisallowedComponent(const std::type_info& added, const std::type_info& unique,
                                           const Component& existing) const {
    const std::string addedName    = TypeName(added);
    const std::string uniqueName   = TypeName(unique);
    const std::string existingName = TypeName(typeid(existing));
    std::string msg = "AddComponent<" + addedName + ">: '" + name + "' already has " + existingName + " - ";
    msg += addedName == uniqueName && existingName == uniqueName
         ? std::string("one per object")
         : uniqueName + " and its subclasses are one per object";
    msg += " (DisallowMultipleComponent); nothing added";
    FIRE2D_ERROR(msg);
}

} // namespace Fire2D
