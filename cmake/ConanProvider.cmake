# Loaded through CMAKE_PROJECT_TOP_LEVEL_INCLUDES (CMakePresets.json): installs
# conanfile.py with Conan 2 at the first find_package().
# conan_provider.cmake is cmake-conan develop2 at b1593849dd842c37ff198b9d3e7a6d4e03803121.

find_program(CONAN_COMMAND conan REQUIRED)

# conan/recipes holds the recipes ConanCenter does not carry (QuickFIX versions).
execute_process(
  COMMAND ${CONAN_COMMAND} remote add --force --index 0 quod-recipes "${CMAKE_SOURCE_DIR}/conan" --type=local-recipes-index
  COMMAND_ERROR_IS_FATAL ANY)

# Quod Conan server remote, internal only: absent from the open-source copy.
include(${CMAKE_CURRENT_LIST_DIR}/ConanQuodRemote.cmake OPTIONAL)

# A Conan 2 cache does not support concurrent use, and the dev containers share one:
# hold a lock on it until this configure ends.
execute_process(
  COMMAND ${CONAN_COMMAND} config home
  OUTPUT_VARIABLE _conan_home
  OUTPUT_STRIP_TRAILING_WHITESPACE
  COMMAND_ERROR_IS_FATAL ANY)
file(MAKE_DIRECTORY "${_conan_home}")
file(LOCK "${_conan_home}/cmake-configure.lock" GUARD PROCESS TIMEOUT 3600)

include(${CMAKE_CURRENT_LIST_DIR}/conan_provider.cmake)
