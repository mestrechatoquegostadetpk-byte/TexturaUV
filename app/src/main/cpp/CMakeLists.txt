cmake_minimum_required(VERSION 3.22.1)
project(texturauv LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Núcleo independente de plataforma (testável no computador) + render GLES + JNI.
add_library(texturauv SHARED
    core/mesh.cpp
    core/obj_loader.cpp
    core/bvh.cpp
    core/camera.cpp
    core/uv_bleed.cpp
    core/png_writer.cpp
    core/mesh_asset.cpp
    render/gl_util.cpp
    render/paint_engine.cpp
    jni_bridge.cpp)

target_compile_options(texturauv PRIVATE -Wall -Wextra -Wno-unused-parameter -fvisibility=hidden)

# Páginas de 16 KB (exigência do Android 15+ para novos apps na Play Store).
target_link_options(texturauv PRIVATE -Wl,-z,max-page-size=16384)

# GLESv3 contém as funções do ES 3.0; "z" (zlib) e "log" são bibliotecas do sistema do NDK.
target_link_libraries(texturauv PRIVATE GLESv3 log z)
