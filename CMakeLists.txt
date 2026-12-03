cmake_minimum_required(VERSION 3.15)
project(Cloudy VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

add_subdirectory(dpf)

dpf_add_plugin(Cloudy
  TARGETS vst3 clap ${CLOUDY_EXTRA_TARGETS}
  USE_FILE_BROWSER
  FILES_DSP src/PluginCloudy.cpp
  FILES_UI  src/UICloudy.cpp)

target_include_directories(Cloudy PUBLIC src)

if(MINGW)
  target_link_options(Cloudy PRIVATE -static -static-libgcc -static-libstdc++)
endif()

# offline renderer used for testing the DSP
add_executable(cloudy-render tools/render.cpp)
target_include_directories(cloudy-render PRIVATE src)
