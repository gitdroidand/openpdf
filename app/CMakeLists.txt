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

# Let CMake's install-time dependency scanner resolve Qt shared libraries
# from the selected SDK. The package RPATH is normalized after deployment.
if(UNIX AND NOT APPLE)
    get_filename_component(_vellum_qt_lib_dir "${Qt6Core_DIR}/../../../" ABSOLUTE)
    set_property(TARGET Vellum APPEND PROPERTY INSTALL_RPATH "${_vellum_qt_lib_dir}")
endif()

# Install a self-contained application tree. Qt's deployment script collects
# the required Qt libraries, platform/image plugins and compiler runtimes.
install(TARGETS Vellum
    BUNDLE DESTINATION .
    RUNTIME DESTINATION bin
)

if(APPLE)
    qt_generate_deploy_app_script(
        TARGET Vellum
        OUTPUT_SCRIPT vellum_deploy_script
        NO_UNSUPPORTED_PLATFORM_ERROR
    )
else()
    qt_generate_deploy_script(
        TARGET Vellum
        OUTPUT_SCRIPT vellum_deploy_script
        NO_UNSUPPORTED_PLATFORM_ERROR
    )
endif()
install(SCRIPT ${vellum_deploy_script})
