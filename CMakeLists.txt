cmake_minimum_required(VERSION 3.28)

project(Vellum
    VERSION 0.1.0
    DESCRIPTION "Vellum - Professional PDF Reader and Document Workspace"
    LANGUAGES CXX
)

if(APPLE)
    enable_language(OBJCXX)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

option(OPENPDF_BUILD_TESTS "Build Vellum test suite" ON)

# Strict compiler warnings
if(MSVC)
    add_compile_options(/W4 /WX- /permissive- /utf-8)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

find_package(Qt6 REQUIRED COMPONENTS
    Core
    Gui
    Widgets
    Svg
    Sql
    Concurrent
    Network
    Test
)

include(cmake/FetchPdfium.cmake)
include(cmake/DeployRuntime.cmake)

# Internal modular monolith libraries
add_subdirectory(src/core)
add_subdirectory(src/domain)
add_subdirectory(src/engine)
add_subdirectory(src/rendering)
add_subdirectory(src/infrastructure)
add_subdirectory(src/platform)
add_subdirectory(src/workspace)
add_subdirectory(src/application)
add_subdirectory(ui)
add_subdirectory(app)

if(OPENPDF_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
