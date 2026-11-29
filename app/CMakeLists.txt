if(WIN32)
    add_executable(OpenPDFSuite WIN32 main.cpp)
else()
    add_executable(OpenPDFSuite main.cpp)
endif()

target_link_libraries(OpenPDFSuite
    PRIVATE
        openpdf_core
        openpdf_domain
        openpdf_engine_pdfium
        openpdf_rendering
        openpdf_infrastructure
        openpdf_workspace
        openpdf_application
        openpdf_platform
        openpdf_ui
        Qt6::Widgets
)

openpdf_deploy_runtime(OpenPDFSuite)
