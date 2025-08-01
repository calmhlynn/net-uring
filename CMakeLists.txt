cmake_minimum_required(VERSION 3.10)
project(io_uring_server C)


find_library(LIBURING_LIBRARY uring)

if(LIBURING_LIBRARY)
    message(STATUS "Found liburing: ${LIBURING_LIBRARY}")
else()
    message(FATAL_ERROR "liburing not found. Please install liburing development package.")
endif()

add_executable(uring_server uring_server.c)
target_link_libraries(uring_server PRIVATE ${LIBURING_LIBRARY})

