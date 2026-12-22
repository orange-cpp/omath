project(example_glow)

find_package(glfw3 CONFIG REQUIRED)
find_package(imgui CONFIG REQUIRED)
add_executable(${PROJECT_NAME} main.cpp scene.hpp)
set_target_properties(${PROJECT_NAME} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_SOURCE_DIR}/out/${CMAKE_BUILD_TYPE}")
target_link_libraries(${PROJECT_NAME} PRIVATE omath::omath glfw imgui::imgui GLEW::GLEW OpenGL::GL)
