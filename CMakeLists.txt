cmake_minimum_required(VERSION 3.16)

project(NSCalculator VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Widgets Concurrent Network Test)

option(NSCALCULATOR_DEPLOY_QT
       "Run windeployqt after building the Windows application"
       ${WIN32})

add_library(nscalc_core STATIC
    src/core/basecodec.cpp
    src/core/basecodec.h
    src/core/commandline.cpp
    src/core/commandline.h
    src/core/bigint.cpp
    src/core/bigint.h
    src/core/biguint.cpp
    src/core/biguint.h
    src/core/calculatorstate.cpp
    src/core/calculatorstate.h
    src/core/evaluator.cpp
    src/core/evaluator.h
    src/core/history.cpp
    src/core/history.h
    src/core/memory.cpp
    src/core/memory.h
    src/core/numbertheory.cpp
    src/core/numbertheory.h
    src/core/pasteparser.cpp
    src/core/pasteparser.h
    src/core/parser.cpp
    src/core/parser.h
    src/core/rational.cpp
    src/core/rational.h
    src/core/settings.cpp
    src/core/settings.h
    src/core/symbols.cpp
    src/core/symbols.h
    src/core/tokens.cpp
    src/core/tokens.h
    src/core/value.cpp
    src/core/value.h
    src/core/valuejson.cpp
    src/core/valuejson.h
)
target_include_directories(nscalc_core PUBLIC src src/core)
target_link_libraries(nscalc_core PUBLIC Qt6::Core)

add_executable(NSCalculator WIN32
    src/ui/main.cpp
    src/ui/mainwindow.cpp
    src/ui/mainwindow.h
    src/ui/expressionchipedit.h
    src/ui/fontfallback.h
    resources/app.qrc
    resources/app.ico
    resources/app.rc
)
target_include_directories(NSCalculator PRIVATE src/ui)
target_link_libraries(NSCalculator PRIVATE nscalc_core Qt6::Widgets
                                           Qt6::Concurrent Qt6::Network)

target_compile_definitions(NSCalculator PRIVATE
    NSCALCULATOR_VERSION="${PROJECT_VERSION}")

if(WIN32)
    target_link_libraries(NSCalculator PRIVATE advapi32)
    if(NSCALCULATOR_DEPLOY_QT)
        find_program(WINDEPLOYQT_EXECUTABLE
            NAMES windeployqt windeployqt6
            HINTS "${Qt6_DIR}/../../../bin")
        if(WINDEPLOYQT_EXECUTABLE)
            set(NSCALCULATOR_DEPLOY_DIR "${CMAKE_BINARY_DIR}/deploy")
            add_custom_command(TARGET NSCalculator POST_BUILD
                COMMAND "${CMAKE_COMMAND}" -E make_directory
                        "${NSCALCULATOR_DEPLOY_DIR}"
                COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                        "$<TARGET_FILE:NSCalculator>"
                        "${NSCALCULATOR_DEPLOY_DIR}/$<TARGET_FILE_NAME:NSCalculator>"
                COMMAND "${WINDEPLOYQT_EXECUTABLE}" --no-translations
                        --dir "${NSCALCULATOR_DEPLOY_DIR}"
                        "$<TARGET_FILE:NSCalculator>"
                COMMENT "Deploying Qt runtime with windeployqt"
                VERBATIM)
            install(DIRECTORY "${NSCALCULATOR_DEPLOY_DIR}/"
                    DESTINATION . OPTIONAL)
        else()
            message(WARNING
                "NSCALCULATOR_DEPLOY_QT is ON, but windeployqt was not found.")
        endif()
    endif()
endif()

set(nscalc_targets nscalc_core NSCalculator)
foreach(target IN LISTS nscalc_targets)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra)
    endif()
endforeach()

install(TARGETS NSCalculator RUNTIME DESTINATION .)
