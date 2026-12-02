add_library(openpdf_core STATIC
    src/Logger.cpp
    src/Unicode.cpp
)

target_include_directories(openpdf_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)
