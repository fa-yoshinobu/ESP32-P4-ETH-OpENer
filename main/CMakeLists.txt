set(src "${CMAKE_CURRENT_LIST_DIR}/../upstream/OpENer/source/src")
if(NOT EXISTS "${src}/opener_api.h")
    message(FATAL_ERROR "Run git submodule update --init")
endif()
file(GLOB core "${src}/cip/*.c" "${src}/utils/*.c" "${src}/enet_encap/*.c")
set(P4_IO_BACKEND "virtual_io.c;io_platform.c;serial_io.c" CACHE STRING "I/O HAL source")
idf_component_register(
    SRCS adapter.c application.c port.c eip_status.c ${P4_IO_BACKEND} ${core}
         "${src}/ports/generic_networkhandler.c" "${src}/ports/socket_timer.c"
    INCLUDE_DIRS "." "${src}" "${src}/cip" "${src}/utils" "${src}/enet_encap"
        "${src}/ports" "${src}/ports/POSIX" "${src}/ports/POSIX/sample_application"
    REQUIRES esp_eth esp_event esp_netif esp_timer esp_driver_tsens esp_driver_uart lwip pthread esp_hw_support)
# Lets eip_status.c observe OpENer without changing the submodule.
target_link_libraries(${COMPONENT_LIB} INTERFACE
    "-Wl,--wrap=NotifyMessageRouter" "-Wl,--wrap=CheckIoConnectionEvent" "-Wl,--wrap=RunIdleChanged")
target_compile_definitions(${COMPONENT_LIB} PRIVATE OPENER_CONSUMED_DATA_HAS_RUN_IDLE_HEADER RESTRICT=restrict PC_OPENER_ETHERNET_BUFFER_SIZE=2048)

set(OPENER_TICK_MS 10)
if(CONFIG_OPENER_IO_TICK_1MS)
    set(OPENER_TICK_MS 1)
endif()
set(OPENER_CONFIG_DIR "${CMAKE_CURRENT_BINARY_DIR}/opener-config")
include("${CMAKE_CURRENT_LIST_DIR}/../cmake/opener_tick.cmake")
opener_configure_tick("${src}/ports/POSIX/sample_application" "${OPENER_CONFIG_DIR}" "${OPENER_TICK_MS}")
opener_configure_eds("${CMAKE_CURRENT_LIST_DIR}/../eds/P4-Virtual-IO.eds"
    "${CMAKE_BINARY_DIR}/P4-Virtual-IO.eds" "${OPENER_TICK_MS}")
target_include_directories(${COMPONENT_LIB} BEFORE PRIVATE "${OPENER_CONFIG_DIR}")
