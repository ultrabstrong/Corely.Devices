cmake_minimum_required(VERSION 3.24)

set(EXTRA_COMPONENT_DIRS ${CMAKE_CURRENT_LIST_DIR}/../components)
set(COMPONENTS main)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)

project(corely_devices_build_check)
