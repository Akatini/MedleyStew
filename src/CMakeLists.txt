qt_add_executable(MedleyStew WIN32
    main.cpp
    notes_window.cpp
    notes_window.h
    note_styles.cpp
    note_styles.h
)
qt_add_resources(MedleyStew example
    PREFIX "/"
    BASE "${PROJECT_SOURCE_DIR}/assets"
    FILES "${PROJECT_SOURCE_DIR}/assets/example.tex"
)
qt_add_resources(MedleyStew latex_template
    PREFIX "/"
    BASE "${PROJECT_SOURCE_DIR}/experiments/simple-word"
    FILES "${PROJECT_SOURCE_DIR}/experiments/simple-word/sample-style.sty"
)

target_compile_features(MedleyStew PRIVATE cxx_std_20)
target_link_libraries(MedleyStew PRIVATE Qt6::Widgets)

if(MSVC)
    target_compile_options(MedleyStew PRIVATE /utf-8)
endif()

if(WIN32)
    install(TARGETS MedleyStew RUNTIME DESTINATION ".")

    # Keep the executable, runtime libraries, and Qt plugins in one runnable directory.
    qt_generate_deploy_script(
        TARGET MedleyStew
        OUTPUT_SCRIPT qt_deploy_script
        CONTENT [=[
            set(QT_DEPLOY_BIN_DIR ".")
            set(QT_DEPLOY_PLUGINS_DIR ".")
            qt_deploy_runtime_dependencies(
                EXECUTABLE "$<TARGET_FILE:MedleyStew>"
                GENERATE_QT_CONF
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
endif()
