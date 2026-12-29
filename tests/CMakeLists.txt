SET(CATCH_INSTALL_DOCS OFF CACHE BOOL "" FORCE)
SET(CATCH_INSTALL_EXTRAS OFF CACHE BOOL "" FORCE)

FETCHCONTENT_DECLARE(
  Catch2
  GIT_REPOSITORY
    https://github.com/catchorg/Catch2.git
  GIT_TAG
    v3.16.1
)
FETCHCONTENT_MAKEAVAILABLE(Catch2)

LIST(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)

ADD_EXECUTABLE(
  selain-tests
  adblock_engine_test.cpp
  download_path_test.cpp
  gm_store_test.cpp
  json_test.cpp
  userscript_metadata_test.cpp
  utils_test.cpp
  ${CMAKE_SOURCE_DIR}/src/adblock/easylist.cpp
  ${CMAKE_SOURCE_DIR}/src/adblock/engine.cpp
  ${CMAKE_SOURCE_DIR}/src/core/download-path.cpp
  ${CMAKE_SOURCE_DIR}/src/core/theme.cpp
  ${CMAKE_SOURCE_DIR}/src/format/gemtext.cpp
  ${CMAKE_SOURCE_DIR}/src/format/json.cpp
  ${CMAKE_SOURCE_DIR}/src/format/mime.cpp
)

TARGET_LINK_LIBRARIES(
  selain-tests
  PRIVATE
    selain-utils
    selain::rc
    selain-adblock
    Catch2::Catch2WithMain
    pthread
    dl
    m
)

TARGET_COMPILE_OPTIONS(
  selain-tests
  PRIVATE
    $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Wall;-Werror>
    $<$<CXX_COMPILER_ID:MSVC>:/W4;/WX>
)

SELAIN_APPLY_COVERAGE(selain-tests)

INCLUDE(Catch)
CATCH_DISCOVER_TESTS(selain-tests)
