# SPDX-License-Identifier: BSD-3-Clause
# Fetches the harness at its pinned commit without configuring anything, so that a start
# script has the harness's script libraries (<DEST>/src/scripts) before the build:
#
#   cmake -DDEST=<directory> -P tests/scenarios/FetchQuickUiTest.cmake
#
# The script then configures with -DFETCHCONTENT_SOURCE_DIR_QUICKUITEST=<DEST>/src, and the
# build uses the same checkout.
if(NOT DEST)
    message(FATAL_ERROR "DEST is not set: -DDEST=<directory> names where the harness goes")
endif()
include(${CMAKE_CURRENT_LIST_DIR}/QuickUiTestPin.cmake)
include(FetchContent)
FetchContent_Populate(quickuitest
    GIT_REPOSITORY ${QUICKUITEST_REPOSITORY}
    GIT_TAG ${QUICKUITEST_COMMIT}
    SOURCE_DIR ${DEST}/src
    BINARY_DIR ${DEST}/build
    SUBBUILD_DIR ${DEST}/subbuild
    QUIET)
