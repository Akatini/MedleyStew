set(MEDLEY_FORMATS_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/latex_project.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/latex_project.h
    ${CMAKE_CURRENT_SOURCE_DIR}/medley_file.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/medley_file.h
    ${CMAKE_CURRENT_SOURCE_DIR}/project_storage.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/project_storage.h
    ${CMAKE_CURRENT_SOURCE_DIR}/word_note.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/word_note.h
    ${CMAKE_CURRENT_SOURCE_DIR}/word_footer.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/word_footer.h
    ${CMAKE_CURRENT_SOURCE_DIR}/word_images.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/word_images.h
)

set(MEDLEY_FORMATS_SOURCES "${MEDLEY_FORMATS_SOURCES}" PARENT_SCOPE)
