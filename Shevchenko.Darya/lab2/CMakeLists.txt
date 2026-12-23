cmake_minimum_required(VERSION 3.16)
project(lab2_chat CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)

add_compile_options(-Wall -Werror)

find_package(Qt6 COMPONENTS Widgets QUIET)
if(NOT Qt6_FOUND)
    find_package(Qt5 COMPONENTS Widgets REQUIRED)
    set(QT_WIDGETS Qt5::Widgets)
else()
    set(QT_WIDGETS Qt6::Widgets)
endif()

add_library(chat_core STATIC
    src/packet.cpp
    src/host_window.cpp
    src/client_window.cpp
    include/host_window.h
    include/client_window.h
    include/packet.h
    include/ipc_link.h
)
target_include_directories(chat_core PUBLIC include)
target_link_libraries(chat_core PUBLIC ${QT_WIDGETS})

# Автоматически подхватываем все conn_*.cpp
file(GLOB CONN_SOURCES CONFIGURE_DEPENDS src/conn_*.cpp)
foreach(conn_source IN LISTS CONN_SOURCES)
    get_filename_component(code ${conn_source} NAME_WE)
    string(REGEX REPLACE "^conn_" "" code ${code})

    add_executable(host_${code} src/host.cpp ${conn_source})
    target_link_libraries(host_${code} PRIVATE chat_core)
    set_target_properties(host_${code} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR})
endforeach()
