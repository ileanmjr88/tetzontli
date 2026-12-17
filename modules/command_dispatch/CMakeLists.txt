add_library(command_dispatch STATIC command_dispatch.c)
target_include_directories(command_dispatch PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(command_dispatch PRIVATE patterns_project_options)

if(BUILD_TESTING)
  add_pattern_test(command_dispatch test_command_dispatch.cpp)
endif()
