cmake_minimum_required(VERSION 3.20)
project(lab04_station LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    add_compile_options(/W4 /utf-8)
else()
    add_compile_options(-Wall -Wextra)
endif()

find_package(Threads REQUIRED)

add_executable(station main.cpp station.cpp journal.cpp spawn.cpp check.cpp)

# Убираем find_package(Boost ...) и Boost::headers
# Оставляем только прямой путь к заголовкам
target_include_directories(station PRIVATE "D:/boost_1_82_0")

target_link_libraries(station PRIVATE Threads::Threads)

# shm_open на Linux со старой glibc живёт в librt.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_link_libraries(station PRIVATE rt)
endif()