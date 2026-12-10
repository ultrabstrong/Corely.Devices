set(DL_COMPONENTS
    dl_frame
    dl_session
)

set(DL_FILES
    dl_frame/dl_frame.c
    dl_session/dl_session.c
)

set(DL_SOURCES "")
foreach(file IN LISTS DL_FILES)
    list(APPEND DL_SOURCES "${CMAKE_CURRENT_LIST_DIR}/src/${file}")
endforeach()

set(DL_INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/include")

function(dl_apply_warnings)
    set_source_files_properties(${DL_SOURCES} PROPERTIES COMPILE_OPTIONS "${CORELY_WARNINGS}")
endfunction()
