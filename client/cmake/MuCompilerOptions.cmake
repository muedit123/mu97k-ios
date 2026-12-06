# Sólo existen Debug y Release, como en el .sln.
set(CMAKE_CONFIGURATION_TYPES Debug Release CACHE STRING "" FORCE)

# Conservar los flags inicializados por el toolchain (especialmente -m32).
# El ejecutable Linux sigue en integración; sus presets públicos son platform-only.
if(EMSCRIPTEN)
    # -msse2 + -msimd128: SSE intrinsics translate to WebAssembly SIMD.
    # -fno-strict-aliasing -fwrapv: preserve Ghidra-decompiled float/int type-punning.
    set(MU_COMMON_COMPILE_OPTIONS -fsigned-char -fno-strict-aliasing -fwrapv -msimd128 -msse2 -pthread -Wno-c++11-narrowing)
    return()
endif()
if(NOT MSVC)
    # Ghidra-decompiled C++ extensively type-puns float/int/DWORD (Ff/Fi) and relies on
    # MSVC's 2's-complement wraparound; without -fno-strict-aliasing -fwrapv, Clang -O3
    # on ARM64 miscompiles 3D camera, frustum, bone, and terrain math.
    set(MU_COMMON_COMPILE_OPTIONS -fsigned-char -fno-strict-aliasing -fwrapv)
    if(NOT IOS AND NOT ANDROID AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64|i[3-6]86|x86)$")
        list(APPEND MU_COMMON_COMPILE_OPTIONS -mfpmath=sse -msse2)
    endif()
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        list(APPEND MU_COMMON_COMPILE_OPTIONS $<$<COMPILE_LANGUAGE:CXX>:-Wno-c++11-narrowing>)
    endif()
    return()
endif()

# Se vacían los flags por defecto de CMake (/RTC1, /Ob0, /Ob2, /DNDEBUG, /W1...,
# y -DWIN32/-D_DEBUG de rc.exe) para que sólo queden los que pone cada target,
# igual que en el .vcxproj.
foreach(lang C CXX RC)
    set(CMAKE_${lang}_FLAGS "")
    set(CMAKE_${lang}_FLAGS_DEBUG "")
    set(CMAKE_${lang}_FLAGS_RELEASE "")
endforeach()
foreach(kind EXE STATIC SHARED MODULE)
    set(CMAKE_${kind}_LINKER_FLAGS "")
    set(CMAKE_${kind}_LINKER_FLAGS_DEBUG "")
    set(CMAKE_${kind}_LINKER_FLAGS_RELEASE "")
endforeach()

# Opciones de compilación del cliente mu97k, equivalentes a los defaults
# de v143 que el .vcxproj no pisa (msbuild las pasa explícitas a cl):
#   /EHsc  ExceptionHandling=Sync          /FC  UseFullPaths (afecta a __FILE__)
#   /Gd /Gm- /GS /Zc:forScope /Zc:inline /Zc:wchar_t   defaults de v143
#   /JMC   SupportJustMyCode (Debug)       /Od  Optimization=Disabled (Debug)
#   /O2 /Oi /Gy /GL  MaxSpeed + IntrinsicFunctions + FunctionLevelLinking +
#                    WholeProgramOptimization (Release)
set(MU_COMMON_COMPILE_OPTIONS
    /EHsc
    /FC
    /Gd
    /Gm-
    /GS
    /Zc:forScope
    /Zc:inline
    /Zc:wchar_t
    $<$<CONFIG:Debug>:/JMC>
    $<$<CONFIG:Debug>:/Od>
    $<$<CONFIG:Release>:/O2>
    $<$<CONFIG:Release>:/Oi>
    $<$<CONFIG:Release>:/Gy>
    $<$<CONFIG:Release>:/GL>
)

# Runtime de C++ estático (/MT, /MTd en Debug): el exe no depende del
# redistributable de Visual C++. Las dependencias que se compilan acá (SDL3,
# FreeType, HarfBuzz...) y las de vcpkg (triplets cmake/triplets/*-mu) usan el
# mismo runtime; mezclarlo con /MD no enlaza.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
# Debug -> /ZI (EditAndContinue, default de v143 en Debug); Release -> /Zi.
set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT
    "$<IF:$<CONFIG:Debug>,EditAndContinue,ProgramDatabase>")

