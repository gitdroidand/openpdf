add_library(openpdf_infrastructure STATIC
    src/DocumentIdentity.cpp
    src/SettingsService.cpp
    src/SqliteWorkspaceRepository.cpp
)

target_include_directories(openpdf_infrastructure
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(openpdf_infrastructure
    PUBLIC
        openpdf_core
        openpdf_domain
        Qt6::Core
        Qt6::Sql
)
