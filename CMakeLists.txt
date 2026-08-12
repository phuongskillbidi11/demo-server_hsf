cmake_minimum_required(VERSION 3.15)
project(demo_card_server CXX C)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Threads REQUIRED)

set(ENABLE_SSL_SUPPORT OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(BUILD_STATIC_LIBS ON CACHE BOOL "" FORCE)
add_subdirectory(backend/third_party/rabbitmq-c)

# --- SQLite3 ---
# On macOS the CommandLineTools/Xcode SDK ships sqlite3.h + a linkable stub
# for the system libsqlite3.dylib. On Linux, use the system dev package
# (libsqlite3-dev) which provides both via find_path/find_library below.
# Windows has no standard system package, so fall back to the vendored
# amalgamation sources in backend/third_party/sqlite3.
find_path(SQLITE3_INCLUDE_DIR sqlite3.h)
find_library(SQLITE3_LIBRARY NAMES sqlite3)

set(SQLITE3_AMALGAMATION "${CMAKE_SOURCE_DIR}/backend/third_party/sqlite3/sqlite3.c")

if((NOT SQLITE3_INCLUDE_DIR OR NOT SQLITE3_LIBRARY) AND NOT EXISTS "${SQLITE3_AMALGAMATION}")
    message(FATAL_ERROR "sqlite3.h / libsqlite3 not found. Install libsqlite3-dev (Linux) or the Xcode Command Line Tools (macOS).")
endif()

file(GLOB_RECURSE SERVER_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_SOURCE_DIR}/backend/*.cpp"
)

if(NOT SQLITE3_INCLUDE_DIR OR NOT SQLITE3_LIBRARY)
    list(APPEND SERVER_SOURCES "${SQLITE3_AMALGAMATION}")
endif()

add_executable(demo_card_server ${SERVER_SOURCES})

target_include_directories(demo_card_server PRIVATE
    "${CMAKE_SOURCE_DIR}/backend"
    "${CMAKE_SOURCE_DIR}/backend/third_party"
)

if(SQLITE3_INCLUDE_DIR AND SQLITE3_LIBRARY)
    target_include_directories(demo_card_server PRIVATE "${SQLITE3_INCLUDE_DIR}")
else()
    target_include_directories(demo_card_server PRIVATE "${CMAKE_SOURCE_DIR}/backend/third_party/sqlite3")
endif()

target_link_libraries(demo_card_server PRIVATE
    Threads::Threads
    rabbitmq::rabbitmq-static
)

if(SQLITE3_INCLUDE_DIR AND SQLITE3_LIBRARY)
    target_link_libraries(demo_card_server PRIVATE "${SQLITE3_LIBRARY}")
endif()

if(WIN32)
    target_link_libraries(demo_card_server PRIVATE ws2_32)
endif()

target_compile_definitions(demo_card_server PRIVATE
    CPPHTTPLIB_THREAD_POOL_COUNT=8
)

# Copy runtime assets (frontend, config, database dir) next to the binary
add_custom_command(TARGET demo_card_server POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_SOURCE_DIR}/frontend" "$<TARGET_FILE_DIR:demo_card_server>/frontend"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_SOURCE_DIR}/config" "$<TARGET_FILE_DIR:demo_card_server>/config"
    COMMAND ${CMAKE_COMMAND} -E make_directory
        "$<TARGET_FILE_DIR:demo_card_server>/database"
)
