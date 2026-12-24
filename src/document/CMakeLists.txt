set(MEDLEY_DOCUMENT_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/document_break.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/document_break.h
    ${CMAKE_CURRENT_SOURCE_DIR}/document_image.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/document_image.h
    ${CMAKE_CURRENT_SOURCE_DIR}/image_size.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/image_size.h
    ${CMAKE_CURRENT_SOURCE_DIR}/image_styles.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/image_styles.h
    ${CMAKE_CURRENT_SOURCE_DIR}/inline_format.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/inline_format.h
    ${CMAKE_CURRENT_SOURCE_DIR}/note_styles.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/note_styles.h
    ${CMAKE_CURRENT_SOURCE_DIR}/paragraph_layout.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/paragraph_layout.h
    ${CMAKE_CURRENT_SOURCE_DIR}/project_files.h
    ${CMAKE_CURRENT_SOURCE_DIR}/style_order.h
    ${CMAKE_CURRENT_SOURCE_DIR}/table_clipboard.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/table_clipboard.h
    ${CMAKE_CURRENT_SOURCE_DIR}/table_content.h
    ${CMAKE_CURRENT_SOURCE_DIR}/table_edit.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/table_edit.h
    ${CMAKE_CURRENT_SOURCE_DIR}/table_styles.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/table_styles.h
)

set(MEDLEY_DOCUMENT_SOURCES "${MEDLEY_DOCUMENT_SOURCES}" PARENT_SCOPE)
