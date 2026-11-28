add_executable(http_test_server ../http_test_server.cpp "${PROJECT_SOURCE_DIR}/src/app/ShutdownSignals.cpp")
target_include_directories(http_test_server PRIVATE "${PROJECT_SOURCE_DIR}/src")
target_link_libraries(http_test_server PRIVATE test_http_support)
target_compile_options(http_test_server PRIVATE -Wall -Wextra -Wpedantic)

function(add_integration_test name script server labels timeout)
    add_test(NAME ${name}
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/${script}"
                $<TARGET_FILE:${server}> ${ARGN})
    set_tests_properties(${name} PROPERTIES LABELS "${labels}" TIMEOUT ${timeout} SKIP_RETURN_CODE 77)
endfunction()

add_integration_test(http_workers test_http_workers.py http_test_server http 25)
add_integration_test(http_persistence test_http_persistence.py http_test_server http 25)
add_integration_test(study_app_mysql test_study_app.py tcp_server "mysql;http" 45)
add_integration_test(study_model_mock test_model_chat.py tcp_server "mysql;http;ai" 45)
add_integration_test(study_models test_features.py tcp_server "mysql;models" 85 models)
add_integration_test(study_media test_features.py tcp_server "mysql;media" 85 media)
add_integration_test(study_redis test_features.py tcp_server "mysql;redis" 85 redis)
add_integration_test(study_mq test_features.py tcp_server "mysql;mq" 85 mq)
add_integration_test(study_sse test_sse.py tcp_server "mysql;http;ai" 30)
add_integration_test(study_https test_tls.py tcp_server "mysql;http;tls" 30)

add_integration_test(study_native_https test_tls.py tcp_server "mysql;http;tls" 30 native)
