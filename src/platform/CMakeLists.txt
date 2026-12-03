add_library(openpdf_platform STATIC
    src/QtFileSystemWatcher.cpp
    src/QtNativeFileDialog.cpp
    src/SingleInstance.cpp
    src/CommandLine.cpp
    src/PlatformServices.cpp
    include/openpdf/platform/PlatformInterfaces.hpp
    include/openpdf/platform/FileSystemWatcher.hpp
    include/openpdf/platform/SingleInstance.hpp
    include/openpdf/platform/NativeFileDialog.hpp
    include/openpdf/platform/PlatformServices.hpp
    include/openpdf/platform/CommandLine.hpp
)

if(WIN32)
    target_sources(openpdf_platform PRIVATE src/windows/WindowsBackend.cpp)
elseif(APPLE)
    target_sources(openpdf_platform PRIVATE src/macos/MacOSBackend.mm)
elseif(UNIX)
    target_sources(openpdf_platform PRIVATE src/linux/LinuxBackend.cpp)
else()
    target_sources(openpdf_platform PRIVATE src/stub/StubBackend.cpp)
endif()

target_include_directories(openpdf_platform
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(openpdf_platform
    PUBLIC openpdf_core Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Network
)

if(WIN32)
    target_link_libraries(openpdf_platform PRIVATE shell32 advapi32)
elseif(APPLE)
    find_library(CORE_SERVICES_FRAMEWORK CoreServices REQUIRED)
    find_library(FOUNDATION_FRAMEWORK Foundation REQUIRED)
    target_link_libraries(openpdf_platform PRIVATE
        ${CORE_SERVICES_FRAMEWORK}
        ${FOUNDATION_FRAMEWORK}
    )
    set_target_properties(openpdf_platform PROPERTIES OBJCXX_STANDARD 23 OBJCXX_STANDARD_REQUIRED ON)
    set_source_files_properties(src/macos/MacOSBackend.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
endif()
