# SPDX-License-Identifier: BSD-3-Clause
# The harness of the gallery's scenarios and the commit this repo uses of it: the one place
# that names it. CMakeLists.txt beside this file fetches it for the build, and
# FetchQuickUiTest.cmake for the start scripts in tools/, which need the harness's script
# libraries before anything is configured.
set(QUICKUITEST_REPOSITORY https://github.com/TributeOne/qt-quick-uitest.git)
set(QUICKUITEST_COMMIT 87c9a9d78e5ae7f818dc56f7631c3dc8646d916f)
