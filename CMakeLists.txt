cmake_minimum_required(VERSION 3.20)
project(obs-draw VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT APPLE)
	message(FATAL_ERROR "This initial release targets macOS only.")
endif()

set(OBS_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/.deps/obs-studio-33.0.3"
    CACHE PATH "OBS Studio source tree containing libobs headers")
set(QT_HEADERS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/.deps/qt6/lib"
    CACHE PATH "Directory containing QtCore/QtGui/QtWidgets frameworks (headers)")
set(OBS_APP_FRAMEWORKS "/Applications/OBS.app/Contents/Frameworks"
    CACHE PATH "OBS.app Frameworks directory (libobs, frontend API, Qt frameworks)")

if(NOT EXISTS "${OBS_SOURCE_DIR}/libobs/obs.h")
	message(FATAL_ERROR "OBS headers not found at OBS_SOURCE_DIR=${OBS_SOURCE_DIR}. Run scripts/fetch-deps.sh.")
endif()
if(NOT EXISTS "${QT_HEADERS_DIR}/QtWidgets.framework/Headers/qwidget.h")
	message(FATAL_ERROR "Qt headers not found at QT_HEADERS_DIR=${QT_HEADERS_DIR}. Run scripts/fetch-deps.sh.")
endif()
if(NOT EXISTS "${OBS_APP_FRAMEWORKS}/libobs.framework/libobs")
	message(FATAL_ERROR "OBS.app not found at ${OBS_APP_FRAMEWORKS}.")
endif()

add_library(obs-draw MODULE
	src/plugin-main.cpp
	src/draw-engine.cpp
	src/draw-render.cpp
	src/draw-dock.cpp
	src/draw-input.cpp
	src/draw-controller.cpp
)

set_target_properties(obs-draw PROPERTIES
	PREFIX ""
	SUFFIX ""
	OUTPUT_NAME "obs-draw"
	CXX_VISIBILITY_PRESET hidden
	VISIBILITY_INLINES_HIDDEN ON
	MACOSX_DEPLOYMENT_TARGET "12.0"
)

target_compile_options(obs-draw PRIVATE
	-F "${QT_HEADERS_DIR}"
	-Wall
	-Wextra
	-Wno-unused-parameter
)

target_include_directories(obs-draw PRIVATE
	"${CMAKE_CURRENT_SOURCE_DIR}/src"
	"${OBS_SOURCE_DIR}/libobs"
	"${OBS_SOURCE_DIR}/frontend/api"
	"${CMAKE_CURRENT_SOURCE_DIR}/.deps"
	"${CMAKE_CURRENT_SOURCE_DIR}/.deps/qt6/include"
	"${QT_HEADERS_DIR}/QtCore.framework/Headers"
	"${QT_HEADERS_DIR}/QtGui.framework/Headers"
	"${QT_HEADERS_DIR}/QtWidgets.framework/Headers"
)

target_link_libraries(obs-draw PRIVATE
	"${OBS_APP_FRAMEWORKS}/QtWidgets.framework/QtWidgets"
	"${OBS_APP_FRAMEWORKS}/QtGui.framework/QtGui"
	"${OBS_APP_FRAMEWORKS}/QtCore.framework/QtCore"
	"${OBS_APP_FRAMEWORKS}/libobs.framework/libobs"
	"${OBS_APP_FRAMEWORKS}/obs-frontend-api.dylib"
)

target_link_options(obs-draw PRIVATE
	-Wl,-rpath,@executable_path/../Frameworks
)

# Drawing engine unit tests (no OBS/Qt dependency).
enable_testing()
add_executable(test_engine
	tests/test_engine.cpp
	src/draw-engine.cpp
)
target_include_directories(test_engine PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_options(test_engine PRIVATE -Wall -Wextra -Wno-unused-parameter)
add_test(NAME engine_tests COMMAND test_engine)

# macOS bundle install layout:
#   obs-draw.plugin/Contents/MacOS/obs-draw
#   obs-draw.plugin/Contents/Info.plist
#   obs-draw.plugin/Contents/Resources/locale/en-US.ini
install(TARGETS obs-draw DESTINATION "obs-draw.plugin/Contents/MacOS")
install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/packaging/Info.plist"
	DESTINATION "obs-draw.plugin/Contents")
install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/data/locale"
	DESTINATION "obs-draw.plugin/Contents/Resources")
