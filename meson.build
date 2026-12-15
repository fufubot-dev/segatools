project('segatools', ['c', 'cpp'], version: '0.1.0', default_options: ['b_vscrt=mt'])

cc = meson.get_compiler('c')
cpp = meson.get_compiler('cpp')
msvcrt_compile_args = []
msvcrt_c_link_args = []
msvcrt_cpp_link_args = []

if cc.has_argument('-mcrtdll=msvcrt')
    msvcrt_compile_args += ['-mcrtdll=msvcrt']
endif

if cc.has_link_argument('-mcrtdll=msvcrt')
    msvcrt_c_link_args += ['-mcrtdll=msvcrt']
endif

if cpp.has_link_argument('-mcrtdll=msvcrt')
    msvcrt_cpp_link_args += ['-mcrtdll=msvcrt']
endif

add_project_arguments(
    '-DCOBJMACROS',
    '-DDIRECTINPUT_VERSION=0x0800',
    '-DWIN32_LEAN_AND_MEAN',
    '-D_WIN32_WINNT=_WIN32_WINNT_WIN7',
    '-DMINGW_HAS_SECURE_API=1',
    language: 'c',
)

add_project_arguments(
    '-DCOBJMACROS',
    '-DDIRECTINPUT_VERSION=0x0800',
    '-DWIN32_LEAN_AND_MEAN',
    '-D_WIN32_WINNT=_WIN32_WINNT_WIN7',
    '-DMINGW_HAS_SECURE_API=1',
    language: 'cpp',
)

# Use get_argument_syntax() instead once Meson 0.49.0 releases
if meson.get_compiler('c').get_id() != 'msvc'
    add_project_arguments(
        '-ffunction-sections',
        '-fdata-sections',
        language: 'c',
    )

    if msvcrt_compile_args.length() > 0
        add_project_arguments(
            msvcrt_compile_args,
            language: 'c',
        )
    endif

    add_project_arguments(
        '-ffunction-sections',
        '-fdata-sections',
        language: 'cpp',
    )

    if msvcrt_compile_args.length() > 0
        add_project_arguments(
            msvcrt_compile_args,
            language: 'cpp',
        )
    endif

    add_project_link_arguments(
        '-Wl,--enable-stdcall-fixup',
        '-Wl,--exclude-all-symbols',
        '-Wl,--gc-sections',
        '-static-libgcc',
        language: 'c',
    )

    if msvcrt_c_link_args.length() > 0
        add_project_link_arguments(
            msvcrt_c_link_args,
            language: 'c',
        )
    endif

    add_project_link_arguments(
        '-Wl,--enable-stdcall-fixup',
        '-Wl,--exclude-all-symbols',
        '-Wl,--gc-sections',
        '-static-libgcc',
        '-static-libstdc++',
        language: 'cpp',
    )

    if msvcrt_cpp_link_args.length() > 0
        add_project_link_arguments(
            msvcrt_cpp_link_args,
            language: 'cpp',
        )
    endif
endif

fs = import('fs')
segatools_version_string = fs.read('VERSION.txt').strip()
segatools_version_escaped = segatools_version_string.replace('\\', '\\\\').replace('"', '\\"')
segatools_version_config = configuration_data()
segatools_version_config.set('SEGATOOLS_VERSION_STRING', segatools_version_escaped)
shlwapi_lib = cc.find_library('shlwapi')
dinput8_lib = cc.find_library('dinput8')
dxguid_lib = cc.find_library('dxguid')
xinput_lib = cc.find_library('xinput')
imagehlp_lib = cc.find_library('imagehlp')
imm32_lib = cc.find_library('imm32')
version_lib = cc.find_library('version')

# Detect architecture for MSYS2 dependencies
if host_machine.cpu_family() == 'x86_64'
    msys2_arch = 'mingw64'
else
    msys2_arch = 'mingw32'
endif

msys2_inc_dir = 'msys2_deps/opt/' + msys2_arch + '/include'
msys2_lib_dir = meson.source_root() + '/msys2_deps/opt/' + msys2_arch + '/lib'
has_msys2_deps = fs.is_dir(msys2_inc_dir)

if has_msys2_deps
    inc = include_directories('.', msys2_inc_dir)
else
    inc = include_directories('.')
endif

capnhook = subproject('capnhook')

# Use system/pkg-config libimobiledevice when available, or bundled msys2_deps in private builds.
imobiledevice_dep = dependency('libimobiledevice-1.0', required: false)
has_imobiledevice = imobiledevice_dep.found() or has_msys2_deps

ws2_32_lib = cc.find_library('ws2_32')
crypt32_lib = cc.find_library('crypt32')
iphlpapi_lib = cc.find_library('iphlpapi')
winpthread_static_lib = cpp.find_library('winpthread', static : true)

subdir('amex')
subdir('iccard')
subdir('board')
subdir('hooklib')
subdir('jvs')
subdir('platform')
subdir('util')

subdir('overlay')
subdir('gfxhook')
subdir('unityhook')

subdir('aimeio')
subdir('chuniio')
subdir('cmio')
subdir('divaio')
subdir('idzio')
subdir('mu3io')
subdir('mai2io')

subdir('chunihook')
subdir('chusanhook')
subdir('cmhook')
subdir('divahook')
subdir('idzhook')
subdir('minihook')
subdir('mu3hook')
subdir('mai2hook')
