# Root CMake entry point.
#
# This file exists only for the *portable* build (Windows x64 / Linux x86_64,
# Vulkan renderer) that lives under Port/. The matching x86 build of Ragexe.exe
# does not use CMake at all: it is driven by data/compile.json through
# scripts/exe/build_exe.py and `td`, and nothing here changes it.
cmake_minimum_required(VERSION 3.25)

project(rodecomp LANGUAGES C CXX)

# ctest only discovers tests from the build root if the top level enables them.
enable_testing()

add_subdirectory(Port)
