#include "ActionRegistry.h"

#include "Fire2D/Input/Input.h"
#include "Fire2D/Input/InputActionMap.h"
#include "Fire2D/Input/InputRebind.h"

#include <algorithm>
#include <vector>

namespace Fire2D::Input {

namespace {

std::vector<InputActionMap*>& Maps()    { static std::vector<InputActionMap*> s; return s; }
std::vector<InputRebind*>&    Rebinds() { static std::vector<InputRebind*> s;    return s; }
bool g_Captured = false;

template <class T>
void Remove(std::vector<T*>& v, T* item) {
    v.erase(std::remove(v.begin(), v.end(), item), v.end());
}

} // namespace

void RegisterActionMap(InputActionMap* map)   { Maps().push_back(map); }
void UnregisterActionMap(InputActionMap* map) { Remove(Maps(), map); }
void RegisterRebind(InputRebind* rebind)      { Rebinds().push_back(rebind); }
void UnregisterRebind(InputRebind* rebind)    { Remove(Rebinds(), rebind); }

bool IsInputCapturedByRebind() { return g_Captured; }

namespace detail {

void UpdateActions(float dt) {
    // Переназначения: колбэк может удалить своё переназначение (или другое) -
    // по копии списка, с проверкой, что объект ещё зарегистрирован.
    g_Captured = false;
    const std::vector<InputRebind*> rebinds = Rebinds();
    for (InputRebind* r : rebinds) {
        if (std::find(Rebinds().begin(), Rebinds().end(), r) == Rebinds().end()) continue;
        const bool waiting = r->IsWaiting();
        if (waiting) g_Captured = true;
        r->Update();
    }

    const std::vector<InputActionMap*> maps = Maps();
    for (InputActionMap* m : maps) m->Update(dt);
}

} // namespace detail

} // namespace Fire2D::Input
