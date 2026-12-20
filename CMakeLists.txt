cmake_minimum_required(VERSION 3.20)
project(MazeStudio LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_library(maze src/maze.cpp src/slime.cpp src/local_model.cpp)
target_include_directories(maze PUBLIC src)
if(WIN32)
  add_executable(MazeStudio WIN32 src/main.cpp)
  target_compile_definitions(MazeStudio PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
  target_link_libraries(MazeStudio PRIVATE maze d3d12 dxgi d3dcompiler user32 gdi32)
  add_custom_target(maze_model ALL
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:MazeStudio>/models"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/models/stories260K.bin"
            "${CMAKE_CURRENT_SOURCE_DIR}/models/LICENSE-MIT.txt"
            "$<TARGET_FILE_DIR:MazeStudio>/models"
    VERBATIM)
  add_dependencies(MazeStudio maze_model)
  if(MINGW)
    target_link_options(MazeStudio PRIVATE -municode)
  endif()
endif()
include(CTest)
if(BUILD_TESTING)
  add_executable(maze_test tests/maze_test.cpp)
  target_link_libraries(maze_test PRIVATE maze)
  add_test(NAME maze_logic COMMAND maze_test)
  add_executable(slime_test tests/slime_test.cpp)
  target_link_libraries(slime_test PRIVATE maze)
  add_test(NAME slime_logic COMMAND slime_test "${CMAKE_CURRENT_SOURCE_DIR}/models/stories260K.bin")
endif()
