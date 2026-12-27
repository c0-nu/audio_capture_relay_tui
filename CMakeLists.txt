cmake_minimum_required(VERSION 3.16)
project(audio_capture_relay VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# 種別の指定が無ければ Release。空のままだと最適化なしになり、CPU 使用率が 2 倍近くになる。
# FORCE は、以前に空のまま作った build/ のキャッシュも直すため(指定済みの値は触らない)。
get_property(ACR_MULTI_CONFIG GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
if(NOT ACR_MULTI_CONFIG AND NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "ビルド種別" FORCE)
endif()

option(ACR_BUILD_APP "本体(PulseAudio / ncurses が要る)をビルドする" ON)
option(ACR_BUILD_TESTS "domain のテストをビルドする(本体とは独立)" OFF)

include(GNUInstallDirs)

find_package(Threads REQUIRED)

# domain/ … 純粋な計算。標準ライブラリ以外に依存しない。
# ここを独立したライブラリにしてあるから、PulseAudio も ncurses も無い環境で
# テストだけ回せる。この性質を壊さないこと。
set(DOMAIN_SOURCES
    src/domain/drift_control.cpp
    src/domain/error_log.cpp
    src/domain/level_meter.cpp
    src/domain/lissajous.cpp
    src/domain/meter_display.cpp
    src/domain/oscilloscope.cpp
    src/domain/output_mix.cpp
    src/domain/pan_scope.cpp
    src/domain/pane_kind.cpp
    src/domain/pane_set.cpp
    src/domain/pcm_ring.cpp
    src/domain/sample_history.cpp
    src/domain/screen_layout.cpp
    src/domain/braille_canvas.cpp
    src/domain/device_match.cpp
    src/domain/display_gain.cpp
    src/domain/spectrum.cpp
    src/domain/splice.cpp
    src/domain/text_util.cpp
    src/domain/view_kind.cpp
    src/domain/wave_history.cpp
    src/domain/waveform.cpp
)

# tiling/ … タイル型レイアウトの核(枠の木・矩形・保存形式)。acr にも依存しない。
# いずれ別リポジトリへ切り出す前提で、ここだけで閉じている(標準ライブラリだけ)。
add_library(tiling STATIC src/tiling/editor.cpp src/tiling/layout.cpp src/tiling/pointer.cpp)
target_include_directories(tiling PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_options(tiling PRIVATE -Wall -Wextra -Wpedantic)

add_library(acr_domain STATIC ${DOMAIN_SOURCES})
target_include_directories(acr_domain PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(acr_domain PUBLIC tiling Threads::Threads)
target_compile_options(acr_domain PRIVATE -Wall -Wextra -Wpedantic)

if(ACR_BUILD_APP)
    find_package(PkgConfig REQUIRED)

    pkg_check_modules(PULSE REQUIRED IMPORTED_TARGET
        libpulse
        libpulse-simple
    )

    pkg_check_modules(NCURSESW REQUIRED IMPORTED_TARGET ncursesw)

    # 任意。あれば rtkit へリアルタイム優先度を頼む。無くても動く(負荷中に途切れやすくなるだけ)。
    pkg_check_modules(DBUS IMPORTED_TARGET dbus-1)

    # adapters/ … 副作用(PulseAudio / ncurses / 標準出力)
    set(ADAPTER_SOURCES
        src/adapters/plain_status.cpp
        src/adapters/pulse_capture.cpp
        src/adapters/pulse_playback.cpp
        src/adapters/pulse_device_lister.cpp
        src/adapters/realtime.cpp
        src/adapters/layout_store.cpp
        src/adapters/tui_ncurses.cpp
    )

    # app/ … CLI と組み立て
    set(APP_SOURCES
        src/app/options.cpp
        src/app/signal_handling.cpp
        src/app/device_cli.cpp
    )

    add_executable(audio_capture_relay
        src/main.cpp
        ${ADAPTER_SOURCES}
        ${APP_SOURCES}
    )

    target_link_libraries(audio_capture_relay PRIVATE
        acr_domain
        PkgConfig::PULSE
        PkgConfig::NCURSESW
    )

    if(DBUS_FOUND)
        target_link_libraries(audio_capture_relay PRIVATE PkgConfig::DBUS)
        target_compile_definitions(audio_capture_relay PRIVATE ACR_HAVE_DBUS)
    endif()

    target_compile_options(audio_capture_relay PRIVATE
        -Wall -Wextra -Wpedantic
    )

    # --version で出す文字列。生成ファイルを増やさずに済ませる。
    target_compile_definitions(audio_capture_relay PRIVATE
        ACR_VERSION="${PROJECT_VERSION}"
        NCURSES_WIDECHAR=1 # cchar_t を使う。ヘッダ任せだと libc の既定マクロ次第になる
    )

    # パッケージから入れられるように。prefix は cmake --install --prefix で変えられる。
    install(TARGETS audio_capture_relay RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
    install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/licenses/${PROJECT_NAME})
    install(FILES README.md README.ja.md DESTINATION ${CMAKE_INSTALL_DOCDIR})
endif()

if(ACR_BUILD_TESTS)
    # システムに入っていれば使い、無ければ取ってくる。
    find_package(Catch2 3 QUIET)
    if(NOT Catch2_FOUND)
        include(FetchContent)
        FetchContent_Declare(
            Catch2
            GIT_REPOSITORY https://github.com/catchorg/Catch2.git
            GIT_TAG v3.7.1
        )
        FetchContent_MakeAvailable(Catch2)
        list(APPEND CMAKE_MODULE_PATH ${Catch2_SOURCE_DIR}/extras)
    endif()

    add_executable(acr_tests
        tests/test_capture_wait.cpp
        tests/test_drift_control.cpp
        tests/test_error_log.cpp
        tests/test_level_meter.cpp
        tests/test_lissajous.cpp
        tests/test_meter_display.cpp
        tests/test_oscilloscope.cpp
        tests/test_output_mix.cpp
        tests/test_pan_scope.cpp
        tests/test_pane_set.cpp
        tests/test_pcm_ring.cpp
        tests/test_sample_history.cpp
        tests/test_screen_layout.cpp
        tests/test_device_match.cpp
        tests/test_display_gain.cpp
        tests/test_spectrum.cpp
        tests/test_splice.cpp
        tests/test_text_util.cpp
        tests/test_view_kind.cpp
        tests/test_waveform.cpp
    )

    target_link_libraries(acr_tests PRIVATE acr_domain Catch2::Catch2WithMain)
    target_compile_options(acr_tests PRIVATE -Wall -Wextra -Wpedantic)

    # tiling は acr と別のテスト。切り出すときにそのまま持っていける。
    add_executable(tiling_tests tests/tiling/test_editor.cpp tests/tiling/test_layout.cpp tests/tiling/test_pointer.cpp)
    target_link_libraries(tiling_tests PRIVATE tiling Catch2::Catch2WithMain)
    target_compile_options(tiling_tests PRIVATE -Wall -Wextra -Wpedantic)

    include(CTest)
    include(Catch)
    catch_discover_tests(acr_tests)
    catch_discover_tests(tiling_tests)
endif()
