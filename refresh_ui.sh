#!/usr/bin/env bash

set -euo pipefail

project_dir="$(cd "$(dirname "$0")" && pwd)"
ui_dir="$project_dir/ui"

if [[ ! -d "$ui_dir" ]]; then
    printf 'UI directory not found: %s\n' "$ui_dir" >&2
    exit 1
fi

cat > "$project_dir/ui_generated_core.cpp" <<'EOF'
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
EOF

rm -f "$project_dir"/ui_font_*_source.cpp
rm -f "$project_dir"/ui_image_*_source.cpp

for font_file in "$ui_dir"/ui_font_*.c; do
    [[ -e "$font_file" ]] || continue
    base_name="$(basename "$font_file" .c)"
    cat > "$project_dir/${base_name}_source.cpp" <<EOF
#ifndef LV_LVGL_H_INCLUDE_SIMPLE
#define LV_LVGL_H_INCLUDE_SIMPLE
#endif

#include "ui/fonts.h"

extern "C" {
#include "ui/${base_name}.c"
}
EOF
done

for image_file in "$ui_dir"/ui_image_*.c; do
    [[ -e "$image_file" ]] || continue
    base_name="$(basename "$image_file" .c)"
    cat > "$project_dir/${base_name}_source.cpp" <<EOF
#ifndef LV_LVGL_H_INCLUDE_SIMPLE
#define LV_LVGL_H_INCLUDE_SIMPLE
#endif

#include "ui/images.h"

extern "C" {
#include "ui/${base_name}.c"
}
EOF
done

printf 'UI wrappers refreshed from %s\n' "$ui_dir"
