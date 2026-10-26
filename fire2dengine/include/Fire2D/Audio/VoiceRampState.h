#pragma once

namespace Fire2D {

// Состояние сглаживания пространственного гейна. ПРИВАТНОЕ для audio-thread'а:
// читает/пишет только AudioEngine::OnData. Хранит текущие (отрампленные) гейны
// 2D- и 3D-долей, чтобы интерполировать к целевым по ходу блока и убрать
// zipper/щелчки при резком изменении пана/затухания между блоками.
//
// primed = false -> первый блок voice'а: прыгнуть на target без рампы (иначе
// каждый звук фейдил бы из нуля). Дальше primed = true -> рампим cur -> target.
struct VoiceRampState {
    float g2L = 0.0f;   // 2D левый
    float g2R = 0.0f;   // 2D правый
    float g3L = 0.0f;   // 3D левый
    float g3R = 0.0f;   // 3D правый
    bool  primed = false;
};

} // namespace Fire2D
