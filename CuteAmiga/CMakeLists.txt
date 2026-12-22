cmake_minimum_required(VERSION 3.8)
project(CuteAmiga)

# Find includes in the build directories
set(CMAKE_INCLUDE_CURRENT_DIR ON)

# Turn on automatic invocation of the MOC
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

include_directories( ${AmigaCore} )

# Qt6 if available, Qt5 otherwise
find_package(QT NAMES Qt6 Qt5 COMPONENTS Widgets REQUIRED)
find_package(Qt${QT_VERSION_MAJOR} COMPONENTS Core Widgets REQUIRED)
set(QtPrefix Qt${QT_VERSION_MAJOR})

if(WIN32 AND TARGET ${QtPrefix}::qmake AND NOT TARGET ${QtPrefix}::windeployqt)
    get_target_property(_qt5_qmake_location ${QtPrefix}::qmake IMPORTED_LOCATION)

    execute_process(
        COMMAND "${_qt5_qmake_location}" -query QT_INSTALL_PREFIX
        RESULT_VARIABLE return_code
        OUTPUT_VARIABLE qt5_install_prefix
        OUTPUT_STRIP_TRAILING_WHITESPACE
    )

    set(imported_location "${qt5_install_prefix}/bin/windeployqt.exe")

    if(EXISTS ${imported_location})
        add_executable(${QtPrefix}::windeployqt IMPORTED)

        set_target_properties(${QtPrefix}::windeployqt PROPERTIES
            IMPORTED_LOCATION ${imported_location}
        )
    endif()
endif()

get_target_property(_qmake_executable ${QtPrefix}::qmake IMPORTED_LOCATION)
get_filename_component(_qt_bin_dir "${_qmake_executable}" DIRECTORY)
find_program(WINDEPLOYQT_EXECUTABLE windeployqt HINTS "${_qt_bin_dir}")

function(windeployqt target)

    # POST_BUILD step
    # - after build, we have a bin/lib for analyzing qt dependencies
    # - we run windeployqt on target and deploy Qt libs

    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND "${_qt_bin_dir}/windeployqt.exe"         
                \"$<TARGET_FILE:${target}>\"
        COMMENT "Deploying Qt libraries using windeployqt for compilation target '${target}' ..."
    )

endfunction()

file( GLOB SRCS
	"*.cpp"
	)
file( GLOB HEADERS
	"*.h"
)


set ( UIS
 BitplaneDialog.ui
 CopperDialog.ui
 DebugDialog.ui
 DiskDialog.ui
 ExecDialog.ui  
 mainwindow.ui
 MemoryDialog.ui
)

include_directories(${CMAKE_CURRENT_LIST_DIR}/../Sources )

if(WIN32)
  set(CMAKE_WIN32_EXECUTABLE ON)
endif()

if(WIN32)
  add_definitions(-DWIN32 )
endif()
set(CompilerFlags
        CMAKE_CXX_FLAGS
        CMAKE_CXX_FLAGS_DEBUG
        CMAKE_CXX_FLAGS_RELEASE
        CMAKE_CXX_FLAGS_RELWITHDEBINFO
        CMAKE_C_FLAGS
        CMAKE_C_FLAGS_DEBUG
        CMAKE_C_FLAGS_RELEASE
        )

if(MSVC)
set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} /DSFML_STATIC ")
set(CMAKE_CXX_FLAGS_RELWITHDEBINFO "${CMAKE_CXX_FLAGS_RELWITHDEBINFO} /DSFML_STATIC ")
set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} /DSFML_STATIC ")
endif()

if(QT_VERSION_MAJOR EQUAL 6)
  qt6_add_resources(QRCS resources.qrc)
else()
  qt5_add_resources(QRCS resources.qrc)
endif()

add_executable (CuteAmiga WIN32 ${SRCS} ${HEADERS} ${UI_HEADERS} ${UIS} ${QRCS})

target_compile_features(CuteAmiga PRIVATE cxx_std_17)

target_link_libraries(CuteAmiga OpenAL ${QtPrefix}::Core ${QtPrefix}::Widgets 
						AmigaCore
						)
# Make CuteAmiga.exe runnable from the build directory : OpenAL and Qt dlls next to it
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
  if(WINDEPLOYQT_EXECUTABLE)
    add_custom_command(TARGET CuteAmiga POST_BUILD
      COMMAND "${WINDEPLOYQT_EXECUTABLE}" --no-translations --no-compiler-runtime \"$<TARGET_FILE:CuteAmiga>\"
      COMMENT "Deploying Qt libraries using windeployqt"
    )
  endif()
  # --hide needs the "offscreen" platform, that windeployqt does not copy
  if(EXISTS "${_qt_bin_dir}/../plugins/platforms/qoffscreen.dll")
    add_custom_command(TARGET CuteAmiga POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different "${_qt_bin_dir}/../plugins/platforms/qoffscreen$<$<CONFIG:Debug>:d>.dll" "$<TARGET_FILE_DIR:CuteAmiga>/platforms/"
      COMMENT "Copying the offscreen platform plugin"
    )
  endif()
endif()
