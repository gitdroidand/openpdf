add_executable(test_core_rendering
    unit/test_core_rendering.cpp
)
target_link_libraries(test_core_rendering
    PRIVATE
        openpdf_core
        openpdf_rendering
        Qt6::Test
)
openpdf_deploy_runtime(test_core_rendering)
add_test(NAME test_core_rendering COMMAND test_core_rendering)

add_executable(test_reader_services
    unit/test_reader_services.cpp
)
target_link_libraries(test_reader_services
    PRIVATE
        openpdf_ui
        Qt6::Widgets
        Qt6::Concurrent
        Qt6::Test
)
openpdf_deploy_runtime(test_reader_services)
add_test(NAME test_reader_services COMMAND test_reader_services)

add_executable(test_platform
    unit/test_platform.cpp
)
target_link_libraries(test_platform
    PRIVATE
        openpdf_platform
        Qt6::Test
)
openpdf_deploy_runtime(test_platform)
add_test(NAME test_platform COMMAND test_platform)

add_executable(test_library_model
    unit/test_library_model.cpp
)
target_link_libraries(test_library_model
    PRIVATE
        openpdf_ui
        Qt6::Widgets
        Qt6::Test
)
openpdf_deploy_runtime(test_library_model)
add_test(NAME test_library_model COMMAND test_library_model)

add_executable(test_workspace_engine
    integration/test_workspace_engine.cpp
)
target_link_libraries(test_workspace_engine
    PRIVATE
        openpdf_core
        openpdf_domain
        openpdf_engine_pdfium
        openpdf_infrastructure
        openpdf_workspace
        Qt6::Gui
        Qt6::Test
)
openpdf_deploy_runtime(test_workspace_engine)
add_test(NAME test_workspace_engine COMMAND test_workspace_engine)

add_executable(test_library_milestone
    integration/test_library_milestone.cpp
)
target_link_libraries(test_library_milestone
    PRIVATE
        openpdf_core
        openpdf_domain
        openpdf_engine_pdfium
        openpdf_infrastructure
        openpdf_workspace
        Qt6::Gui
        Qt6::Sql
        Qt6::Test
)
openpdf_deploy_runtime(test_library_milestone)
add_test(NAME test_library_milestone COMMAND test_library_milestone)

add_executable(test_ui_flows
    ui/test_ui_flows.cpp
)
target_link_libraries(test_ui_flows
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
        Qt6::Test
)
openpdf_deploy_runtime(test_ui_flows)
add_test(NAME test_ui_flows COMMAND test_ui_flows)
