# Reject deprecated random-access PointData reads from plugin-owned C++ source.
set(_source_directory "${CMAKE_CURRENT_LIST_DIR}/../src")
file(GLOB_RECURSE _plugin_sources
    "${_source_directory}/*.c"
    "${_source_directory}/*.cc"
    "${_source_directory}/*.cpp"
    "${_source_directory}/*.cxx"
    "${_source_directory}/*.h"
    "${_source_directory}/*.hh"
    "${_source_directory}/*.hpp"
    "${_source_directory}/*.hxx"
    "${_source_directory}/*.inl"
    "${_source_directory}/*.ipp"
    "${_source_directory}/*.tpp"
)

set(_violations)
foreach(_source_file IN LISTS _plugin_sources)
    file(READ "${_source_file}" _source_contents)
    if(_source_contents MATCHES "getValueAt[ \t]*\\(" OR
       _source_contents MATCHES "extract(Full)?DataForDimensions?[ \t]*\\(" OR
       _source_contents MATCHES "populateDataForDimensions[ \t]*\\(")
        list(APPEND _violations "${_source_file}")
    endif()
endforeach()

if(_violations)
    list(JOIN _violations "\n  " _violation_list)
    message(FATAL_ERROR "SubsetFromSelectionPlugin uses deprecated PointData extraction APIs:\n  ${_violation_list}\nUse streamed PointData access instead.")
endif()

message(STATUS "SubsetFromSelectionPlugin uses the streaming point-data access API")
