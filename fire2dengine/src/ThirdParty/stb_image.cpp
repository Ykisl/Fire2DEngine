// Единственный cpp, в котором «разворачивается» реализация stb_image.
// Все прочие .cpp просто #include <stb_image.h>.

#define STB_IMAGE_IMPLEMENTATION
#define STBI_FAILURE_USERMSG // развёрнутые сообщения об ошибках

#include <stb_image.h>
