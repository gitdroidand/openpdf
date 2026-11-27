function(openpdf_deploy_runtime target_name)
    if(WIN32)
        # 1. Deploy PDFium DLL
        add_custom_command(TARGET ${target_name} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${OPENPDF_PDFIUM_DIR}/bin/pdfium.dll"
                "$<TARGET_FILE_DIR:${target_name}>/pdfium.dll"
            COMMENT "Deploying pdfium.dll for ${target_name}"
        )

        # 2. Deploy MinGW runtime DLLs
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

        # 3. Deploy Qt 6 runtime via windeployqt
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
        # Qt and system libraries are deployed through the Linux package/CI artifact policy.
    endif()
endfunction()
