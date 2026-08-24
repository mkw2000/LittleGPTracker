set(PIGGY_HOST_CORE_SOURCES
    ${CMAKE_SOURCE_DIR}/sources/Externals/Compression/lz.c
    src/core/CommandState.cpp
    src/core/HostTransport.cpp
    src/core/InstrumentEffects.cpp
    src/core/PartLauncher.cpp
    src/core/PartProgram.cpp
    src/core/PhraseState.cpp
    src/core/ProjectEngine.cpp
    src/core/SampleEditorState.cpp
    src/core/SampleVoice.cpp
    src/core/TablePlayback.cpp
    src/core/TrackEffects.cpp
    src/core/WavSample.cpp
    src/project/ProjectCodec.cpp
    src/project/PartCompiler.cpp
    src/project/ProjectRuntime.cpp
    src/project/ProjectSequencer.cpp
    src/project/ProjectSnapshot.cpp)

find_package(LibXml2 REQUIRED)
add_library(piggy_host_core STATIC ${PIGGY_HOST_CORE_SOURCES})
target_include_directories(piggy_host_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_SOURCE_DIR}/sources")
target_link_libraries(piggy_host_core PUBLIC LibXml2::LibXml2)
target_compile_features(piggy_host_core PUBLIC cxx_std_17)

if(PIGGY_BUILD_PLUGIN)
    set(PIGGY_UI_SOURCES src/PiggyUI.cpp)
    if(APPLE)
        list(APPEND PIGGY_UI_SOURCES src/platform/GamepadBridge.mm)
    else()
        list(APPEND PIGGY_UI_SOURCES src/platform/GamepadBridgeStub.cpp)
    endif()
    dpf_add_plugin(Piggy
        TARGETS vst3
        USE_FILE_BROWSER
        FILES_DSP
            src/PiggyPlugin.cpp
        FILES_UI
            ${PIGGY_UI_SOURCES})

    target_include_directories(Piggy PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
        "${CMAKE_SOURCE_DIR}/sources")
    target_link_libraries(Piggy PUBLIC piggy_host_core)
    if(APPLE)
        target_link_libraries(Piggy PUBLIC "-framework GameController")
    endif()

    if(APPLE)
        # DPF's generic bundle metadata carries DPF's identifier. Replace it
        # with Piggy's stable identity before signing so host recall never
        # depends on framework defaults.
        configure_file(
            "${CMAKE_CURRENT_SOURCE_DIR}/resources/Piggy-Info.plist"
            "${PROJECT_BINARY_DIR}/bin/Piggy.vst3/Contents/Info.plist"
            COPYONLY)
        add_custom_target(Piggy-vst3-sign ALL
            COMMAND codesign --force --deep --sign - --timestamp=none
                "${PROJECT_BINARY_DIR}/bin/Piggy.vst3"
            DEPENDS Piggy-vst3
            COMMENT "Ad-hoc signing Piggy.vst3 for local host validation")
    endif()
endif()

if(PIGGY_BUILD_TESTS)
    add_executable(piggy_host_core_tests
        tests/HostTransportTests.cpp
        tests/PhraseStateTests.cpp
        tests/ProjectSnapshotTests.cpp
        tests/SampleVoiceTests.cpp)
    target_sources(piggy_host_core_tests PRIVATE tests/WavSampleTests.cpp)
    target_sources(piggy_host_core_tests PRIVATE tests/CommandStateTests.cpp)
    target_sources(piggy_host_core_tests PRIVATE tests/TablePlaybackTests.cpp)
    target_sources(piggy_host_core_tests PRIVATE tests/TrackEffectsTests.cpp)
    target_sources(piggy_host_core_tests PRIVATE tests/InstrumentEffectsTests.cpp)
    target_sources(piggy_host_core_tests PRIVATE tests/ProjectCodecTests.cpp)
    target_sources(piggy_host_core_tests PRIVATE tests/PartCompilerTests.cpp)
    target_sources(piggy_host_core_tests PRIVATE tests/PartProgramTests.cpp)
    target_sources(piggy_host_core_tests PRIVATE tests/PartLauncherTests.cpp)
    target_sources(piggy_host_core_tests PRIVATE tests/SampleEditorStateTests.cpp)
    target_sources(piggy_host_core_tests PRIVATE tests/ProjectSequencerTests.cpp)
    target_sources(piggy_host_core_tests PRIVATE tests/ProjectEngineTests.cpp)
    target_link_libraries(piggy_host_core_tests PRIVATE piggy_host_core)
    target_compile_features(piggy_host_core_tests PRIVATE cxx_std_17)

    add_test(NAME piggy_host_core_tests COMMAND piggy_host_core_tests)
endif()
