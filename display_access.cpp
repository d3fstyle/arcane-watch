#include "display_access.h"

#include "pin_config.h"

extern Arduino_CO5300 *gfx;

extern "C" Arduino_CO5300 *arcane_get_display() {
    return gfx;
}
