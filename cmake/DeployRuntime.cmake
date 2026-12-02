function(openpdf_deploy_runtime target_name)
    if(WIN32)
        # 1. Deploy PDFium DLL next to the executable.
        set(_pdfium_dll "${PDFium_ROOT}/bin/pdfium.dll")
        if(NOT EXISTS "${_pdfium_dll}")
            set(_pdfium_dll "${OPENPDF_PDFIUM_DIR}/bin/pdfium.dll")
        endif()

        if(EXISTS "${_pdfium_dll}")
            add_custom_command(TARGET ${target_name} POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${_pdfium_dll}"
                    "$<TARGET_FILE_DIR:${target_name}>/pdfium.dll"
                COMMENT "Deploying pdfium.dll for ${target_name}"
            )
        else()
            message(FATAL_ERROR "PDFium runtime DLL not found. Checked PDFium_ROOT and OPENPDF_PDFIUM_DIR.")
        endif()

        # 2. Deploy MinGW runtime DLLs.
        if(MINGW)
            get_filename_component(_mingw_bin "${CMAKE_CXX_COMPILER}" DIRECTORY)
            foreach(_dll libstdc++-6.dll libgcc_s_seh-1.dll libgcc_s_seh-64.dll libwinpthread-1.dll)
                if(EXISTS "${_mingw_bin}/${_dll}")
                    add_custom_command(TARGET ${target_name} POST_BUILD
                        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                            "${_mingw_bin}/${_dll}"
                            "$<TARGET_FILE_DIR:${target_name}>/${_dll}"
                    )
                endif()
            endforeach()
        endif()

        # 3. Deploy Qt 6 runtime via windeployqt.
        get_target_property(_qmake_exe Qt6::qmake IMPORTED_LOCATION)
        get_filename_component(_qt_bin "${_qmake_exe}" DIRECTORY)
        find_program(WINDEPLOYQT_EXECUTABLE windeployqt HINTS "${_qt_bin}")
        if(WINDEPLOYQT_EXECUTABLE)
            add_custom_command(TARGET ${target_name} POST_BUILD
                COMMAND "${WINDEPLOYQT_EXECUTABLE}"
                    --release
                    --no-translations
                    --no-system-d3d-compiler
                    --no-opengl-sw
                    "$<TARGET_FILE:${target_name}>"
                COMMENT "Running windeployqt for ${target_name}"
            )
        endif()

    elseif(APPLE)
        # Keep PDFium beside the executable and make it discoverable at runtime.
        set(_pdfium_dylib "${PDFium_LIBRARY}")
        if(NOT EXISTS "${_pdfium_dylib}")
            message(FATAL_ERROR "PDFium_LIBRARY does not point to an existing PDFium dylib: ${_pdfium_dylib}")
        endif()

        add_custom_command(TARGET ${target_name} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${_pdfium_dylib}"
                "$<TARGET_FILE_DIR:${target_name}>/libpdfium.dylib"
            COMMENT "Deploying libpdfium.dylib for ${target_name}"
        )
        set_target_properties(${target_name} PROPERTIES
            BUILD_RPATH "@executable_path"
            INSTALL_RPATH "@executable_path"
        )

        find_program(MACDEPLOYQT_EXECUTABLE macdeployqt HINTS "${Qt6_DIR}/../../../bin")
        if(MACDEPLOYQT_EXECUTABLE AND target_name STREQUAL "OpenPDFSuite")
            add_custom_command(TARGET ${target_name} POST_BUILD
                COMMAND "${MACDEPLOYQT_EXECUTABLE}"
                    "$<TARGET_FILE_DIR:${target_name}>/../.."
                    -always-overwrite
                COMMENT "Running macdeployqt for ${target_name}"
            )
        endif()

    elseif(UNIX)
        # Deploy PDFium beside the Linux executable. $ORIGIN keeps the build
        # relocatable, so the app does not depend on LD_LIBRARY_PATH.
        set(_pdfium_shared_library "${PDFium_LIBRARY}")
        if(NOT EXISTS "${_pdfium_shared_library}")
            message(FATAL_ERROR "PDFium_LIBRARY does not point to an existing shared library: ${_pdfium_shared_library}")
        endif()

        add_custom_command(TARGET ${target_name} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${_pdfium_shared_library}"
                "$<TARGET_FILE_DIR:${target_name}>/libpdfium.so"
            COMMENT "Deploying libpdfium.so for ${target_name}"
        )

        set_target_properties(${target_name} PROPERTIES
            BUILD_RPATH "$ORIGIN"
            INSTALL_RPATH "$ORIGIN"
        )
    endif()
endfunction()
