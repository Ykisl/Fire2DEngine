// Единственный cpp, в котором «разворачивается» реализация stb_image_write
// (парный к stb_image.cpp). Все прочие TU только forward-декларируют нужные
// функции (см. Fire2D/IO/Image/PngEncode.h).

#define STB_IMAGE_WRITE_IMPLEMENTATION

#include <stb_image_write.h>
