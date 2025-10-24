cmake_minimum_required(VERSION 3.12)
project(RS_Gateway_Backend)

# Set C++ standard
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Compiler flags
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -pthread -static-libgcc -static-libstdc++")

# Find Boost libraries
find_package(Boost REQUIRED COMPONENTS system filesystem)
find_package(OpenSSL REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(LIBSSH REQUIRED libssh)

# Include directories
include_directories(
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${Boost_INCLUDE_DIRS}
    ${OPENSSL_INCLUDE_DIR}
    ${LIBSSH_INCLUDE_DIRS}
)

# Source files
file(GLOB SOURCES "src/*.cpp")

# Executable
add_executable(rs_gateway ${SOURCES})

# Link libraries
target_link_libraries(rs_gateway
    ${Boost_LIBRARIES}
    ${OPENSSL_LIBRARIES}
    ${LIBSSH_LIBRARIES}
    pthread
    dl
)

# Copy config.json to build directory
configure_file(${CMAKE_CURRENT_SOURCE_DIR}/config.json 
               ${CMAKE_CURRENT_BINARY_DIR}/config.json COPYONLY)

# Copy config.json to binary directory
add_custom_command(TARGET rs_gateway POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy
    ${CMAKE_CURRENT_SOURCE_DIR}/config.json
    ${CMAKE_CURRENT_BINARY_DIR}/config.json
    COMMENT "Copying config.json to build directory"
)