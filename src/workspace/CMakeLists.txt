add_library(openpdf_workspace STATIC
    src/LibraryService.cpp
    include/openpdf/workspace/LibraryService.hpp
)

target_include_directories(openpdf_workspace
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(openpdf_workspace
    PUBLIC
        openpdf_core
        openpdf_domain
        openpdf_engine_abstractions
        openpdf_infrastructure
        Qt6::Core
        Qt6::Gui
        Qt6::Concurrent
)
