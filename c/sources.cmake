set(CORELY_CORE_COMPONENTS
    bytes
    fmt
    json
    status
    time
)

set(CORELY_CORE_FILES
    bytes/bytes.c
    fmt/fmt.c
    json/reader.c
    json/validate.c
    json/writer.c
    status/status.c
    time/time.c
)

set(CORELY_CORE_SOURCES "")
foreach(file IN LISTS CORELY_CORE_FILES)
    list(APPEND CORELY_CORE_SOURCES "${CMAKE_CURRENT_LIST_DIR}/src/${file}")
endforeach()

set(CORELY_THIRD_PARTY_SOURCES
    "${CMAKE_CURRENT_LIST_DIR}/third_party/jsmn/jsmn.c"
)

set(CORELY_CORE_INCLUDE_DIRS
    "${CMAKE_CURRENT_LIST_DIR}/include"
    "${CMAKE_CURRENT_LIST_DIR}/third_party/jsmn"
)

set(CORELY_WARNINGS
    -Wall
    -Wextra
    -Werror
    -Wconversion
    -Wsign-conversion
    -Wshadow
    -Wstrict-prototypes
    -Wcast-align
    -Wformat=2
    -Wnull-dereference
    -Wdouble-promotion
    -Wswitch-enum
)

function(corely_apply_warnings)
    set_source_files_properties(${CORELY_CORE_SOURCES} PROPERTIES COMPILE_OPTIONS "${CORELY_WARNINGS}")
endfunction()
