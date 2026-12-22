#include <pthread.h>
#include <string.h>
#include <stdatomic.h>
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_system.h"
#include "driver/temperature_sensor.h"
#include "devicedata.h"
#include "io_platform.h"
#include "serial_io.h"

typedef struct {
    const char *ms, *ns;
    uint8_t output[OUTPUT_SIZE];
} record_t;

static QueueHandle_t records;
static atomic_uint dropped;
static temperature_sensor_handle_t sensor;
static pthread_mutex_t io_lock = PTHREAD_MUTEX_INITIALIZER;

void platform_lock(void) { pthread_mutex_lock(&io_lock); }
void platform_unlock(void) { pthread_mutex_unlock(&io_lock); }

static void logger(void *arg) {
    record_t r;
    int64_t report = 0;
    for (;;) {
        if (xQueueReceive(records, &r, pdMS_TO_TICKS(1000))) {
            if (r.ms) ESP_LOGI("io", "MS=%s NS=%s", r.ms, r.ns);
            else ESP_LOG_BUFFER_HEX("Output", r.output, OUTPUT_SIZE);
        }
        int64_t now = esp_timer_get_time();
        if (now >= report) {
            ESP_LOGI("stats", "heap=%u minimum=%u log_drops=%u",
                     (unsigned)esp_get_free_heap_size(),
                     (unsigned)esp_get_minimum_free_heap_size(), atomic_load(&dropped));
            report = now + 60000000;
        }
    }
}

void platform_init(void) {
    records = xQueueCreate(32, sizeof(record_t));
    ESP_ERROR_CHECK(records ? ESP_OK : ESP_ERR_NO_MEM);
    ESP_ERROR_CHECK(xTaskCreatePinnedToCore(logger, "io_log", 4096, NULL, 3, NULL, 0)
                    == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
    serial_io_start();
    temperature_sensor_config_t cfg = TEMPERATURE_SENSOR_CONFIG_DEFAULT(10, 80);
    if (temperature_sensor_install(&cfg, &sensor) != ESP_OK ||
        temperature_sensor_enable(sensor) != ESP_OK) {
        sensor = NULL;
        ESP_LOGW("io", "Temperature unavailable");
    }
}

int64_t platform_time_us(void) { return esp_timer_get_time(); }
bool platform_temperature(float *c) {
    return sensor && temperature_sensor_get_celsius(sensor, c) == ESP_OK;
}

static void enqueue(const record_t *r) {
    if (!xQueueSend(records, r, 0)) atomic_fetch_add(&dropped, 1);
}

void platform_output(const uint8_t *bytes) {
    // Fast output changes would fill the UART and block the GUI replies.
    static int64_t next;
    const int64_t now = esp_timer_get_time();
    if (now < next) return;
    next = now + 100000;
    record_t r = {0};
    memcpy(r.output, bytes, sizeof r.output);
    enqueue(&r);
}

void platform_status(const char *ms, const char *ns) {
    record_t r = {.ms = ms, .ns = ns};
    enqueue(&r);
}
