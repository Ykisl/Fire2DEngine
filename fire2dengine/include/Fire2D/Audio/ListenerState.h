#pragma once

#include "Fire2D/Math/Vec3.h"

namespace Fire2D {

// Снимок "ушей" в мире. AudioListener (game-thread) пушит его в AudioEngine;
// спатилайзер читает в OnData (audio-thread). POD - копируется целиком под
// double-buffer swap (lock-free handoff, без мьютекса в Render).
//
// Все вектора единичные. MVP-пан использует position + right; up/velocity
// заложены под Phase-2 (HRTF / доплер), чтобы структура не менялась.
//
// valid = false -> нет активного listener'а: спатилайзер схлопывает 3D-долю
// в центр без затухания (звук слышен, но не позиционирован).
struct ListenerState {
    Math::Vec3 position{ 0.0f, 0.0f, 0.0f };
    Math::Vec3 right   { 1.0f, 0.0f, 0.0f };   // ось "право" (+X), для пана
    Math::Vec3 forward { 0.0f, 0.0f, -1.0f };  // куда смотрит
    Math::Vec3 up      { 0.0f, 1.0f, 0.0f };   // Phase-2 HRTF
    Math::Vec3 velocity{ 0.0f, 0.0f, 0.0f };   // world units/sec, Phase-2 доплер
    bool       valid = false;

    static ListenerState Identity() { return ListenerState{}; }
};

} // namespace Fire2D
