cmake_minimum_required(VERSION 3.12)
project(RS_Gateway_Backend)

# C++ стандарт
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Флаги компилятора (как в проекте)
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -pthread -static-libgcc -static-libstdc++")

# Зависимости
find_package(Boost REQUIRED COMPONENTS system filesystem)
find_package(OpenSSL REQUIRED)

# ВАЖНО: libssh и pkg-config убраны, т.к. SFTP/FTP/EAP/NetworkSecurity исключены из сборки

# Инклуды
include_directories(
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${Boost_INCLUDE_DIRS}
    ${OPENSSL_INCLUDE_DIR}
)

# Явно перечисляем исходники, чтобы исключить EapStatusChecker/FtpClient/SftpClient/NetworkSecurityHandler
add_executable(rs_gateway
    src/AuthHandler.cpp
    src/Logger.cpp
    src/Router.cpp
    src/Server.cpp
    src/SettingsHandler.cpp
    src/WebSocketClient.cpp
    src/bcrypt.cpp
    src/main.cpp
)

# Линки
target_link_libraries(rs_gateway
    ${Boost_LIBRARIES}
    ${OPENSSL_LIBRARIES}
    pthread
    dl
)

# Копирование config.json в build
configure_file(${CMAKE_CURRENT_SOURCE_DIR}/config.json 
               ${CMAKE_CURRENT_BINARY_DIR}/config.json COPYONLY)

add_custom_command(TARGET rs_gateway POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy
    ${CMAKE_CURRENT_SOURCE_DIR}/config.json
    ${CMAKE_CURRENT_BINARY_DIR}/config.json
    COMMENT "Copying config.json to build directory"
)
