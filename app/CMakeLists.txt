if(WIN32)
    add_executable(Vellum WIN32 main.cpp)
elseif(APPLE)
    add_executable(Vellum MACOSX_BUNDLE main.cpp)
else()
    add_executable(Vellum main.cpp)
endif()

target_link_libraries(Vellum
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

openpdf_deploy_runtime(Vellum)

# Install a self-contained application tree. Qt's deployment script collects
# the required Qt libraries, platform/image plugins and compiler runtimes.
install(TARGETS Vellum
    BUNDLE DESTINATION .
    RUNTIME DESTINATION bin
)

qt_generate_deploy_app_script(
    TARGET Vellum
    OUTPUT_SCRIPT vellum_deploy_script
    NO_UNSUPPORTED_PLATFORM_ERROR
)
install(SCRIPT ${vellum_deploy_script})
