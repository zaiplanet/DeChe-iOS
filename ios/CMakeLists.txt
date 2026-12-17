cmake_minimum_required(VERSION 3.20)

# Đế Chế (Age of Empires remake by Folkert van Verseveld) for iOS.
#   iOS:   cmake -G Xcode -DCMAKE_SYSTEM_NAME=iOS -DPATCHED=... -DSDL2_SRC=... -DSDL2_MIXER_SRC=...
#   Linux: cmake -DPATCHED=...   (OpenGL ES 3 + poll() test build, uses system SDL2)

project(DeChe VERSION 1.0 LANGUAGES C CXX)
option(BB_GAMEPLAY_TESTS "Build the headless gameplay regression runner" OFF)

set(CMAKE_C_STANDARD 99)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT PATCHED)
	set(PATCHED ${CMAKE_CURRENT_SOURCE_DIR}/../engine)
endif()

set(COMPAT ${CMAKE_CURRENT_SOURCE_DIR}/compat)
set(GAME ${PATCHED}/game)
set(IMGUI ${PATCHED}/imgui)

file(GLOB_RECURSE GAME_SOURCES ${GAME}/src/*.cpp ${GAME}/src/*.c)
list(FILTER GAME_SOURCES EXCLUDE REGEX ".*/external/gl3w\\.c$")

set(SOURCES
	${GAME}/main.cpp
	${GAME_SOURCES}
	${IMGUI}/imgui.cpp ${IMGUI}/imgui_draw.cpp ${IMGUI}/imgui_tables.cpp
	${IMGUI}/imgui_widgets.cpp ${IMGUI}/imgui_demo.cpp
	${IMGUI}/backends/imgui_impl_sdl2.cpp ${IMGUI}/backends/imgui_impl_opengl3.cpp
	${COMPAT}/bb_save_files.cpp ${COMPAT}/bb_diagnostics.cpp
	${COMPAT}/bb_epoll.cpp ${COMPAT}/bb_ios.cpp ${COMPAT}/bb_data.cpp ${COMPAT}/bb_smoke.cpp
)
if(BB_GAMEPLAY_TESTS)
	list(REMOVE_ITEM SOURCES ${GAME}/main.cpp)
	list(APPEND SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/../tests/gameplay.cpp)
	enable_testing()
endif()

# CFBundleVersion must exist for some IPA installers; CI passes its run number.
if(NOT BB_BUILD_NUMBER)
	set(BB_BUILD_NUMBER 1)
endif()
# Version of this port, shown under the home-screen icon and in the in-game credit line.
set(BB_APP_VERSION "1.3.1" CACHE STRING "App version shown to players")
set(DEFINES BB_IOS BB_GLES BB_POLL_EPOLL IMGUI_IMPL_OPENGL_ES3 BB_APP_VERSION="${BB_APP_VERSION}")
if(BB_BUILD_NUMBER MATCHES "^[1-9][0-9]*$")
	set_source_files_properties(${COMPAT}/bb_diagnostics.cpp PROPERTIES
		COMPILE_DEFINITIONS "BB_DIAG_BUILD=${BB_BUILD_NUMBER}")
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
	enable_language(OBJCXX)
	set(CMAKE_OBJCXX_STANDARD 17)
	list(APPEND SOURCES ${COMPAT}/bb_save_picker.mm ${COMPAT}/bb_orientation.mm)
	set_source_files_properties(${COMPAT}/bb_save_picker.mm ${COMPAT}/bb_orientation.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
	set(BB_SDL_FROM_SOURCE ON)
endif()

if(BB_SDL_FROM_SOURCE)
	# ------------------------------------------------------------ SDL from source
	set(SDL_SHARED OFF CACHE BOOL "" FORCE)
	set(SDL_STATIC ON CACHE BOOL "" FORCE)
	set(SDL_TEST OFF CACHE BOOL "" FORCE)
	set(SDL2_DISABLE_INSTALL ON CACHE BOOL "" FORCE)
	add_subdirectory(${SDL2_SRC} sdl2 EXCLUDE_FROM_ALL)

	set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
	set(SDL2MIXER_INSTALL OFF CACHE BOOL "" FORCE)
	set(SDL2MIXER_SAMPLES OFF CACHE BOOL "" FORCE)
	set(SDL2MIXER_VENDORED OFF CACHE BOOL "" FORCE)
	set(SDL2MIXER_DEPS_SHARED OFF CACHE BOOL "" FORCE)
	set(SDL2MIXER_FLAC OFF CACHE BOOL "" FORCE)
	set(SDL2MIXER_MOD OFF CACHE BOOL "" FORCE)
	set(SDL2MIXER_MIDI OFF CACHE BOOL "" FORCE)
	set(SDL2MIXER_OPUS OFF CACHE BOOL "" FORCE)
	set(SDL2MIXER_WAVPACK OFF CACHE BOOL "" FORCE)
	set(SDL2MIXER_GME OFF CACHE BOOL "" FORCE)
	set(SDL2MIXER_VORBIS "STB" CACHE STRING "" FORCE)
	set(SDL2MIXER_MP3 ON CACHE BOOL "" FORCE)
	set(SDL2MIXER_MP3_MINIMP3 ON CACHE BOOL "" FORCE)
	set(SDL2MIXER_MP3_MPG123 OFF CACHE BOOL "" FORCE)
	add_subdirectory(${SDL2_MIXER_SRC} sdl2_mixer EXCLUDE_FROM_ALL)
	set(SDL_LIBS SDL2::SDL2main SDL2::SDL2-static SDL2_mixer::SDL2_mixer-static)
	# The game includes <SDL2/SDL.h> and <SDL2/SDL_mixer.h>.
	file(COPY ${SDL2_MIXER_SRC}/include/SDL_mixer.h DESTINATION ${CMAKE_BINARY_DIR}/mixinc/SDL2)
	set(SDL_INCLUDES ${CMAKE_BINARY_DIR}/sdl2/include ${CMAKE_BINARY_DIR}/mixinc)
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
	set(FONTS
		${CMAKE_CURRENT_SOURCE_DIR}/fonts/OpenSans-Regular.ttf
		${CMAKE_CURRENT_SOURCE_DIR}/fonts/OpenSans-SemiBold.ttf
		${CMAKE_CURRENT_SOURCE_DIR}/fonts/OpenSans-Bold.ttf)
	set(ASSETS ${CMAKE_CURRENT_SOURCE_DIR}/Assets.xcassets)
	set(MENU_ART ${CMAKE_CURRENT_SOURCE_DIR}/art/main-menu.bmp)
	set_source_files_properties(${MENU_ART} PROPERTIES MACOSX_PACKAGE_LOCATION Resources/art)
	configure_file(${CMAKE_CURRENT_SOURCE_DIR}/../LICENSE ${CMAKE_BINARY_DIR}/GPL-3.0.txt COPYONLY)
	file(GLOB LICENSE_RESOURCES ${CMAKE_CURRENT_SOURCE_DIR}/../LICENSES/*.txt)
	list(APPEND LICENSE_RESOURCES ${CMAKE_BINARY_DIR}/GPL-3.0.txt
		${CMAKE_CURRENT_SOURCE_DIR}/fonts/LICENSE-OpenSans.txt)
	set_source_files_properties(${LICENSE_RESOURCES} PROPERTIES MACOSX_PACKAGE_LOCATION Resources/licenses)
	set(DATA_RESOURCES)
	if(BB_DATA_ZIP)
		if(NOT EXISTS "${BB_DATA_ZIP}")
			message(FATAL_ERROR "Game data ZIP not found: ${BB_DATA_ZIP}")
		endif()
		file(SHA256 "${BB_DATA_ZIP}" DATA_SHA256)
		if(NOT DATA_SHA256 STREQUAL BB_DATA_SHA256)
			message(FATAL_ERROR "Game data ZIP SHA-256 mismatch")
		endif()
		configure_file("${BB_DATA_ZIP}" "${CMAKE_BINARY_DIR}/DeChe-data.zip" COPYONLY)
		set(DATA_RESOURCES "${CMAKE_BINARY_DIR}/DeChe-data.zip")
		set_source_files_properties(${DATA_RESOURCES} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
	endif()
	set_source_files_properties(${FONTS} PROPERTIES MACOSX_PACKAGE_LOCATION Resources/fonts)
	set_source_files_properties(${ASSETS} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)

	if(BB_MUSIC_DIR)
		foreach(TRACK Open Music1 Music2 Music3 Music4 Music5 Music6 Music7 Music8 Music9 Won Lost)
			set(MP3 "${BB_MUSIC_DIR}/${TRACK}.mp3")
			set_source_files_properties("${MP3}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources/music)
			list(APPEND DATA_RESOURCES "${MP3}")
		endforeach()
	endif()
	add_executable(DeChe MACOSX_BUNDLE ${SOURCES} ${FONTS} ${ASSETS} ${MENU_ART} ${DATA_RESOURCES} ${LICENSE_RESOURCES})
	list(APPEND DEFINES BB_IOS_WINDOW)
	target_link_libraries(DeChe PRIVATE ${SDL_LIBS}
		"-framework OpenGLES" "-framework QuartzCore" "-framework UIKit" "-framework Foundation"
		"-framework AVFoundation" "-framework AudioToolbox" "-framework CoreAudio" "-framework CoreMotion"
		"-framework CoreGraphics" "-framework GameController" "-framework Metal" "-framework CoreHaptics"
		"-framework CoreBluetooth" "-framework UniformTypeIdentifiers")
	target_include_directories(DeChe PRIVATE ${SDL_INCLUDES})

	set_target_properties(DeChe PROPERTIES
		OUTPUT_NAME "DeChe"
		MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/Info.plist.in
		MACOSX_BUNDLE_GUI_IDENTIFIER "com.zaiplanet.deche"
		MACOSX_BUNDLE_BUNDLE_NAME "Đế Chế v${BB_APP_VERSION}"
		MACOSX_BUNDLE_SHORT_VERSION_STRING "${BB_APP_VERSION}"
		MACOSX_BUNDLE_BUNDLE_VERSION "${BB_BUILD_NUMBER}"
		XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "com.zaiplanet.deche"
		XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1,2"
		XCODE_ATTRIBUTE_IPHONEOS_DEPLOYMENT_TARGET "15.0"
		XCODE_ATTRIBUTE_ASSETCATALOG_COMPILER_APPICON_NAME "AppIcon"
		XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED "NO"
		XCODE_ATTRIBUTE_CODE_SIGNING_REQUIRED "NO"
		XCODE_ATTRIBUTE_CODE_SIGN_IDENTITY ""
		XCODE_ATTRIBUTE_ENABLE_BITCODE "NO"
	)
else()
	# ------------------------------------------------------------ Linux test build
	find_package(PkgConfig REQUIRED)
	pkg_check_modules(GLES REQUIRED glesv2)
	add_executable(DeChe ${SOURCES})
	if(BB_SDL_FROM_SOURCE)
		target_include_directories(DeChe PRIVATE ${SDL_INCLUDES})
		target_link_libraries(DeChe PRIVATE ${SDL_LIBS})
	else()
		find_package(SDL2 REQUIRED)
		pkg_check_modules(SDL2_MIXER REQUIRED SDL2_mixer)
		target_include_directories(DeChe PRIVATE ${SDL2_INCLUDE_DIRS} ${SDL2_MIXER_INCLUDE_DIRS})
		target_link_libraries(DeChe PRIVATE ${SDL2_LIBRARIES} ${SDL2_MIXER_LIBRARIES})
	endif()
	target_link_libraries(DeChe PRIVATE ${GLES_LIBRARIES} pthread)
	file(COPY ${CMAKE_CURRENT_SOURCE_DIR}/fonts DESTINATION ${CMAKE_BINARY_DIR})
	file(COPY ${CMAKE_CURRENT_SOURCE_DIR}/art/main-menu.bmp DESTINATION ${CMAKE_BINARY_DIR}/art)
endif()

if(BB_GAMEPLAY_TESTS)
	add_test(NAME gameplay COMMAND DeChe)
endif()

target_compile_definitions(DeChe PRIVATE ${DEFINES})
if(BB_DATA_SHA256)
	target_compile_definitions(DeChe PRIVATE BB_DATA_VERSION="${BB_DATA_SHA256}")
endif()
target_include_directories(DeChe PRIVATE
	${COMPAT}
	${GAME}/src/core ${GAME}/src/external
	${IMGUI} ${IMGUI}/backends
	${PATCHED}/miniz ${PATCHED}/tracy/public)
if(NOT MSVC)
	target_compile_options(DeChe PRIVATE -Wno-c++11-narrowing -Wno-deprecated-declarations)
endif()
