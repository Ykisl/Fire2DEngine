#pragma once

// Единая точка подключения OpenGL-символов для GLES3-бэкенда.

#ifdef __EMSCRIPTEN__
    #include <GLES3/gl3.h>
#else
    #include <glad/gles2.h>
#endif
