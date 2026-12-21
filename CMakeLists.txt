cmake_minimum_required(VERSION 3.21)
project(MedleyStew VERSION 0.1.0 LANGUAGES CXX)

find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets)
qt_standard_project_setup()

add_subdirectory(src)

if(WIN32)
    set(MEDLEYSTEW_RUN_DIR "${PROJECT_SOURCE_DIR}/bin" CACHE PATH
        "Directory for the runnable Windows build")
    set(deployment_image "${PROJECT_BINARY_DIR}/deploy/$<CONFIG>/image")
    add_custom_target(MedleyStewDeploy ALL
        COMMAND "${CMAKE_COMMAND}" --install "${PROJECT_BINARY_DIR}"
            --config "$<CONFIG>" --prefix "${deployment_image}"
        COMMAND "${CMAKE_COMMAND}" "-DSTAGE=${deployment_image}" "-DDESTINATION=${MEDLEYSTEW_RUN_DIR}"
            -P "${PROJECT_SOURCE_DIR}/cmake/PublishWindowsBuild.cmake"
        DEPENDS MedleyStew
        COMMENT "Deploying MedleyStew to ${MEDLEYSTEW_RUN_DIR}"
        VERBATIM
    )
endif()
