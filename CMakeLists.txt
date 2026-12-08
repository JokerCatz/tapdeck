cmake_minimum_required(VERSION 3.22)
# one version number: main/proto.h (what the config page shows) is also the app version inside the image (what the update page shows)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS main/proto.h)   # a new version must reach the image
file(STRINGS main/proto.h _ver REGEX "define TDK_FW_VERSION")
string(REGEX REPLACE ".*\"([^\"]+)\".*" "\\1" PROJECT_VER "${_ver}")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(tapdeck)
