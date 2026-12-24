cmake_minimum_required(VERSION 3.21)
project(MedleyStew VERSION 0.1.0 LANGUAGES CXX)

find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets PdfWidgets)
find_package(libzip CONFIG REQUIRED)
find_package(ZLIB REQUIRED)
qt_standard_project_setup()

set(medley_document_sources
    src/document/document_break.cpp
    src/document/document_break.h
    src/document/document_image.cpp
    src/document/document_image.h
    src/document/image_size.cpp
    src/document/image_size.h
    src/document/image_styles.cpp
    src/document/image_styles.h
    src/document/inline_format.cpp
    src/document/inline_format.h
    src/document/note_styles.cpp
    src/document/note_styles.h
    src/document/paragraph_layout.cpp
    src/document/paragraph_layout.h
    src/document/project_files.h
    src/document/style_order.h
    src/document/table_clipboard.cpp
    src/document/table_clipboard.h
    src/document/table_content.h
    src/document/table_edit.cpp
    src/document/table_edit.h
    src/document/table_styles.cpp
    src/document/table_styles.h
    src/formats/latex_project.cpp
    src/formats/latex_project.h
    src/formats/medley_file.cpp
    src/formats/medley_file.h
    src/formats/project_storage.cpp
    src/formats/project_storage.h
    src/formats/word_note.cpp
    src/formats/word_note.h
    src/formats/word_images.cpp
    src/formats/word_images.h
)

qt_add_executable(MedleyStew WIN32
    src/app/main.cpp
    ${medley_document_sources}
    src/editor/latex_source_editor.cpp
    src/editor/latex_source_editor.h
    src/editor/editor_menu_actions.cpp
    src/editor/editor_menu_actions.h
    src/editor/image_clipboard.cpp
    src/editor/image_clipboard.h
    src/editor/image_context_menu.cpp
    src/editor/image_context_menu.h
    src/editor/image_selection.cpp
    src/editor/image_selection.h
    src/editor/image_size_controls.cpp
    src/editor/image_size_controls.h
    src/editor/image_tool_window.cpp
    src/editor/image_tool_window.h
    src/editor/inline_color_palette.cpp
    src/editor/inline_color_palette.h
    src/editor/inline_context_menu.cpp
    src/editor/inline_context_menu.h
    src/editor/picture_style_dialog.cpp
    src/editor/picture_style_dialog.h
    src/editor/notes_window.cpp
    src/editor/notes_window.h
    src/editor/page_navigation.h
    src/editor/style_dialog.cpp
    src/editor/style_dialog.h
    src/editor/table_style_dialog.cpp
    src/editor/table_style_dialog.h
    src/editor/table_tool_bar.cpp
    src/editor/table_tool_bar.h
    src/editor/paragraph_hover_highlight.cpp
    src/editor/paragraph_hover_highlight.h
    src/editor/paragraph_hover_palette.cpp
    src/editor/paragraph_hover_palette.h
    src/editor/tool_pane_dock.cpp
    src/editor/tool_pane_dock.h
    src/editor/tool_pane.cpp
    src/editor/tool_pane.h
    src/editor/style_card_list.cpp
    src/editor/style_card_list.h
    src/editor/paged_editor.cpp
    src/editor/paged_editor.h
    src/editor/view_zoom.cpp
    src/editor/view_zoom.h
    src/latex/latex_compiler.cpp
    src/latex/latex_compiler.h
    src/review/review_pane.cpp
    src/review/review_pane.h
    src/settings/settings_dialog.cpp
    src/settings/settings_dialog.h
    src/settings/user_settings.cpp
    src/settings/user_settings.h
)
qt_add_resources(MedleyStew example
    PREFIX "/"
    BASE assets
    FILES assets/example.tex
)
qt_add_resources(MedleyStew latex_template
    PREFIX "/"
    BASE assets/templates
    FILES assets/templates/sample-style.sty assets/templates/sample.docx
)
qt_add_resources(MedleyStew style_profiles
    PREFIX "/styles"
    BASE styles
    FILES styles/archive.json styles/ced-journal.json
)

target_compile_features(MedleyStew PRIVATE cxx_std_20)
target_include_directories(MedleyStew PRIVATE "${PROJECT_SOURCE_DIR}/src")
target_link_libraries(MedleyStew PRIVATE Qt6::Widgets Qt6::PdfWidgets libzip::zip ZLIB::ZLIB)

if(MSVC)
    target_compile_options(MedleyStew PRIVATE /utf-8)
endif()

include(CTest)
if(BUILD_TESTING)
    qt_add_executable(MedleyStewWordRoundTrip tests/word_image_round_trip.cpp ${medley_document_sources}
        src/editor/image_selection.cpp src/editor/image_clipboard.cpp
        src/editor/paged_editor.cpp src/editor/paged_editor.h src/editor/paragraph_hover_highlight.cpp
        src/editor/paragraph_hover_highlight.h src/editor/table_tool_bar.cpp src/editor/table_tool_bar.h src/editor/view_zoom.cpp
        src/settings/user_settings.cpp)
    target_compile_features(MedleyStewWordRoundTrip PRIVATE cxx_std_20)
    target_include_directories(MedleyStewWordRoundTrip PRIVATE "${PROJECT_SOURCE_DIR}/src")
    target_link_libraries(MedleyStewWordRoundTrip PRIVATE Qt6::Widgets libzip::zip ZLIB::ZLIB)
    if(MSVC)
        target_compile_options(MedleyStewWordRoundTrip PRIVATE /utf-8)
    endif()
    qt_add_resources(MedleyStewWordRoundTrip word_round_trip_template
        PREFIX "/" BASE assets/templates FILES assets/templates/sample.docx assets/templates/sample-style.sty)
    qt_add_resources(MedleyStewWordRoundTrip word_round_trip_styles
        PREFIX "/styles" BASE styles FILES styles/archive.json styles/ced-journal.json)
    add_test(NAME WordImageRoundTrip COMMAND MedleyStewWordRoundTrip)
    set_tests_properties(WordImageRoundTrip PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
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

    find_program(MEDLEYSTEW_TECTONIC_EXECUTABLE NAMES tectonic REQUIRED)
    set(MEDLEYSTEW_TEX_BUNDLE "" CACHE FILEPATH
        "Optional offline Tectonic ZIP bundle prepared for the supported templates")
    set(tex_runtime "${PROJECT_BINARY_DIR}/tex-runtime")
    set(tex_template "${PROJECT_SOURCE_DIR}/assets/templates/sample-style.sty")
    set(tex_sample "${PROJECT_SOURCE_DIR}/assets/example.tex")
    set(prepare_tex "${PROJECT_BINARY_DIR}/PrepareTexRuntime.cmake")
    file(GENERATE OUTPUT "${prepare_tex}" CONTENT [=[
        cmake_minimum_required(VERSION 3.21)
        file(MAKE_DIRECTORY "${RUNTIME}")
        file(COPY_FILE "${TEMPLATE}" "${RUNTIME}/sample-style.sty" ONLY_IF_DIFFERENT)
        file(READ "${SAMPLE}" sample)
        file(WRITE "${RUNTIME}/verify.tex"
            "\\documentclass{article}\n\\usepackage{sample-style}\n\\usepackage{xeCJKfntef}\n\\usepackage{graphicx}\n\\usepackage{wrapfig}\n\\begin{document}\n${sample}\\CJKunderline{中文 Latin}\n\\end{document}\n")
        file(WRITE "${RUNTIME}/verify-project.tex"
            "\\documentclass{article}\n\\usepackage{graphicx}\n\\begin{document}\n\\section{Default fonts}\nBody \\textbf{bold} \\textit{italic} \\texttt{monospace}.\n\\end{document}\n")

        function(compile_fixture result cache)
            foreach(fixture verify.tex verify-project.tex)
                execute_process(COMMAND "${CMAKE_COMMAND}" -E env "TECTONIC_CACHE_DIR=${cache}"
                    "${TECTONIC}" -X compile --untrusted --reruns 0 ${ARGN} "${fixture}"
                    WORKING_DIRECTORY "${RUNTIME}" TIMEOUT 180
                    RESULT_VARIABLE status OUTPUT_VARIABLE log ERROR_VARIABLE errors)
                if(NOT status STREQUAL "0")
                    break()
                endif()
            endforeach()
            set(${result} "${status}" PARENT_SCOPE)
            set(compile_log "${log}\n${errors}" PARENT_SCOPE)
        endfunction()

        function(pack_cache source)
            file(GLOB files LIST_DIRECTORIES false RELATIVE "${source}" "${source}/*")
            list(REMOVE_ITEM files SHA256SUM)
            file(MAKE_DIRECTORY "${RUNTIME}/bundle-input")
            set(fingerprint "")
            foreach(file IN LISTS files)
                file(SHA256 "${source}/${file}" hash)
                string(APPEND fingerprint "${file}:${hash}\n")
                file(COPY_FILE "${source}/${file}" "${RUNTIME}/bundle-input/${file}" ONLY_IF_DIFFERENT)
            endforeach()
            string(SHA256 digest "${fingerprint}")
            file(WRITE "${RUNTIME}/bundle-input/SHA256SUM" "${digest}\n")
            list(APPEND files SHA256SUM)
            execute_process(COMMAND "${CMAKE_COMMAND}" -E tar cf "${RUNTIME}/bundle.zip"
                --format=zip -- ${files}
                WORKING_DIRECTORY "${RUNTIME}/bundle-input" COMMAND_ERROR_IS_FATAL ANY)
        endfunction()

        if(USER_BUNDLE)
            file(COPY_FILE "${USER_BUNDLE}" "${RUNTIME}/bundle.zip" ONLY_IF_DIFFERENT)
        else()
            # The current Tectonic release uses this TeX Live bundle revision.
            set(origin "https://relay.fullyjustified.net/default_bundle_v33.tar")
            set(fingerprint "6ffe055852f8faf66c0acbe1a7fb27f87b869a90bad1204f3bf4d9683f597c7c")
            set(cache "$ENV{TECTONIC_CACHE_DIR}")
            if(NOT cache)
                set(cache "$ENV{LOCALAPPDATA}/TectonicProject/Tectonic/cache")
            endif()
            set(cached_files "${cache}/bundles/data/${fingerprint}")
            if(EXISTS "${cached_files}/tectonic-format-latex.tex")
                pack_cache("${cached_files}")
                compile_fixture(offline "${RUNTIME}/cache" --only-cached --bundle bundle.zip)
            endif()
            if(NOT DEFINED offline OR NOT offline STREQUAL "0")
                message(STATUS "Preparing the bundled TeX resources for this build")
                set(bootstrap "${RUNTIME}/bootstrap-cache")
                compile_fixture(online "${bootstrap}" --bundle "${origin}")
                if(NOT online STREQUAL "0")
                    message(FATAL_ERROR "Cannot prepare the TeX resources:\n${compile_log}")
                endif()
                pack_cache("${bootstrap}/bundles/data/${fingerprint}")
                unset(offline)
            endif()
        endif()
        if(NOT DEFINED offline)
            compile_fixture(offline "${RUNTIME}/cache" --only-cached --bundle bundle.zip)
        endif()
        if(NOT offline STREQUAL "0")
            message(FATAL_ERROR "The bundled TeX resources failed offline verification:\n${compile_log}")
        endif()
        file(TOUCH "${RUNTIME}/verified")
    ]=])
    add_custom_command(OUTPUT "${tex_runtime}/verified"
        BYPRODUCTS "${tex_runtime}/bundle.zip"
        COMMAND "${CMAKE_COMMAND}" "-DRUNTIME=${tex_runtime}" "-DTECTONIC=${MEDLEYSTEW_TECTONIC_EXECUTABLE}"
            "-DTEMPLATE=${tex_template}" "-DSAMPLE=${tex_sample}" "-DUSER_BUNDLE=${MEDLEYSTEW_TEX_BUNDLE}"
            -P "${prepare_tex}"
        DEPENDS "${prepare_tex}" "${tex_template}" "${tex_sample}"
            "${MEDLEYSTEW_TECTONIC_EXECUTABLE}" ${MEDLEYSTEW_TEX_BUNDLE}
        COMMENT "Preparing and verifying the offline LaTeX resources"
        VERBATIM
    )
    add_custom_target(MedleyStewTexRuntime DEPENDS "${tex_runtime}/verified")
    install(PROGRAMS "${MEDLEYSTEW_TECTONIC_EXECUTABLE}" DESTINATION "." RENAME tectonic.exe)
    install(FILES "${tex_runtime}/bundle.zip" DESTINATION "tex-runtime")
    install(DIRECTORY "${tex_runtime}/cache/formats" DESTINATION "tex-runtime/cache")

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
        DEPENDS MedleyStew MedleyStewTexRuntime
        COMMENT "Deploying MedleyStew to ${MEDLEYSTEW_RUN_DIR}"
        VERBATIM
    )
endif()
