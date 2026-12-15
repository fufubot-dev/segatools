chuniio_brokenithm_c_args = []
chuniio_brokenithm_link_args = []
chuniio_brokenithm_deps = []
chuniio_brokenithm_extra_sources = []

if has_msys2_deps
    chuniio_brokenithm_c_args = ['-DHAVE_IMOBILEDEVICE']
    chuniio_brokenithm_link_args = [
        msys2_lib_dir + '/libimobiledevice-1.0.dll.a',
        msys2_lib_dir + '/libimobiledevice-glue-1.0.dll.a',
        msys2_lib_dir + '/libusbmuxd-2.0.dll.a',
        msys2_lib_dir + '/libplist-2.0.dll.a',
        msys2_lib_dir + '/libssl.dll.a',
        msys2_lib_dir + '/libcrypto.dll.a'
    ]
elif imobiledevice_dep.found()
    chuniio_brokenithm_c_args = ['-DHAVE_IMOBILEDEVICE']
    chuniio_brokenithm_deps = [imobiledevice_dep]
endif

chuniio_lib = static_library(
    'chuniio',
    name_prefix : '',
    include_directories : inc,
    implicit_include_directories : false,
    c_pch : '../precompiled.h',
    sources : [
        'chuniio.c',
        'chuniio.h',
        'config.c',
        'config.h',
        'leddata.h',
        'ledoutput.c',
        'ledoutput.h',
        'pipeimpl.c',
        'pipeimpl.h',
        'serialimpl.c',
        'serialimpl.h',
    ],
)

shared_library(
    'chuniio',
    name_prefix : '',
    vs_module_defs : 'chuniio.def',
    link_with : [
        chuniio_lib,
        util_lib,
    ],
)

shared_library(
    'brokenithm',
    name_prefix : '',
    vs_module_defs : 'chuniio.def',
    include_directories : inc,
    implicit_include_directories : false,
    c_pch : '../precompiled.h',
    dependencies : [ws2_32_lib, crypt32_lib, iphlpapi_lib] + chuniio_brokenithm_deps,
    c_args : chuniio_brokenithm_c_args,
    link_args: chuniio_brokenithm_link_args,
    sources : [
        'brokenithm.c',
        'chuniio.h',
        'config.c',
        'config.h',
    ] + chuniio_brokenithm_extra_sources,
    link_with : [
        util_lib,
    ],
)

shared_library(
    'nativepassthrough',
    name_prefix : '',
    vs_module_defs : 'nativepassthrough.def',
    include_directories : inc,
    implicit_include_directories : false,
    c_pch : '../precompiled.h',
    dependencies : [
        capnhook.get_variable('hook_dep'),
        cc.find_library('setupapi'),
    ],
    sources : [
        'nativepassthrough.c',
        'chuniio.h',
    ],
    link_with : [
        board_lib,
        util_lib,
    ],
)


shared_library(
    'chuniio-mux',
    name_prefix : '',
    vs_module_defs : 'chuniio.def',
    include_directories : inc,
    implicit_include_directories : false,
    dependencies : [
        capnhook.get_variable('hook_dep'),
        capnhook.get_variable('hooklib_dep'),
    ],
    sources : [
        'chuniio-mux.c',
        'chuniio.h',
    ],
    link_with : [
        util_lib,
    ],
)
