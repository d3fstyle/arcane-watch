UI refresh flow:

1. Export from EEZ Studio.
2. Replace the whole `ui/` folder.
3. Run `bash refresh_ui.sh`.
4. Compile with PlatformIO: `./pio-env.sh run` (see [README.md](README.md)).

What stays manual and should not be replaced:

- `arcane_watch.ino`
- `ui_bindings.h`
- `ui_actions.cpp`
- `refresh_ui.sh`
- `README_UI_REFRESH.md`

What the script regenerates automatically:

- `ui_generated_core.cpp`
- `ui_font_*_source.cpp`
- `ui_image_*_source.cpp`

Why this exists:

- keeps manual code out of `ui/`
- lets you overwrite `ui/` safely
- adapts generated `lv_obj_remove_flag(...)` calls for C++ builds
- picks up renamed font/image source files automatically
