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
        openpdf_ui
        Qt6::Widgets
        Qt6::Test
)
openpdf_deploy_runtime(test_ui_flows)
add_test(NAME test_ui_flows COMMAND test_ui_flows)
