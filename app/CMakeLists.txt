if(WIN32)
    add_executable(Vellum WIN32 main.cpp)
elseif(APPLE)
    add_executable(Vellum MACOSX_BUNDLE main.cpp)
    set_target_properties(Vellum PROPERTIES
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/Info.plist.in"
    )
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

# Keep the selected Qt SDK library directory available while generating
# the install-time deployment bundle on Linux.
if(UNIX AND NOT APPLE)
    get_filename_component(_vellum_qt_lib_dir "${Qt6Core_DIR}/../../" ABSOLUTE)
    set_property(TARGET Vellum APPEND PROPERTY INSTALL_RPATH "${_vellum_qt_lib_dir}")
endif()

# Install the executable before collecting its runtime dependencies.
install(TARGETS Vellum
    BUNDLE DESTINATION .
    RUNTIME DESTINATION bin
)

# This is Qt's standard deployment helper for Widgets applications.
# It collects Qt libraries, plugins and compiler runtime dependencies.
qt_generate_deploy_app_script(
    TARGET Vellum
    OUTPUT_SCRIPT vellum_deploy_script
    NO_UNSUPPORTED_PLATFORM_ERROR
)
install(SCRIPT ${vellum_deploy_script})
