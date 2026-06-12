#include "ui/ui.h"
#include "ui_bindings.h"

#ifdef __cplusplus
static inline void ui_remove_flag_cpp_compat(lv_obj_t *obj, int flags) {
    lv_obj_remove_flag(obj, (lv_obj_flag_t)flags);
}

#define lv_obj_remove_flag(obj, flags) ui_remove_flag_cpp_compat((obj), (flags))
#endif

extern "C" {
// Neutralise animated screen transition so loadScreen() is instant
#define lv_scr_load_anim(screen, anim, time, delay, auto_del) lv_scr_load(screen)
#include "ui/ui.c"
#undef lv_scr_load_anim
#include "ui/screens.c"
#include "ui/styles.c"
#include "ui/images.c"
}

#ifdef __cplusplus
#undef lv_obj_remove_flag
#endif
