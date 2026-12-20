project(example_kf1_overlay_dll)

add_library(${PROJECT_NAME} MODULE dllmain.cpp)
set_target_properties(
    ${PROJECT_NAME}
    PROPERTIES CXX_STANDARD 23
               MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
               ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/out/${CMAKE_BUILD_TYPE}"
               LIBRARY_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/out/${CMAKE_BUILD_TYPE}"
               RUNTIME_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/out/${CMAKE_BUILD_TYPE}")

# kf1_common/kf1_target.hpp is shared with example_kf1_dumper
target_include_directories(${PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/..")

target_link_libraries(${PROJECT_NAME} PRIVATE omath::omath imgui::imgui d3d9 d3dcompiler)
