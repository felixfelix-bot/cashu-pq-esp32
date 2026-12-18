#include <stdio.h>
#include "esp_timer.h"
#include "esp_chip_info.h"
#include "esp_flash.h"
#include "sdkconfig.h"

void app_main(void)
{
    esp_chip_info_t chip;
    esp_chip_info(&chip);
    uint32_t sz = 0;
    esp_flash_get_size(NULL, &sz);
    printf("cashu-pq-esp32 hello: cores=%d rev=%d.%d flash=%lu MB\n",
           chip.cores, chip.revision / 100, chip.revision % 100,
           (unsigned long)(sz / (1024 * 1024)));
    printf("esp_timer_us=%lld\n", (long long)esp_timer_get_time());
}
