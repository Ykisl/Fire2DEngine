#pragma once

#include "Fire2D/Audio/FFTWindow.h"
#include "Fire2D/Fire2DExport.h"

#include <complex>
#include <span>

namespace Fire2D::Audio {

// Анализ того, что сейчас звучит (итоговый микс после громкости мастера) -
// визуализаторы, свет и вывески в такт музыке (Unity AudioListener.GetOutputData
// / GetSpectrumData).
//
//   float spectrum[512];
//   Audio::GetSpectrumData(spectrum, 0, FFTWindow::BlackmanHarris);
//   float bass = spectrum[1] + spectrum[2] + spectrum[3];   // полоса k - k * rate / 1024 Гц
//
// Без движка звука / пока ничего не играло - нули.

// Последние samples.size() отсчётов канала (0 - левый, 1 - правый, -1 -
// среднее), старые - в начале. Не больше 8192.
FIRE2D_EXPORT void GetOutputData(std::span<float> samples, int channel);

// Спектр последних 2 * spectrum.size() отсчётов: spectrum.size() полос от 0 до
// частоты Найквиста (полоса k ~ k * SampleRate / (2 * size) Гц), амплитуды с
// поправкой на окно - чистая синусоида полной громкости даёт ~1 в своей полосе.
// spectrum.size() - степень двойки 64..4096 (иначе - нули).
FIRE2D_EXPORT void GetSpectrumData(std::span<float> spectrum, int channel, FFTWindow window);

// Быстрое преобразование Фурье на месте (radix-2, размер - степень двойки).
// inverse - обратное (без деления на N).
FIRE2D_EXPORT void Fft(std::span<std::complex<float>> data, bool inverse = false);

// Вес окна для отсчёта i из n.
FIRE2D_EXPORT float WindowWeight(FFTWindow window, int i, int n);

} // namespace Fire2D::Audio
