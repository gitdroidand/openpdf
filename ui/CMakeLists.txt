add_library(openpdf_ui STATIC
    themes/ThemeManager.cpp
    icons/IconProvider.cpp
    home/HomeScreen.cpp
    reader/DocumentCanvas.cpp
    reader/ReaderView.cpp
    mainwindow/MainWindow.cpp
)

target_include_directories(openpdf_ui
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(openpdf_ui
    PUBLIC
        openpdf_core
        openpdf_domain
        openpdf_application
        openpdf_rendering
        openpdf_workspace
        openpdf_infrastructure
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        Qt6::Svg
)
