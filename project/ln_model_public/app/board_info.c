#include "hal/hal_flash.h"
#include "flash_partition_table.h"
#include "ota_image.h"
#include "ota_port.h"
#include "osal/osal.h"
#include "board_info.h"

/*****************************************************************************/
/*                                MAC                                        */
/*****************************************************************************/
static uint32_t djb_hash_hexdata(const char *input, uint32_t len)
{
    uint32_t hash = 5381;
    int c = *input;

    for (uint32_t i = 0; i < len; i++)
    {
        hash = ((hash << 5) + hash) + c; /* hash * 33 + c */
        input++;
        c = *input;
    }
    return hash;
}

static void chip_uuid_generate_mac(uint8_t mac[6])
{
    uint8_t chip_uid[16] = {0};
    uint32_t hash = 0;
    hal_flash_read_unique_id(chip_uid);
    hash = djb_hash_hexdata((const char *)chip_uid, sizeof(chip_uid));
    mac[0] = 0x00;
    mac[1] = 0x50;
    mac[2] = (uint8_t)((hash) & 0xFF);
    mac[3] = (uint8_t)((hash >> 8) & 0xFF);
    mac[4] = (uint8_t)((hash >> 16) & 0xFF);
    mac[5] = (uint8_t)((hash >> 24) & 0xFF);
}

uint8_t *get_mac_addr(void)
{
    static uint8_t g_mac_addr[6] = {0x00, 0x50, 0xC2, 0x5E, 0x88, 0x99};
    static uint8_t is_generated = 0;
    if (is_generated == 0) {
        is_generated = 1;
        chip_uuid_generate_mac(g_mac_addr);
    }
    return g_mac_addr;
}

/******************************************************************************/
/*                    Generat device-id/client-id                             */
/******************************************************************************/

char *get_device_id_str(void) {
    static char device_id_str[20] = {0};
    uint8_t * mac = get_mac_addr();
    snprintf(device_id_str, sizeof(device_id_str), "%02x:%02x:%02x:%02x:%02x:%02x", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    return device_id_str;
}

char *get_client_id_str(void) {
    static char client_id_str[40] = {0};
    //7b94d69a-9808-4c59-9c9b-704333b38aff

    image_hdr_t *header = (image_hdr_t *)OS_Malloc(sizeof(image_hdr_t));
    if (header == NULL) {
        return NULL;
    }
    
    ota_port_init();
    image_header_fast_read(APP_SPACE_OFFSET, header);
    snprintf(client_id_str, sizeof(client_id_str), "%08lx-%04lx-%04lx-%02x%02x-%08lx%04x", \
            header->header_crc32, \
            ((header->img_size_orig >> 16) & 0xFFFF), \
            (header->img_size_orig & 0xFFFF), \
            header->ver.ver_major, header->ver.ver_minor, \
            header->img_crc32_orig, 0xA55A);
    OS_Free(header);

    return client_id_str;
}

