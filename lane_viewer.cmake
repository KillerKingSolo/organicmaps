# Adds the route generator to an Organic Maps build without changing its sources:
# cmake ... -DCMAKE_PROJECT_omim_INCLUDE=<this file>
# Deferred arguments are expanded at the end of configuring, so keep the path in a variable.
set(LANE_ROUTE_DUMP_DIR ${CMAKE_CURRENT_LIST_DIR})
cmake_language(DEFER CALL omim_add_test lane_route_dump
  "${LANE_ROUTE_DUMP_DIR}/route_dump.cpp"
  "${CMAKE_SOURCE_DIR}/libs/routing/routing_integration_tests/routing_test_tools.cpp")
cmake_language(DEFER CALL target_link_libraries lane_route_dump PRIVATE generator_tests_support platform_tests_support
  routing map)

# The viewer.
function(add_lane_viewer)
  omim_add_executable(lane-viewer ${LANE_ROUTE_DUMP_DIR}/main.cpp ${LANE_ROUTE_DUMP_DIR}/drawing.hpp)
  target_include_directories(lane-viewer PRIVATE ${OMIM_INCLUDE_DIRS} ${LANE_ROUTE_DUMP_DIR})
  target_link_libraries(lane-viewer PRIVATE qt_common map)
endfunction()
cmake_language(DEFER CALL add_lane_viewer)
