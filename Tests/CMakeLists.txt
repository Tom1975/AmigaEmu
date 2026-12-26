cmake_minimum_required(VERSION 3.16)

project(Tests)

include_directories( ${gtest_SOURCE_DIR}/include ${gtest_SOURCE_DIR} ${AmigaCore})

set(CompilerFlags
        CMAKE_CXX_FLAGS
        CMAKE_CXX_FLAGS_DEBUG
        CMAKE_CXX_FLAGS_RELEASE
        CMAKE_C_FLAGS
        CMAKE_C_FLAGS_DEBUG
        CMAKE_C_FLAGS_RELEASE
        CMAKE_CXX_FLAGS_RELWITHDEBINFO
		_SILENCE_TR1_NAMESPACE_DEPRECATION_WARNING 
        )

set(SRCS
	test_68k.cpp
	test_bus.cpp
	test_disk.cpp
	test_drive.cpp
	test_drive_sound.cpp
	test_ports.cpp
	test_rom.cpp
	test_div_int.cpp
	test_copper.cpp
	test_bitplanes.cpp
	test_blitter.cpp
	test_audio.cpp
	test_audio_output.cpp
	test_cia.cpp
	test_keyboard.cpp
	test_keyboard_layout.cpp
	test_sprites.cpp
	test_collisions.cpp
	test_playfield.cpp
	test_snapshot.cpp
	test_speed.cpp
	test_memory.cpp
	test_add.cpp
	test_addressing_modes.cpp
	test_cmp.cpp
	test_cpu_reference.cpp
	test_lea.cpp
	test_move.cpp
	TestEngineCpu.cpp
	)

set(HEADERS
	TestEngineCpu.h
	DisplayRig.h
)

add_executable( Tests   ${SRCS} ${HEADERS} )
include_directories(${CMAKE_CURRENT_LIST_DIR}/../Sources )

# Link test executable against gtest & gtest_main
target_include_directories( Tests PUBLIC ${CMAKE_CURRENT_LIST_DIR}/../Sources )
target_link_libraries(Tests gtest gtest_main AmigaCore )

add_test( NAME Tests COMMAND Tests)

target_compile_features(Tests PRIVATE cxx_std_17)

set ( CMAKE_CXX_FLAGS_DEBUG ${CMAKE_CXX_FLAGS_DEBUG} )

if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
	target_link_libraries ( Tests  m stdc++fs )
endif()

