cmake_minimum_required(VERSION 3.21)
project(Qtdlp VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Network LinguistTools)

set(TS_FILES
    i18n/qtdlp_en.ts
    i18n/qtdlp_ja.ts
)

set(SOURCES
    src/main.cpp
    src/mainwindow.cpp
    src/downloadworker.cpp
    src/taskmanager.cpp
    src/channelmonitor.cpp
)

set(MOC_HEADERS
    src/mainwindow.h
    src/downloadworker.h
    src/taskmanager.h
    src/channelmonitor.h
)

qt6_wrap_cpp(MOC_SOURCES ${MOC_HEADERS})
qt_add_resources(QRC_SOURCES resources/resources.qrc)

qt_add_executable(Qtdlp WIN32 ${SOURCES} ${MOC_SOURCES} ${QRC_SOURCES})

qt_add_translations(Qtdlp TS_FILES ${TS_FILES})

target_include_directories(Qtdlp PRIVATE src)
target_link_libraries(Qtdlp PRIVATE Qt6::Widgets Qt6::Network)
