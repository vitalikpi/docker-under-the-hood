cmake_minimum_required(VERSION 4.4)
project(mydocker C)

set(CMAKE_C_STANDARD 11)

add_executable(mydocker
        app/main.c)
