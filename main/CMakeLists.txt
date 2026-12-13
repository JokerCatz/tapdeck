idf_component_register(SRCS "main.c" "input_core.c" "input_hw.c" "pins.c" "config.c" "mapper.c" "led.c" "led_pattern.c" "ir.c" "typer.c" "analog_out.c" "store.c" "hid_state.c" "hid_ble.c" "cfg_ble.c" "proto.c" "ota_hw.c" INCLUDE_DIRS "." REQUIRES esp_driver_gpio esp_driver_rmt esp_adc nvs_flash esp_system esp_timer app_update bt)
# bench self-test of the input path (drives its own pins): -DTDK_SELFTEST=1 via TAPDECK_CFLAGS
if(DEFINED ENV{TDK_SELFTEST})
    target_compile_definitions(${COMPONENT_LIB} PRIVATE TDK_SELFTEST=1)
endif()
if(DEFINED ENV{TDK_HIDDEMO})
    target_compile_definitions(${COMPONENT_LIB} PRIVATE TDK_HIDDEMO=1)
endif()
if(DEFINED ENV{TDK_TESTCRASH})
    target_compile_definitions(${COMPONENT_LIB} PRIVATE TDK_TESTCRASH=1)   # test image for the rollback test: crashes 3 s after start
endif()
if(DEFINED ENV{TDK_LOWPOWER})
    target_compile_definitions(${COMPONENT_LIB} PRIVATE TDK_LOWPOWER=1)
endif()
