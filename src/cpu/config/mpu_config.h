#ifndef ATHRILL_ARM926_MPU_CONFIG_H
#define ATHRILL_ARM926_MPU_CONFIG_H

#include "std_types.h"
#include "loader/elf.h"

#define MPU_CONFIG_REGION_NUM UINT_C(16)
#define MPU_ADDRESS_REGION_INX_SERIAL 0U
#ifndef EM_ARM
#define EM_ARM 40
#endif
#define ELF_MACHINE_TYPE EM_ARM

#endif
