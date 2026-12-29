cmake_minimum_required(VERSION 3.16)
project(athrill_target_arm926 VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()
include(GNUInstallDirs)
include(CTest)
find_package(Threads REQUIRED)

# The Athrill core and the Arm pseudo-code, next to this checkout.
set(ATHRILL_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../athrill" CACHE PATH "Athrill core checkout")
get_filename_component(ATHRILL_SOURCE_DIR "${ATHRILL_SOURCE_DIR}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
set(ATHRILL_ARM_COMMON_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../athrill-arm-common" CACHE PATH "athrill-arm-common checkout")
get_filename_component(ATHRILL_ARM_COMMON_DIR "${ATHRILL_ARM_COMMON_DIR}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
set(ATHRILL_ADDRESS_WIDTH 32 CACHE STRING "Athrill bus address width" FORCE)
set(ATHRILL_TARGET_SUPPORTS_MULTI_INSTANCE ON)
set(ATHRILL_TARGET_HAS_INITIAL_MPU_MAP ON)
set(ATHRILL_TARGET_HAS_CONSOLE_INPUT ON)
set(ATHRILL_TARGET_HAS_STATE ON)
add_compile_definitions(ATHRILL_TARGET_HAS_STATE)
include("${ATHRILL_SOURCE_DIR}/cmake/AthrillCore.cmake")
# The Devicetree runtime and the device models, without their own tests.
set(ATHRILL_DEVICE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../athrill-device" CACHE PATH "athrill-device checkout")
get_filename_component(ATHRILL_DEVICE_DIR "${ATHRILL_DEVICE_DIR}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
if(NOT EXISTS "${ATHRILL_DEVICE_DIR}/include/athrill_device_if.h")
  message(FATAL_ERROR "athrill-device is required: set ATHRILL_DEVICE_DIR (${ATHRILL_DEVICE_DIR})")
endif()
set(_build_testing "${BUILD_TESTING}")
set(BUILD_TESTING OFF)
set(ATHRILL_DEVICE_ENABLE_TICK_SKIP ON CACHE BOOL "Use device tick contracts on ARM926")
add_subdirectory("${ATHRILL_DEVICE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/athrill-device" EXCLUDE_FROM_ALL)
set(BUILD_TESTING "${_build_testing}")
set(ATHRILL_TARGET_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/src")
# Up to this many clocks without a device tick while no device event is due.
add_compile_definitions(ATHRILL_TARGET_BATCH_CLOCKS=8192U)
add_library(athrill_arm926_config INTERFACE)
target_compile_definitions(athrill_arm926_config INTERFACE
    CPUEMU_CLOCK_BUG_FIX SEARCH_REGION_OPTIMIZE DISABLE_BUS_ACCESS_LOG
    OPTIMIZE_USE_ONLY_1CPU MINIMUM_DEVICE_CONFIG DISABLE_DEVICE_VDEV DISABLE_CAN)
target_link_libraries(athrill_arm926_config INTERFACE Threads::Threads m ${CMAKE_DL_LIBS})

set(ARM926_INCLUDES
    "${ATHRILL_SRC_DIR}" "${ATHRILL_SRC_DIR}/lib/dwarf"
    "${ATHRILL_SRC_DIR}/cpu" "${ATHRILL_SRC_DIR}/device/mpu"
    "${ATHRILL_SRC_DIR}/debugger/interaction" "${ATHRILL_SRC_DIR}/debugger/interaction/inc"
    "${ATHRILL_SRC_DIR}/debugger/executor" "${ATHRILL_SRC_DIR}/main"
    "${ATHRILL_ARM_COMMON_DIR}/include" "${ATHRILL_DEVICE_DIR}/include"
    "${ATHRILL_TARGET_SOURCE_DIR}/cpu" "${ATHRILL_TARGET_SOURCE_DIR}/cpu/config"
    "${ATHRILL_TARGET_SOURCE_DIR}/cpu/decoder" "${ATHRILL_TARGET_SOURCE_DIR}/cpu/exec"
    "${ATHRILL_TARGET_SOURCE_DIR}/device"
    "${ATHRILL_TARGET_SOURCE_DIR}/debugger/interaction/inc")
function(arm926_target name)
  athrill_apply_common_settings(${name})
  target_include_directories(${name} PRIVATE ${ARM926_INCLUDES})
  target_include_directories(${name} SYSTEM PRIVATE "${ATHRILL_SRC_DIR}/bus")
  target_link_libraries(${name} PRIVATE athrill_arm926_config)
endfunction()

add_library(athrill_main STATIC ${ATHRILL_MAIN_SOURCES})
arm926_target(athrill_main)
target_link_libraries(athrill_main PUBLIC ${ATHRILL_HAKONIWA_LIBRARIES})

add_library(athrill_cui STATIC ${ATHRILL_CUI_SOURCES})
target_include_directories(athrill_cui PRIVATE "${ATHRILL_SRC_DIR}/debugger/executor/concrete_executor/target")
arm926_target(athrill_cui)

set(ARM926_SOURCES
  src/cpu/config/cpu_config.c
  src/cpu/decoder/arm_decode.c
  src/cpu/exec/arm_exec.c
  src/cpu/exec/arm_memory.c
  src/cpu/exec/arm_state.c
  src/cpu/exec/arm_wait.c
  src/cpu/exec/arm_gen.c
  src/device/device.c
  src/device/device_host.c
  src/device/device_tree.c)
set_source_files_properties(${ARM926_SOURCES} PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra")
add_library(athrill_arm926_cpu STATIC ${ARM926_SOURCES} "${ATHRILL_SRC_DIR}/lib/dbg_log.c")
arm926_target(athrill_arm926_cpu)
option(ARM926_TRACE "Hash MMIO writes and interrupt entries for timing tests" OFF)
if(ARM926_TRACE)
  target_sources(athrill_arm926_cpu PRIVATE test/unit/trace.c)
  target_compile_definitions(athrill_arm926_cpu PRIVATE ARM926_TRACE)
  target_include_directories(athrill_arm926_cpu PRIVATE test/unit)
endif()
target_link_libraries(athrill_arm926_cpu PRIVATE athrill_device)
add_library(athrill_arm926_device STATIC ${ATHRILL_DEVICE_COMMON_SOURCES} ${ATHRILL_DEVICE_THREAD_SOURCES})
target_include_directories(athrill_arm926_device PRIVATE
  "${ATHRILL_SRC_DIR}/device/peripheral/target" "${ATHRILL_SRC_DIR}/device/peripheral/serial/fifo"
  "${ATHRILL_APL_DIR}/include")
arm926_target(athrill_arm926_device)
target_link_libraries(athrill_arm926_device PRIVATE athrill_device)
add_library(athrill_bus STATIC ${ATHRILL_BUS_SOURCES})
arm926_target(athrill_bus)
add_library(athrill_loader STATIC ${ATHRILL_LOADER_SOURCES})
arm926_target(athrill_loader)
add_library(athrill_mpu STATIC ${ATHRILL_MPU_SOURCES})
target_include_directories(athrill_mpu PRIVATE "${ATHRILL_SRC_DIR}/device/peripheral/serial/fifo" "${ATHRILL_SRC_DIR}/lib/dwarf/data_type")
arm926_target(athrill_mpu)
add_library(athrill_std STATIC ${ATHRILL_STD_COMMON_SOURCES} ${ATHRILL_STD_POSIX_SOURCES})
arm926_target(athrill_std)

add_executable(athrill3 "${ATHRILL_MAIN_ENTRY_SOURCE}")
arm926_target(athrill3)
set(ARM926_EXECUTABLE_LIBRARIES athrill_main athrill_cui athrill_arm926_cpu
  athrill_arm926_device athrill_bus athrill_loader athrill_mpu athrill_std athrill_arm926_config)
target_link_libraries(athrill3 PRIVATE ${ARM926_EXECUTABLE_LIBRARIES})
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
  # C and C++ share the CPU structures: a different layout is an error.
  target_link_options(athrill3 PRIVATE -Werror=lto-type-mismatch)
endif()
if(ATHRILL_BUILD_CPU_MODULE)
  athrill_add_cpu_module(athrill-cpu-arm926 ${ARM926_EXECUTABLE_LIBRARIES})
  arm926_target(athrill-cpu-arm926)
endif()
if(ATHRILL_HAKONIWA_RPATH)
  set_target_properties(athrill3 PROPERTIES BUILD_RPATH "${ATHRILL_HAKONIWA_RPATH}" INSTALL_RPATH "${ATHRILL_HAKONIWA_RPATH}")
endif()
install(TARGETS athrill3 RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
if(BUILD_TESTING)
  if(ATHRILL_INSTRUCTIONS_JSON)
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    add_test(NAME generate_aarch32-up-to-date
      COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tools/generate_aarch32.py"
        --check --common "${ATHRILL_ARM_COMMON_DIR}" "${ATHRILL_INSTRUCTIONS_JSON}")
  endif()
  add_executable(arm926_unit test/unit/arm926.c src/cpu/decoder/arm_decode.c
    src/cpu/exec/arm_exec.c src/cpu/exec/arm_memory.c src/cpu/exec/arm_wait.c src/cpu/exec/arm_gen.c
    src/cpu/exec/arm_state.c)
  arm926_target(arm926_unit)
  target_compile_options(arm926_unit PRIVATE -Wall -Wextra)
  add_test(NAME unit COMMAND arm926_unit)
  add_test(NAME insn COMMAND "${CMAKE_CURRENT_SOURCE_DIR}/test/run.sh" $<TARGET_FILE:athrill3> insn)
  set_tests_properties(insn PROPERTIES TIMEOUT 120)
  add_test(NAME system COMMAND "${CMAKE_CURRENT_SOURCE_DIR}/test/run.sh" $<TARGET_FILE:athrill3> system)
  find_package(Python3 COMPONENTS Interpreter REQUIRED)
  get_target_property(state_includes athrill_arm926_cpu INCLUDE_DIRECTORIES)
  get_target_property(state_defines athrill_arm926_cpu COMPILE_DEFINITIONS)
  get_target_property(state_config athrill_arm926_config INTERFACE_COMPILE_DEFINITIONS)
  list(APPEND state_includes "${CMAKE_CURRENT_SOURCE_DIR}/test/unit")
  list(APPEND state_defines ${state_config} ATHRILL_TARGET_HAS_STATE ATHRILL_TARGET_BATCH_CLOCKS=8192U
       ATHRILL_ENABLE_MULTI_INSTANCE ATHRILL_TARGET_SUPPORTS_MULTI_INSTANCE ARM926_TRACE)
  list(REMOVE_DUPLICATES state_defines)
  list(TRANSFORM state_includes PREPEND "-I")
  list(TRANSFORM state_defines PREPEND "-D")
  set(state_args
    --spec "${CMAKE_CURRENT_SOURCE_DIR}/docs" ${state_includes} ${state_defines}
    --root arm_state.c arm926_core_state TargetCoreType,ArmV5State,Arm926Wait,Arm926TlbEntry,ArmV5Translation,Arm926TlbBindings
    --root device.c target_cpu_state TargetDeviceState,DeviceNumber,DeviceRegisters
    --root device.c target_device_state Arm926Trace
    --root aintc.c athrill_aintc_fields AthrillAintc
    "${ATHRILL_TARGET_SOURCE_DIR}/cpu/exec/arm_state.c" "${ATHRILL_TARGET_SOURCE_DIR}/device/device.c"
    "${ATHRILL_DEVICE_DIR}/src/aintc.c")
  add_test(NAME state-fields COMMAND "${Python3_EXECUTABLE}" -B "${ATHRILL_DEVICE_DIR}/tools/state_fields.py" ${state_args})
  add_test(NAME state-fields-mutations COMMAND "${Python3_EXECUTABLE}" -B
    "${ATHRILL_DEVICE_DIR}/tests/test_state_fields.py" ${state_args})
  set_tests_properties(state-fields state-fields-mutations PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 60)
  add_test(NAME test_hako COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tools/test_hako.py")
  set(irq_guest "${CMAKE_CURRENT_SOURCE_DIR}/test/irq/irq.elf")
  set(ev3_board "${ATHRILL_DEVICE_DIR}/boards/lego-ev3/ev3.dtb")
  add_test(NAME irq COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test/irq/boot.py"
    $<TARGET_FILE:athrill3> "${irq_guest}" "${ev3_board}")
  add_library(arm926_test_plugin MODULE test/host_values.c)
  target_compile_definitions(arm926_test_plugin PRIVATE ATHRILL_DEVICE_STANDALONE_TYPES)
  target_include_directories(arm926_test_plugin PRIVATE "${ATHRILL_DEVICE_DIR}/include")
  target_compile_options(arm926_test_plugin PRIVATE -Wall -Wextra)
  add_dependencies(arm926_test_plugin athrill_hakoniwa_sensor)
  add_test(NAME plugins COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test/plugins.py"
    $<TARGET_FILE:athrill3> "${ev3_board}" $<TARGET_FILE:athrill_hakoniwa_sensor> $<TARGET_FILE:arm926_test_plugin>)
  if(ATHRILL_ENABLE_MULTI_INSTANCE)
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    add_test(NAME snapshot COMMAND "${Python3_EXECUTABLE}" -B
      "${CMAKE_CURRENT_SOURCE_DIR}/test/snapshot/run.py" $<TARGET_FILE:athrill3> "${ev3_board}")
    set_tests_properties(snapshot PROPERTIES TIMEOUT 180)
    set(machines "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test/machines.py" $<TARGET_FILE:athrill3>
      --irq "${irq_guest}" "${ev3_board}" --plugin $<TARGET_FILE:arm926_test_plugin>)
    add_test(NAME machines COMMAND ${machines})
    set_tests_properties(machines PROPERTIES TIMEOUT 120)
    if(ATHRILL_BUILD_CPU_MODULE)
      add_test(NAME machines-module COMMAND ${machines} --module $<TARGET_FILE:athrill-cpu-arm926>)
      set_tests_properties(machines-module PROPERTIES TIMEOUT 120)
    endif()
  endif()
endif()
