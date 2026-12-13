#include "ota_image.h"
#include "ota_board.h"
#include "firmware_version.h"
// Referenced by the version footer; keeps USB package identity at the fixed offset.
extern const ota_image::Descriptor ns_ota_descriptor
    __attribute__((used, section(".rodata_custom_desc"), aligned(4))) = {
        "NSMONITOR-OTA1", NS_OTA_BOARD, NS_FIRMWARE_VERSION, {}
    };
