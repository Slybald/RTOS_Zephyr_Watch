#include <stdio.h>

#include "test_suite.h"

int main(void)
{
    test_time_suite();
    test_ble_codec_suite();
    test_sensors_suite();
    test_storage_suite();
    test_input_suite();
    test_control_suite();
    test_integration_suite();

    puts("host tests passed");
    return 0;
}
