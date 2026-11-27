add_library(openpdf_engine_abstractions INTERFACE)

target_include_directories(openpdf_engine_abstractions
    INTERFACE
        ${CMAKE_CURRENT_SOURCE_DIR}/abstractions/include
)

target_link_libraries(openpdf_engine_abstractions
    INTERFACE
        openpdf_core
        openpdf_domain
)

add_library(openpdf_engine_pdfium STATIC
    pdfium/src/PdfiumEngine.cpp
)

target_include_directories(openpdf_engine_pdfium
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/pdfium/include
)

target_link_libraries(openpdf_engine_pdfium
    PUBLIC
        openpdf_engine_abstractions
    PRIVATE
        pdfium
)
