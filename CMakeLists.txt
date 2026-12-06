cmake_minimum_required(VERSION 4.2)
project(mydocker C)

set(CMAKE_C_STANDARD 11)

find_package(CURL REQUIRED)

add_executable(mydocker
        app/main.c lib/cjson/cJSON.c
        app/hub.h
        app/http.h
        app/guard.h
        app/http.h)

target_link_libraries(mydocker PRIVATE CURL::libcurl)