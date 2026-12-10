include(sources.cmake)

add_library(corely_devicelink STATIC ${DL_SOURCES})
target_include_directories(corely_devicelink PUBLIC ${DL_INCLUDE_DIRS})
target_link_libraries(corely_devicelink PUBLIC corely_core)
dl_apply_warnings()

if(CORELY_TESTS)
    add_subdirectory(tests)
endif()

if(CORELY_FUZZ)
    add_subdirectory(fuzz)
endif()
