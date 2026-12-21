cmake_minimum_required(VERSION 3.21)
project(MedleyStew VERSION 0.1.0 LANGUAGES CXX)

find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets PdfWidgets)
qt_standard_project_setup()

qt_add_executable(MedleyStew WIN32
    src/main.cpp
    src/notes_window.cpp
    src/notes_window.h
    src/note_styles.cpp
    src/note_styles.h
    src/review_pane.cpp
    src/review_pane.h
    src/latex_compiler.cpp
    src/latex_compiler.h
)
qt_add_resources(MedleyStew example
    PREFIX "/"
    BASE assets
    FILES assets/example.tex
)
qt_add_resources(MedleyStew latex_template
    PREFIX "/"
    BASE experiments/simple-word
    FILES experiments/simple-word/sample-style.sty
)

target_compile_features(MedleyStew PRIVATE cxx_std_20)
target_link_libraries(MedleyStew PRIVATE Qt6::Widgets Qt6::PdfWidgets)

if(MSVC)
    target_compile_options(MedleyStew PRIVATE /utf-8)
endif()

if(WIN32)
    qt_generate_deploy_script(
        TARGET MedleyStew
        OUTPUT_SCRIPT qt_deploy_script
        CONTENT [=[
            set(QT_DEPLOY_BIN_DIR ".")
            set(QT_DEPLOY_PLUGINS_DIR ".")
            qt_deploy_runtime_dependencies(
                EXECUTABLE "$<TARGET_FILE:MedleyStew>"
                GENERATE_QT_CONF
                NO_OVERWRITE
                NO_TRANSLATIONS
            )
        ]=]
    )
    install(SCRIPT "${qt_deploy_script}")

    if(MINGW AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        get_filename_component(mingw_bin "${CMAKE_CXX_COMPILER}" DIRECTORY)
        find_file(MEDLEYSTEW_MINGW_GCC_RUNTIME
            NAMES libgcc_s_seh-1.dll libgcc_s_dw2-1.dll libgcc_s_sjlj-1.dll
            PATHS "${mingw_bin}" NO_DEFAULT_PATH REQUIRED)
        find_file(MEDLEYSTEW_MINGW_CPP_RUNTIME NAMES libstdc++-6.dll
            PATHS "${mingw_bin}" NO_DEFAULT_PATH REQUIRED)
        find_file(MEDLEYSTEW_MINGW_THREAD_RUNTIME NAMES libwinpthread-1.dll
            PATHS "${mingw_bin}" NO_DEFAULT_PATH REQUIRED)
        install(FILES "${MEDLEYSTEW_MINGW_GCC_RUNTIME}" "${MEDLEYSTEW_MINGW_CPP_RUNTIME}"
            "${MEDLEYSTEW_MINGW_THREAD_RUNTIME}" DESTINATION ".")
    endif()

    find_program(MEDLEYSTEW_TECTONIC_EXECUTABLE NAMES tectonic)
    if(MEDLEYSTEW_TECTONIC_EXECUTABLE)
        install(PROGRAMS "${MEDLEYSTEW_TECTONIC_EXECUTABLE}" DESTINATION "." RENAME tectonic.exe)
    endif()

    install(CODE [=[
        function(publish_medleystew)
            set(executable "${CMAKE_INSTALL_PREFIX}/MedleyStew.exe")
            if(EXISTS "${executable}")
                file(SHA256 "${executable}" installed_hash)
                file(SHA256 "$<TARGET_FILE:MedleyStew>" built_hash)
                if(installed_hash STREQUAL built_hash)
                    return()
                endif()
            endif()

            file(COPY_FILE "$<TARGET_FILE:MedleyStew>" "${executable}.new")
            file(RENAME "${executable}.new" "${executable}" RESULT replacement_error)
            if(replacement_error STREQUAL "0")
                return()
            endif()

            # Move the in-use executable to the build directory before publishing its replacement.
            string(RANDOM LENGTH 12 ALPHABET 0123456789abcdef suffix)
            set(previous "$<TARGET_FILE_DIR:MedleyStew>/MedleyStew-running-${suffix}.exe")
            file(RENAME "${executable}" "${previous}" RESULT retire_error)
            if(NOT retire_error STREQUAL "0")
                message(FATAL_ERROR "Cannot update MedleyStew.exe: ${replacement_error}. Close the app and rebuild.")
            endif()
            file(RENAME "${executable}.new" "${executable}" RESULT replacement_error)
            if(NOT replacement_error STREQUAL "0")
                file(RENAME "${previous}" "${executable}")
                message(FATAL_ERROR "Cannot update MedleyStew.exe: ${replacement_error}")
            endif()
        endfunction()
        publish_medleystew()
    ]=])

    set(MEDLEYSTEW_RUN_DIR "${PROJECT_SOURCE_DIR}/bin" CACHE PATH
        "Directory for the runnable Windows build")
    add_custom_target(MedleyStewDeploy ALL
        COMMAND "${CMAKE_COMMAND}" --install "${PROJECT_BINARY_DIR}"
            --config "$<CONFIG>" --prefix "${MEDLEYSTEW_RUN_DIR}"
        DEPENDS MedleyStew
        COMMENT "Deploying MedleyStew to ${MEDLEYSTEW_RUN_DIR}"
        VERBATIM
    )
endif()
