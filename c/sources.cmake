set(CORELY_CORE_COMPONENTS
    bytes
    fmt
    status
    time
)

set(CORELY_CORE_SOURCES "")
foreach(component IN LISTS CORELY_CORE_COMPONENTS)
    list(APPEND CORELY_CORE_SOURCES "${CMAKE_CURRENT_LIST_DIR}/src/${component}/${component}.c")
endforeach()

set(CORELY_CORE_INCLUDE_DIRS
    "${CMAKE_CURRENT_LIST_DIR}/include"
    "${CMAKE_CURRENT_LIST_DIR}/port/include"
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
