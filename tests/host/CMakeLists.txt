cmake_minimum_required(VERSION 3.20)
project(connected_watch_host_tests C)

enable_testing()

add_executable(host_tests
    test_main.c
    test_time.c
    test_ble_codec.c
    test_sensors.c
    test_storage.c
    test_input.c
    test_control.c
    test_integration.c
    ../../src/ble/ble_codec.c
    ../../src/ble/ble_policy.c
    ../../src/control/checkpoint_policy.c
    ../../src/control/controller_policy.c
    ../../src/control/controller_runtime_policy.c
    ../../src/sensors/pedometer.c
    ../../src/time/step_persist.c
    ../../src/storage/storage_migration.c
    ../../src/storage/storage_policy.c
    ../../src/input/touch_route_policy.c
    ../../src/input/touch_nav_grid.c
    ../../src/time/time_restore_policy.c
    ../../src/time/time_utils.c
)

target_include_directories(host_tests PRIVATE
    ../../src
)

if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(host_tests PRIVATE -Wall -Wextra -Werror)
endif()

if(UNIX AND NOT APPLE)
    target_link_libraries(host_tests PRIVATE m)
elseif(APPLE)
    target_link_libraries(host_tests PRIVATE m)
endif()

add_test(NAME connected_watch_host_tests COMMAND host_tests)
