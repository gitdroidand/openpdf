add_library(openpdf_domain INTERFACE)

target_include_directories(openpdf_domain
    INTERFACE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(openpdf_domain
    INTERFACE
        openpdf_core
)
