overlay_inc = include_directories(
    '.',
    '../external/imgui',
    '../external/imgui/backends',
)

overlay_lib = static_library(
    'overlay',
    include_directories : [inc, overlay_inc],
    implicit_include_directories : false,
    dependencies : [
        capnhook.get_variable('hook_dep'),
        imm32_lib,
    ],
    link_with : [
        util_lib,
    ],
    sources : [
        'config.c',
        'config.h',
        'inject_log.cpp',
        'inject_log.h',
        'overlay.cpp',
        'overlay.h',
        '../external/imgui/imgui.cpp',
        '../external/imgui/imgui_draw.cpp',
        '../external/imgui/imgui_tables.cpp',
        '../external/imgui/imgui_widgets.cpp',
        '../external/imgui/backends/imgui_impl_dx9.cpp',
        '../external/imgui/backends/imgui_impl_dx9.h',
    ],
)
