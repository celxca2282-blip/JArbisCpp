# Модульные тесты JArbis C++ (без GUI и голоса)
add_executable(jarbis_tests
    test_main.cpp
    test_stt_text_utils.cpp
    test_confirmations.cpp
    test_performance_profiles.cpp
    test_string_utils.cpp
    test_voice_preset.cpp
    test_response_parser.cpp
    test_response_parser_close.cpp
    test_command_splitter.cpp
    test_session_memory.cpp
    test_browser.cpp
    test_app_resolver.cpp
    test_window_manager.cpp
    test_commands.cpp
    ${CMAKE_SOURCE_DIR}/src/ai/response_parser.cpp
    ${CMAKE_SOURCE_DIR}/src/commands/command_registry.cpp
    ${CMAKE_SOURCE_DIR}/src/commands/browser_controller.cpp
    ${CMAKE_SOURCE_DIR}/src/commands/window_manager.cpp
    ${CMAKE_SOURCE_DIR}/src/commands/keyboard_controller.cpp
    ${CMAKE_SOURCE_DIR}/src/commands/mouse_controller.cpp
    ${CMAKE_SOURCE_DIR}/src/commands/audio_mixer.cpp
    ${CMAKE_SOURCE_DIR}/src/core/command_splitter.cpp
    ${CMAKE_SOURCE_DIR}/src/core/session_memory.cpp
    ${CMAKE_SOURCE_DIR}/src/core/stt_text_utils.cpp
    ${CMAKE_SOURCE_DIR}/src/core/performance_profiles.cpp
    ${CMAKE_SOURCE_DIR}/src/commands/confirmations.cpp
    ${CMAKE_SOURCE_DIR}/src/voice/voice_preset_utils.cpp
    ${CMAKE_SOURCE_DIR}/src/commands/app_scanner.cpp
    ${CMAKE_SOURCE_DIR}/src/commands/app_resolver.cpp
    ${CMAKE_SOURCE_DIR}/src/util/string_utils.cpp
    ${CMAKE_SOURCE_DIR}/src/util/win_exec.cpp
    ${CMAKE_SOURCE_DIR}/src/util/logger.cpp
    ${CMAKE_SOURCE_DIR}/src/config.cpp
    ${CMAKE_SOURCE_DIR}/src/ai/personality_profiles.cpp
)

target_include_directories(jarbis_tests PRIVATE ${CMAKE_SOURCE_DIR}/include)

target_link_libraries(jarbis_tests PRIVATE
    nlohmann_json::nlohmann_json
    spdlog::spdlog
    shell32
    ole32
    propsys
    psapi
)

if(WIN32)
    target_compile_definitions(jarbis_tests PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
    if(MSVC)
        target_compile_options(jarbis_tests PRIVATE /W4 /utf-8)
    endif()
endif()

add_test(NAME jarbis_tests COMMAND jarbis_tests WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
