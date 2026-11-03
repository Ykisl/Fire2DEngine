/* Реализация QOA (Quite OK Audio) - https://qoaformat.org, Dominic Szablewski, MIT.
   Единственная точка QOA_IMPLEMENTATION на всю сборку (Fire2DSoundCodec). Файловые
   qoa_read/qoa_write не нужны - движок и тул работают с памятью. */

#define QOA_IMPLEMENTATION
#define QOA_NO_STDIO
#include "qoa.h"
