cmake_minimum_required(VERSION 3.20)
project(JArbisCpp VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(MSVC)
    add_compile_options(/W4 /utf-8)
else()
    add_compile_options(-Wall -Wextra)
endif()

include(FetchContent)

FetchContent_Declare(
    json
    URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_Declare(
    spdlog
    GIT_REPOSITORY https://github.com/gabime/spdlog.git
    GIT_TAG v1.14.1
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(json spdlog)

option(JARBIS_NATIVE_VOICE "Нативный голос: whisper.cpp + Piper + Vosk (без Python)" ON)
option(JARBIS_WHISPER_CUDA "Сборка whisper.cpp с CUDA (NVIDIA GPU)" OFF)

if(JARBIS_WHISPER_CUDA)
    set(GGML_CUDA ON CACHE BOOL "" FORCE)
    message(STATUS "JArbis: whisper.cpp с CUDA (GGML_CUDA=ON)")
endif()

set(JARBIS_SOURCES
    src/main.cpp
    src/config.cpp
    src/util/logger.cpp
    src/util/string_utils.cpp
    src/util/win_exec.cpp
    src/ai/llm_client.cpp
    src/ai/response_parser.cpp
    src/ai/memory_module.cpp
    src/ai/search_module.cpp
    src/ai/personality_profiles.cpp
    src/ai/shard_hard_responder.cpp
    src/ai/ollama_client.cpp
    src/commands/skills.cpp
    src/commands/command_registry.cpp
    src/commands/app_scanner.cpp
    src/commands/app_resolver.cpp
    src/commands/user_apps_store.cpp
    src/commands/confirmations.cpp
    src/commands/scenario_store.cpp
    src/commands/scenario_runner.cpp
    src/commands/commands_module.cpp
    src/commands/browser_controller.cpp
    src/commands/window_manager.cpp
    src/commands/keyboard_controller.cpp
    src/commands/mouse_controller.cpp
    src/commands/audio_mixer.cpp
    src/commands/game_scanner.cpp
    src/core/performance_profiles.cpp
    src/core/assistant_engine.cpp
    src/core/event_bus.cpp
    src/core/stt_text_utils.cpp
    src/core/command_splitter.cpp
    src/core/session_memory.cpp
    src/core/core_server.cpp
    src/core/gui_engine.cpp
    src/gui/gui_app.cpp
    src/gui/gui_dialogs.cpp
    src/gui/gui_hud_bg.cpp
    src/gui/gui_theme_ctrl.cpp
    src/gui/gui_tray_icon.cpp
    src/gui/hud_paint.cpp
    src/voice/voice_bridge.cpp
    src/voice/voice_preset_utils.cpp
)

if(JARBIS_NATIVE_VOICE)
    list(APPEND JARBIS_SOURCES
        src/voice/native/audio_capture.cpp
        src/voice/native/whisper_stt.cpp
        src/voice/native/piper_tts.cpp
        src/voice/native/sapi_tts.cpp
        src/voice/native/vosk_wake.cpp
        src/voice/native/native_voice.cpp
    )

    set(WHISPER_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(WHISPER_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(WHISPER_BUILD_SERVER OFF CACHE BOOL "" FORCE)
    set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)

    FetchContent_Declare(
        whisper_cpp
        GIT_REPOSITORY https://github.com/ggml-org/whisper.cpp.git
        GIT_TAG v1.7.6
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(whisper_cpp)
endif()

add_executable(jarbis ${JARBIS_SOURCES})

target_include_directories(jarbis PRIVATE include)

target_link_libraries(jarbis PRIVATE
    nlohmann_json::nlohmann_json
    spdlog::spdlog
    winhttp
    shell32
    ole32
    propsys
    psapi
    gdiplus
    comctl32
    winmm
    ws2_32
)

if(JARBIS_NATIVE_VOICE)
    target_compile_definitions(jarbis PRIVATE JARBIS_NATIVE_VOICE=1)
    target_include_directories(jarbis PRIVATE ${whisper_cpp_SOURCE_DIR}/include)
    target_link_libraries(jarbis PRIVATE whisper)
endif()

if(WIN32)
    target_compile_definitions(jarbis PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

# Копируем scripts рядом с exe для голосового моста
add_custom_command(TARGET jarbis POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_SOURCE_DIR}/scripts"
        "$<TARGET_FILE_DIR:jarbis>/scripts"
    COMMENT "Копирование scripts/ рядом с jarbis.exe"
)

if(EXISTS "${CMAKE_SOURCE_DIR}/third_party")
    add_custom_command(TARGET jarbis POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_SOURCE_DIR}/third_party"
            "$<TARGET_FILE_DIR:jarbis>/third_party"
        COMMENT "Копирование third_party/ (Piper, Vosk)"
    )
endif()

install(TARGETS jarbis RUNTIME DESTINATION bin)

option(JARBIS_BUILD_TESTS "Сборка модульных тестов jarbis_tests" ON)
if(JARBIS_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
