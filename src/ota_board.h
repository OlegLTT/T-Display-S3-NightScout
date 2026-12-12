#pragma once
#include "board_config.h"
#if defined(BOARD_TDISPLAY_S3)
#define NS_OTA_BOARD "tdisplay"
#define NS_OTA_CHIP 9
#elif defined(BOARD_M5CORE_S3)
#define NS_OTA_BOARD "cores3"
#define NS_OTA_CHIP 9
#else
#define NS_OTA_BOARD "m5stack"
#define NS_OTA_CHIP 0
#endif
