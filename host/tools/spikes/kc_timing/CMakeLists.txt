cmake_minimum_required(VERSION 3.16)
set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/components")
set(COMPONENTS main kc_chelper esp_timer pthread esp_system esp_psram)   # build only what is needed (otherwise every IDF component is built: 1041 steps); esp_psram is named here because a component outside the list has no Kconfig, so CONFIG_SPIRAM could not be set
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(kc_p10_image)
