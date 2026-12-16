cmake_minimum_required(VERSION 3.15)
project(napi_schema LANGUAGES CXX)

add_library(napi-schema INTERFACE)
target_include_directories(napi-schema INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(napi-schema INTERFACE cxx_std_20)
