cmake_minimum_required(VERSION 3.16)
list(APPEND EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/core")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(sticky_van)

# PSRAM-Sicherung aus Seeeds SKILL.md: ohne PSRAM startet die Anzeige nicht.
if(NOT CONFIG_SPIRAM OR NOT CONFIG_SPIRAM_MODE_OCT OR NOT CONFIG_SPIRAM_BOOT_INIT
   OR NOT (CONFIG_SPIRAM_USE_MALLOC OR CONFIG_SPIRAM_USE_CAPS_ALLOC))
    message(FATAL_ERROR "Sticky display requires boot-initialized octal PSRAM in the capabilities heap")
endif()
