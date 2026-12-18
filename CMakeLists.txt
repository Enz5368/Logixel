cmake_minimum_required(VERSION 3.24)
project(Logixel VERSION 0.1.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_AUTOMOC ON)
find_package(Qt6 6.8 REQUIRED COMPONENTS Quick Qml)
find_path(MLT_INCLUDE framework/mlt.h PATH_SUFFIXES include/mlt-7 REQUIRED)
find_library(MLT_LIB NAMES mlt-7 REQUIRED)
qt_add_executable(Logixel WIN32 src/main.cpp src/Editor.cpp src/Editor.h src/Project.cpp src/Workspace.cpp src/WorkspaceTest.cpp src/Effects.cpp src/SoundCatalog.cpp src/SoundCatalog.h)
# windeployqt scans ui/ during packaging. Avoid traversing the bundled SDK tree.
qt_policy(SET QTP0004 NEW)
qt_add_qml_module(Logixel
    URI LogixelUi
    VERSION 1.0
    RESOURCE_PREFIX "/"
    NO_RESOURCE_TARGET_PATH
    NO_IMPORT_SCAN
    NO_PLUGIN
    NO_GENERATE_QMLTYPES
    RESOURCES ui/reset.svg
    QML_FILES ui/EffectInspector.qml ui/SoundShelf.qml ui/Main.qml ui/Liquid.qml ui/Preferences.qml ui/Guard.qml
)
target_include_directories(Logixel PRIVATE "${MLT_INCLUDE}")
target_compile_definitions(Logixel PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(Logixel PRIVATE Qt6::Quick Qt6::Qml "${MLT_LIB}" winmm)
option(LOGIXEL_UI_TESTS "Enable mouse gesture integration tests" OFF)
if(LOGIXEL_UI_TESTS)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    target_compile_definitions(Logixel PRIVATE LOGIXEL_UI_TESTS)
    target_link_libraries(Logixel PRIVATE Qt6::Test)
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/Logixel.rc" AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/icone-logixel-berserk.ico")
    enable_language(RC)
    target_sources(Logixel PRIVATE Logixel.rc)
endif()
