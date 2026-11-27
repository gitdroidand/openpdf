add_library(openpdf_rendering STATIC
    src/PageLayoutEngine.cpp
    src/RenderCache.cpp
    src/RenderScheduler.cpp
)

target_include_directories(openpdf_rendering
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(openpdf_rendering
    PUBLIC
        openpdf_core
        openpdf_engine_abstractions
)
