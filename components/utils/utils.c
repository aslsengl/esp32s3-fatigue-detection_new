#include "utils.h"
#include "esp_system.h"
#include "esp_log.h"
#include <inttypes.h>

static const char *TAG = "UTILS";

void print_heap_size(void)
{
    ESP_LOGI(TAG, "Free Heap Size: %" PRIu32 " bytes", esp_get_free_heap_size());
}
