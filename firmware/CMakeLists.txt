# Kanguru Fridge Buddy firmware (ESP-IDF project)
cmake_minimum_required(VERSION 3.16)

# SemVer + build number. 0.1.x = phase 1 (hardware), 0.2.x = phase 2 (home screen, Kanguru), 0.3.x = phase 3 (navigation).
set(PROJECT_VER "1.0.1")

# Git commit in the firmware metadata (product spec 16.2); "unknown" for a
# source tree without git (e.g. a downloaded zip).
execute_process(COMMAND git rev-parse --short=10 HEAD WORKING_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}"
                OUTPUT_VARIABLE KFB_GIT_COMMIT OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET RESULT_VARIABLE KFB_GIT_RC)
if(NOT KFB_GIT_RC EQUAL 0 OR KFB_GIT_COMMIT STREQUAL "")
    set(KFB_GIT_COMMIT "unknown")
endif()

# Apps live one level deeper: components/apps/<app>
set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/components/apps")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
idf_build_set_property(COMPILE_DEFINITIONS "KFB_GIT_COMMIT=\"${KFB_GIT_COMMIT}\"" APPEND)
project(kanguru_fridge_buddy)
