// Реализации stb в одной единице трансляции тула. rect_pack - первым:
// stb_truetype при наличии STBRP_VERSION использует его вместо встроенного.
#define STB_RECT_PACK_IMPLEMENTATION
#include "stb_rect_pack.h"
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
