#include "Fire2D/Scene/RendererManager.h"

// RendererManager пока не имеет логики помимо Compact()/Active() (унаследовано
// из ComponentList). Тики нет - Scene::Render сам читает Active() для
// sort/partition. Файл-stub нужен, чтобы быть в FIRE2D_SOURCES и форсить
// генерацию vtable (если когда-нибудь добавим виртуалы).

namespace Fire2D {

} // namespace Fire2D
