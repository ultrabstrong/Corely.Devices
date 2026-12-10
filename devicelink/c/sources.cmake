set(DL_COMPONENTS
    dl_frame
    dl_identity
    dl_link
    dl_log
    dl_nearby
    dl_networks
    dl_request
    dl_session
    dl_setup
    dl_text
)

set(DL_FILES
    dl_frame/dl_frame.c
    dl_identity/dl_identity.c
    dl_link/dl_link.c
    dl_log/dl_log.c
    dl_nearby/dl_nearby.c
    dl_networks/dl_networks.c
    dl_request/dl_request.c
    dl_session/dl_session.c
    dl_setup/dl_setup.c
    dl_text/dl_text.c
)

set(DL_SOURCES "")
foreach(file IN LISTS DL_FILES)
    list(APPEND DL_SOURCES "${CMAKE_CURRENT_LIST_DIR}/src/${file}")
endforeach()

set(DL_INCLUDE_DIRS "${CMAKE_CURRENT_LIST_DIR}/include")

function(dl_apply_warnings)
    set_source_files_properties(${DL_SOURCES} PROPERTIES COMPILE_OPTIONS "${CORELY_WARNINGS}")
endfunction()
