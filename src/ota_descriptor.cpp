#include "ota_image.h"
#include "ota_board.h"
#include "firmware_version.h"
// Referenced by the updater and retained at the IDF-defined fixed image offset.
extern const ota_image::Descriptor ns_ota_descriptor
    __attribute__((used, section(".rodata_custom_desc"), aligned(4))) = {
        "NSMONITOR-OTA1", NS_OTA_BOARD, NS_FIRMWARE_VERSION, {}
    };
