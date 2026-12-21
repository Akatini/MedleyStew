cmake_minimum_required(VERSION 3.21)
project(MedleyStew VERSION 0.1.0 LANGUAGES CXX)

find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets)
qt_standard_project_setup()

qt_add_executable(MedleyStew WIN32
    src/main.cpp
    src/notes_window.cpp
    src/notes_window.h
    src/note_styles.cpp
    src/note_styles.h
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
target_link_libraries(MedleyStew PRIVATE Qt6::Widgets)

if(MSVC)
    target_compile_options(MedleyStew PRIVATE /utf-8)
endif()
