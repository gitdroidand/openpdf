function(openpdf_deploy_runtime target_name)
    if(WIN32)
        set(_pdfium_runtime "${PDFium_ROOT}/bin/pdfium.dll")
        if(NOT EXISTS "${_pdfium_runtime}")
            set(_pdfium_runtime "${OPENPDF_PDFIUM_DIR}/bin/pdfium.dll")
        endif()

        if(NOT EXISTS "${_pdfium_runtime}")
            message(FATAL_ERROR "PDFium runtime DLL not found. Checked PDFium_ROOT and OPENPDF_PDFIUM_DIR.")
        endif()

        # Keep local build-tree execution working.
        add_custom_command(TARGET ${target_name} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${_pdfium_runtime}"
                "$<TARGET_FILE_DIR:${target_name}>/pdfium.dll"
            COMMENT "Deploying pdfium.dll for ${target_name}"
        )
        # The install tree places the executable and DLL together.
        install(FILES "${_pdfium_runtime}" DESTINATION bin)

    elseif(APPLE)
        set(_pdfium_runtime "${PDFium_LIBRARY}")
        if(NOT EXISTS "${_pdfium_runtime}")
            message(FATAL_ERROR "PDFium_LIBRARY does not point to an existing PDFium dylib: ${_pdfium_runtime}")
        endif()

        add_custom_command(TARGET ${target_name} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory
                "$<TARGET_FILE_DIR:${target_name}>/../Frameworks"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${_pdfium_runtime}"
                "$<TARGET_FILE_DIR:${target_name}>/../Frameworks/libpdfium.dylib"
            COMMENT "Deploying libpdfium.dylib for ${target_name}"
        )
        install(FILES "${_pdfium_runtime}"
            DESTINATION "Vellum.app/Contents/Frameworks")

        set_target_properties(${target_name} PROPERTIES
            BUILD_RPATH "@executable_path/../Frameworks"
            INSTALL_RPATH "@executable_path/../Frameworks"
        )

    elseif(UNIX)
        set(_pdfium_runtime "${PDFium_LIBRARY}")
        if(NOT EXISTS "${_pdfium_runtime}")
            message(FATAL_ERROR "PDFium_LIBRARY does not point to an existing shared library: ${_pdfium_runtime}")
        endif()

        # Keep local build-tree execution working.
        add_custom_command(TARGET ${target_name} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${_pdfium_runtime}"
                "$<TARGET_FILE_DIR:${target_name}>/libpdfium.so"
            COMMENT "Deploying libpdfium.so for ${target_name}"
        )
        install(FILES "${_pdfium_runtime}" DESTINATION lib)

        set_target_properties(${target_name} PROPERTIES
            BUILD_RPATH "$ORIGIN"
            INSTALL_RPATH "$ORIGIN/../lib;$ORIGIN"
        )
    endif()
endfunction()
