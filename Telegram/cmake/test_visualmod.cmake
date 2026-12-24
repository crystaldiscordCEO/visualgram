add_executable(test_visualmod)
init_non_host_target(test_visualmod "(tests)")

nice_target_sources(test_visualmod ${src_loc}
PRIVATE
    tests/test_named_checks.hpp
    tests/test_visualmod.cpp
    visualmod/visualmod_account.cpp
    visualmod/visualmod_account.h
    visualmod/visualmod_format.cpp
    visualmod/visualmod_format.h
    visualmod/visualmod_message.cpp
    visualmod/visualmod_message.h
)

target_include_directories(test_visualmod
PRIVATE
    ${src_loc}
)

target_link_libraries(test_visualmod
PRIVATE
    desktop-app::lib_base
)

set_target_properties(test_visualmod PROPERTIES
    EXCLUDE_FROM_ALL TRUE
    EXCLUDE_FROM_DEFAULT_BUILD TRUE
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/test_visualmod
)
