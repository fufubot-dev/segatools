chusanhook_link_args = []

if cc.get_id() != 'msvc'
    chusanhook_link_args += ['-static']
endif

shared_library(
    'chusanhook',
    name_prefix : '',
    include_directories : inc,
    implicit_include_directories : false,
    vs_module_defs : 'chusanhook.def',
    c_pch : '../precompiled.h',
    link_args : chusanhook_link_args,
    dependencies : [
        capnhook.get_variable('hook_dep'),
        capnhook.get_variable('hooklib_dep'),
        winpthread_static_lib,
    ],
    link_with : [
        board_lib,
        chuniio_lib,
        gfxhook_lib,
        hooklib_lib,
        platform_lib,
        util_lib,
    ],
    sources : [
        'chuni-dll.c',
        'chuni-dll.h',
        'chusan-patch.cpp',
        'chusan-patch.h',
        'chusan-play-stats.cpp',
        'chusan-play-stats.h',
        'chusan-panel.cpp',
        'chusan-panel.h',
        'chusan-dllmain.c',
        'config.c',
        'config.h',
        'slider.c',
        'slider.h',
        'jvsio.c',
        'jvsio.h',
        'led15093.c',
        'led15093.h',
        'led15093-cmd.c',
        'led15093-cmd.h',
        'led15093-frame.c',
        'led15093-frame.h',
        'led15093-struct.h',
        'window-customize.c',
        'window-customize.h',
    ],
)

shared_library(
    'chusanamhook',
    name_prefix : '',
    include_directories : inc,
    implicit_include_directories : false,
    vs_module_defs : 'chusanamhook.def',
    c_pch : '../precompiled.h',
    link_args : chusanhook_link_args,
    dependencies : [
        capnhook.get_variable('hook_dep'),
        capnhook.get_variable('hooklib_dep'),
    ],
    link_with : [
        aimeio_lib,
        board_lib,
        gfxhook_lib,
        hooklib_lib,
        platform_lib,
        util_lib,
    ],
    sources : [
        'am-dllmain.c',
        'config.c',
        'config.h',
        'io4.c',
        'io4.h',
        'window-customize.c',
        'window-customize.h',
    ],
)
