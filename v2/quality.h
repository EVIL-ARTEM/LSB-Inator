#pragma once
#include "raster.h"

namespace inator {
// Визуальная обработка отдельной копии. Эту функцию не вызывают при извлечении данных.
Raster improve(Raster image, unsigned factor = 1);
}
