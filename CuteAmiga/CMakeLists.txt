cmake_minimum_required(VERSION 3.16)
project(CuteAmiga)

# Dear ImGui (submodule) : core + SDL3 platform and SDL_Renderer backends
set(IMGUI_DIR ${CMAKE_CURRENT_LIST_DIR}/../imgui)
add_library(imgui STATIC
   ${IMGUI_DIR}/imgui.cpp
   ${IMGUI_DIR}/imgui_demo.cpp
   ${IMGUI_DIR}/imgui_draw.cpp
   ${IMGUI_DIR}/imgui_tables.cpp
   ${IMGUI_DIR}/imgui_widgets.cpp
   ${IMGUI_DIR}/misc/cpp/imgui_stdlib.cpp
   ${IMGUI_DIR}/backends/imgui_impl_sdl3.cpp
   ${IMGUI_DIR}/backends/imgui_impl_sdlrenderer3.cpp
)
target_include_directories(imgui PUBLIC ${IMGUI_DIR} ${IMGUI_DIR}/backends ${IMGUI_DIR}/misc/cpp)
target_link_libraries(imgui PUBLIC SDL3::SDL3-static)

file( GLOB SRCS "*.cpp" )
file( GLOB HEADERS "*.h" )

if(WIN32)
  add_definitions(-DWIN32 )
endif()

add_executable (CuteAmiga WIN32 ${SRCS} ${HEADERS})

target_include_directories(CuteAmiga PRIVATE ${CMAKE_CURRENT_LIST_DIR} ${CMAKE_CURRENT_LIST_DIR}/../Sources)
target_compile_features(CuteAmiga PRIVATE cxx_std_17)

target_link_libraries(CuteAmiga OpenAL imgui AmigaCore)

# Make CuteAmiga.exe runnable from the build directory : OpenAL dll next to it
if(WIN32)
  add_custom_command(TARGET CuteAmiga POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:OpenAL> $<TARGET_FILE_DIR:CuteAmiga>
    COMMENT "Copying OpenAL next to CuteAmiga"
  )
  # Kickstart ROMs (not in the repository) : copied if found
  set(KICKSTART_DIR "${CMAKE_SOURCE_DIR}/../02 - ROMS" CACHE PATH "Folder containing the Kickstart ROM images")
  file(GLOB_RECURSE KICKSTART_ROMS "${KICKSTART_DIR}/*.rom")
  if(KICKSTART_ROMS)
    add_custom_command(TARGET CuteAmiga POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different ${KICKSTART_ROMS} $<TARGET_FILE_DIR:CuteAmiga>
      COMMENT "Copying Kickstart ROMs next to CuteAmiga"
    )
  else()
    message(STATUS "No Kickstart ROM found in ${KICKSTART_DIR} (set KICKSTART_DIR)")
  endif()
endif()
