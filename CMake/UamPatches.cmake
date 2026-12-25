# SPDX-License-Identifier: GPL-2.0-or-later
#
# Compiler fixes for the uam checkout (UAM_ROOT), applied to it when they are missing. UAM_PATCHES_HASH belongs in the
# key of every cache of compiled shaders.

find_package(Git REQUIRED)

set(_uam_patches
  # dFdy and fwidth were multiplied with a constant that nothing sets
  derivative-y-axis
  # a run-time index into a vector of a uniform block (the fog range table) always read its first component
  uniform-block-words
  # and its address is one instruction instead of five
  uniform-word-address
  # with all six dependency barriers in use, two instructions shared one
  barrier-reuse
  # the first instruction of a block could miss the barrier of the last one before it
  block-end-barriers
  # linked shaders were never freed
  program-leaks)

set(UAM_PATCHES_HASH "")
foreach(_name IN LISTS _uam_patches)
  set(_patch "${CMAKE_CURRENT_LIST_DIR}/uam/${_name}.patch")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_patch}")
  file(SHA256 "${_patch}" _hash)
  string(APPEND UAM_PATCHES_HASH "${_hash}")

  execute_process(COMMAND "${GIT_EXECUTABLE}" apply --ignore-space-change --reverse --check "${_patch}"
    WORKING_DIRECTORY "${UAM_ROOT}" RESULT_VARIABLE _missing OUTPUT_QUIET ERROR_QUIET)
  if(_missing)
    execute_process(COMMAND "${GIT_EXECUTABLE}" apply --ignore-space-change "${_patch}"
      WORKING_DIRECTORY "${UAM_ROOT}" RESULT_VARIABLE _failed)
    if(_failed)
      message(FATAL_ERROR "uam at ${UAM_ROOT} does not match ${_patch}")
    endif()
  endif()
endforeach()
string(SHA256 UAM_PATCHES_HASH "${UAM_PATCHES_HASH}")
string(SUBSTRING "${UAM_PATCHES_HASH}" 0 8 UAM_PATCHES_HASH)
