add_library(openpdf_application STATIC
    src/DocumentService.cpp
)

target_include_directories(openpdf_application
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(openpdf_application
    PUBLIC
        openpdf_core
        openpdf_domain
        openpdf_engine_abstractions
        openpdf_infrastructure
        openpdf_workspace
)
