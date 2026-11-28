cmake_minimum_required(VERSION 3.16)

project(http_from_scratch LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
include(CTest)

# Muduo 源码目录和安装目录都可以用 -DMUDUO_ROOT=... 指定。
set(MUDUO_ROOT "$ENV{HOME}/projects_ai/muduo" CACHE PATH "Muduo directory")
find_path(MUDUO_INCLUDE_DIR muduo/net/EventLoop.h HINTS "${MUDUO_ROOT}" "${MUDUO_ROOT}/include")
find_library(MUDUO_NET_LIBRARY muduo_net HINTS "${MUDUO_ROOT}/build/lib" "${MUDUO_ROOT}/lib")
find_library(MUDUO_BASE_LIBRARY muduo_base HINTS "${MUDUO_ROOT}/build/lib" "${MUDUO_ROOT}/lib")
if(NOT MUDUO_INCLUDE_DIR OR NOT MUDUO_NET_LIBRARY OR NOT MUDUO_BASE_LIBRARY)
    message(FATAL_ERROR "请先构建 Muduo，或通过 -DMUDUO_ROOT 指定已构建的路径")
endif()

# 数据库与应用层依赖。
find_package(Threads REQUIRED)
find_package(OpenSSL REQUIRED)
find_package(CURL 7.85 REQUIRED)
find_package(nlohmann_json 3.10 REQUIRED)
find_path(MYSQLCPP_INCLUDE_DIR mysql_driver.h)
set(ONNXRUNTIME_ROOT "${PROJECT_SOURCE_DIR}/build/deps/onnxruntime-1.23.2" CACHE PATH "ONNX Runtime directory")
find_path(ONNXRUNTIME_INCLUDE_DIR onnxruntime_cxx_api.h HINTS "${ONNXRUNTIME_ROOT}/include")
find_library(ONNXRUNTIME_LIBRARY onnxruntime HINTS "${ONNXRUNTIME_ROOT}/lib")
if(NOT ONNXRUNTIME_INCLUDE_DIR OR NOT ONNXRUNTIME_LIBRARY)
    message(FATAL_ERROR "运行 bash scripts/fetch_onnxruntime.sh，或通过 -DONNXRUNTIME_ROOT 设置 ONNX Runtime 路径")
endif()
find_path(OPENCV_INCLUDE_DIR opencv2/dnn.hpp PATH_SUFFIXES opencv4)
find_library(MYSQLCPP_LIBRARY mysqlcppconn)
find_library(ARGON2_LIBRARY argon2)
find_library(HIREDIS_LIBRARY hiredis)
find_library(RABBITMQ_LIBRARY rabbitmq)
find_library(OPENCV_DNN_LIBRARY opencv_dnn)
find_library(OPENCV_IMGCODECS_LIBRARY opencv_imgcodecs)
find_library(OPENCV_IMGPROC_LIBRARY opencv_imgproc)
find_library(OPENCV_CORE_LIBRARY opencv_core)
if(NOT MYSQLCPP_INCLUDE_DIR OR NOT MYSQLCPP_LIBRARY)
    message(FATAL_ERROR "请安装 MySQL Connector/C++ 的开发包 libmysqlcppconn-dev")
endif()
if(NOT ARGON2_LIBRARY OR NOT HIREDIS_LIBRARY OR NOT RABBITMQ_LIBRARY)
    message(FATAL_ERROR "请检查 libargon2-dev、libhiredis-dev 和 librabbitmq-dev")
endif()
if(NOT OPENCV_INCLUDE_DIR OR NOT OPENCV_DNN_LIBRARY OR NOT OPENCV_IMGCODECS_LIBRARY
   OR NOT OPENCV_IMGPROC_LIBRARY OR NOT OPENCV_CORE_LIBRARY)
    message(FATAL_ERROR "请安装 OpenCV 的 core、dnn、imgproc 和 imgcodecs 开发包")
endif()

# 主程序和测试共用的原有源码。
set(HTTP_SOURCES
    "${PROJECT_SOURCE_DIR}/src/http/HttpServer.cpp"
    "${PROJECT_SOURCE_DIR}/src/http/HttpTcpListener.cpp"
    "${PROJECT_SOURCE_DIR}/src/http/SslConnection.cpp"
    "${PROJECT_SOURCE_DIR}/src/http/SslContext.cpp"
    "${PROJECT_SOURCE_DIR}/src/http/HttpRequest.cpp"
    "${PROJECT_SOURCE_DIR}/src/http/HttpResponse.cpp"
    "${PROJECT_SOURCE_DIR}/src/http/HttpContext.cpp"
    "${PROJECT_SOURCE_DIR}/src/router/Router.cpp"
    "${PROJECT_SOURCE_DIR}/src/middleware/MiddlewareChain.cpp"
    "${PROJECT_SOURCE_DIR}/src/session/Session.cpp"
    "${PROJECT_SOURCE_DIR}/src/session/SessionStorage.cpp"
    "${PROJECT_SOURCE_DIR}/src/session/SessionManager.cpp"
)
set(DB_SOURCES
    "${PROJECT_SOURCE_DIR}/src/db/DbConnection.cpp"
    "${PROJECT_SOURCE_DIR}/src/db/DbConnectionPool.cpp"
)
set(MUDUO_LIBRARIES "${MUDUO_NET_LIBRARY}" "${MUDUO_BASE_LIBRARY}" Threads::Threads)

add_executable(tcp_server
    src/main.cpp
    ${HTTP_SOURCES}
    ${DB_SOURCES}
    src/app/ChatRoutes.cpp
    src/app/AccountRoutes.cpp
    src/app/ApiPolicy.cpp
    src/app/Application.cpp
    src/app/DemoRoutes.cpp
    src/app/MediaRoutes.cpp
    src/app/OperationsRoutes.cpp
    src/app/Settings.cpp
    src/app/ShutdownSignals.cpp
    src/app/WebRoutes.cpp
    src/ai/ModelClient.cpp
    src/ai/ToolRegistry.cpp
    src/media/ImageClassifier.cpp
    src/media/SpeechClient.cpp
    src/queue/ChatOutbox.cpp
    src/redis/Redis.cpp
)
target_include_directories(tcp_server PRIVATE include src)
target_include_directories(tcp_server SYSTEM PRIVATE
    "${MUDUO_INCLUDE_DIR}" "${MYSQLCPP_INCLUDE_DIR}" "${OPENCV_INCLUDE_DIR}" "${ONNXRUNTIME_INCLUDE_DIR}"
)
target_link_libraries(tcp_server PRIVATE
    ${MUDUO_LIBRARIES}
    "${MYSQLCPP_LIBRARY}"
    OpenSSL::SSL
    OpenSSL::Crypto
    CURL::libcurl
    nlohmann_json::nlohmann_json
    "${ARGON2_LIBRARY}"
    "${HIREDIS_LIBRARY}"
    "${RABBITMQ_LIBRARY}"
    "${ONNXRUNTIME_LIBRARY}"
    "${OPENCV_DNN_LIBRARY}" "${OPENCV_IMGCODECS_LIBRARY}"
    "${OPENCV_IMGPROC_LIBRARY}" "${OPENCV_CORE_LIBRARY}"
)
target_compile_options(tcp_server PRIVATE -Wall -Wextra -Wpedantic)
if(EXISTS "${PROJECT_SOURCE_DIR}/frontend/dist/index.html")
    set(STUDY_WEB_DIR "${PROJECT_SOURCE_DIR}/frontend/dist")
else()
    set(STUDY_WEB_DIR "${PROJECT_SOURCE_DIR}/web")
endif()
target_compile_definitions(tcp_server PRIVATE STUDY_WEB_ROOT="${STUDY_WEB_DIR}")

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()

set_target_properties(tcp_server PROPERTIES INSTALL_RPATH "$ORIGIN/../lib")
install(TARGETS tcp_server RUNTIME DESTINATION bin)
get_filename_component(ONNXRUNTIME_LIB_DIR "${ONNXRUNTIME_LIBRARY}" DIRECTORY)
install(FILES "${ONNXRUNTIME_LIB_DIR}/libonnxruntime.so.1" "${ONNXRUNTIME_LIBRARY}" DESTINATION lib)
install(FILES "${ONNXRUNTIME_LIB_DIR}/libonnxruntime_providers_shared.so" DESTINATION lib OPTIONAL)
install(DIRECTORY "${ONNXRUNTIME_ROOT}/licenses/" DESTINATION share/http-study/licenses/onnxruntime OPTIONAL)
install(DIRECTORY "${STUDY_WEB_DIR}/" DESTINATION share/http-study/web)
install(DIRECTORY sql/ DESTINATION share/http-study/sql)
