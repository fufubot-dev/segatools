aimeio_lib = static_library(
    'aimeio',
    name_prefix : '',
    include_directories: inc,
    implicit_include_directories : false,
    c_pch : '../precompiled.h',
    dependencies : [
        ws2_32_lib,
    ],
    link_with : [
        util_lib,
    ],
    sources : [
        'aimeio.c',
    ],
)

aimeio_dll = shared_library(
    'aimeio',
    name_prefix : '',
    include_directories: inc,
    implicit_include_directories : false,
    vs_module_defs : 'aimeio.def',
    c_pch : '../precompiled.h',
    dependencies : [
        ws2_32_lib,
    ],
    link_with : [
        util_lib,
    ],
    sources : [
        'aimeio.c',
    ],
)

aime2x_dll = shared_library(
    'aime2x',
    name_prefix : '',
    include_directories: inc,
    implicit_include_directories : false,
    vs_module_defs : 'aime2x.def',
    c_pch : '../precompiled.h',
    link_with : [
        util_lib,
    ],
    sources : [
        'aime2x.c',
    ],
)

aimeio_mux_dll = shared_library(
    'aimeio-mux',
    name_prefix : '',
    include_directories: inc,
    implicit_include_directories : false,
    vs_module_defs : 'aimeio.def',
    c_pch : '../precompiled.h',
    link_with : [
        util_lib,
    ],
    sources : [
        'aimeio-mux.c',
    ],
)
