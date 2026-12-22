/* Line protocol for the PC GUI, shared with W6300-EVB-Pico2-OpENer.
 * It uses the console UART, so the PC skips log lines between replies.
 * I                 -> I P4-VIO 1
 * G                 -> S <inputs> <outputs> <forced mask> <network state>
 * F <offset> <hex>  force input bytes, replies like G
 * R [offset length] return input bytes to automatic, replies like G
 * N                 -> N <time ms> <identity status> <state> <run/idle or -> <sessions> <connections>
 *                      <requests> <errors> <opens> <open failures> <closes> <timeouts> <last event>
 * C <index>         -> C <type> <state> <class> <multicast> <ip> <vendor> <originator serial> <serial>
 *                      <O>T instance> <T>O instance> <O>T id> <T>O id> <O>T us> <T>O us>
 *                      <multiplier> <watchdog ms> <received sequence> <sent sequence>, from the last N
 * L <number>        -> L <number> <time ms> <kind> <service> <class> <general> <extended> <ip>
 * Anything else     -> E
 */
#include <inttypes.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "driver/uart.h"
#include "driver/uart_vfs.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "eip_status.h"
#include "serial_io.h"
#include "virtual_io.h"

#define PORT CONFIG_ESP_CONSOLE_UART_NUM

static eip_status eip; // Used only by this thread.

static void reply(const char *text) {
    // One write keeps the reply whole. The leading newline ends an unfinished log line.
    char line[224];
    const int length = snprintf(line, sizeof line, "\n%s\n", text);
    if (length > 0 && length < (int)sizeof line) uart_write_bytes(PORT, line, length);
}

static void to_hex(const uint8_t *data, size_t len, char *text) {
    for (size_t i = 0; i < len; ++i) snprintf(text + 2 * i, 3, "%02x", data[i]);
}

static int digit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    c |= 0x20;
    return c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

static bool from_hex(const char *text, uint8_t *data, size_t len) {
    for (size_t i = 0; i < len; ++i) {
        const int high = digit(text[2 * i]), low = digit(text[2 * i + 1]);
        if (high < 0 || low < 0) return false;
        data[i] = high << 4 | low;
    }
    return true;
}

static void reply_state(void) {
    virtual_io_state state;
    char inputs[2 * INPUT_SIZE + 1], outputs[2 * OUTPUT_SIZE + 1], line[80];
    virtual_io_snapshot(&state);
    to_hex(state.inputs, sizeof state.inputs, inputs);
    to_hex(state.outputs, sizeof state.outputs, outputs);
    snprintf(line, sizeof line, "S %s %s %04x %d", inputs, outputs, state.forced, state.network);
    reply(line);
}

static bool parse_number(char **cursor, size_t *value) {
    char *end;
    if (**cursor < '0' || **cursor > '9') return false;
    *value = strtoul(*cursor, &end, 10);
    if (*end == ' ') ++end;
    *cursor = end;
    return true;
}

static bool force(char *args) {
    uint8_t data[INPUT_SIZE];
    size_t offset, digits;
    if (!parse_number(&args, &offset)) return false;
    digits = strlen(args);
    if (digits == 0 || digits % 2 || digits > 2 * sizeof data) return false;
    return from_hex(args, data, digits / 2) &&
           virtual_io_force(offset, data, digits / 2);
}

static bool release(char *args) {
    size_t offset, len;
    if (!*args) return virtual_io_release(0, INPUT_SIZE);
    return parse_number(&args, &offset) && parse_number(&args, &len) && !*args &&
           virtual_io_release(offset, len);
}

static void reply_status(void) {
    char line[200], run_idle[9] = "-";
    eip_status_get(&eip);
    if (eip.run_idle_received) snprintf(run_idle, sizeof run_idle, "%" PRIx32, eip.run_idle);
    snprintf(line, sizeof line, "N %" PRIu32 " %04x %u %s %u %u %" PRIu32 " %" PRIu32 " %" PRIu32 " %" PRIu32 " %" PRIu32 " %" PRIu32 " %" PRIu32, eip.time_ms, eip.status,
             eip.device_state, run_idle, eip.sessions, eip.connections, eip.requests, eip.errors,
             eip.opens, eip.open_failures, eip.closes, eip.timeouts, eip.last_event);
    reply(line);
}

static bool reply_connection(char *args) {
    char line[200];
    size_t index;
    if (!parse_number(&args, &index) || *args || index >= eip.connections) return false;
    const eip_connection *c = &eip.connection[index];
    const uint8_t *ip = (const uint8_t *)&c->ip;
    snprintf(line, sizeof line, "C %u %u %u %u %u.%u.%u.%u %u %08" PRIx32 " %04x %u %u %08" PRIx32 " %08" PRIx32
             " %" PRIu32 " %" PRIu32 " %u %" PRIu32 " %" PRIu32 " %" PRIu32,
             c->type, c->state, c->transport_class, c->multicast, ip[0], ip[1], ip[2], ip[3], c->vendor,
             c->originator_serial, c->serial, c->consumed_instance, c->produced_instance, c->o_to_t_id,
             c->t_to_o_id, c->o_to_t_rpi, c->t_to_o_rpi, c->multiplier, c->watchdog_ms,
             c->received_sequence, c->sent_sequence);
    reply(line);
    return true;
}

static bool reply_event(char *args) {
    char line[100];
    size_t number;
    eip_event e;
    if (!parse_number(&args, &number) || *args || !eip_event_get(number, &e)) return false;
    const uint8_t *ip = (const uint8_t *)&e.ip;
    snprintf(line, sizeof line, "L %" PRIu32 " %" PRIu32 " %u %02x %u %02x %04x %u.%u.%u.%u", e.number, e.time_ms, e.kind,
             e.service, e.class_id, e.general, e.extended, ip[0], ip[1], ip[2], ip[3]);
    reply(line);
    return true;
}

static void execute(char *line) {
    char *args = line[1] == ' ' ? line + 2 : line + 1;
    if (!strcmp(line, "I")) reply("I P4-VIO 1");
    else if (!strcmp(line, "G") || (line[0] == 'F' && line[1] == ' ' && force(args)) ||
             (line[0] == 'R' && (!line[1] || line[1] == ' ') && release(args))) reply_state();
    else if (!strcmp(line, "N")) reply_status();
    else if (line[0] == 'C' && line[1] == ' ' && reply_connection(args)) return;
    else if (line[0] == 'L' && line[1] == ' ' && reply_event(args)) return;
    else reply("E");
}

static void serial_io_task(void *arg) {
    char line[64];
    size_t used = 0;
    bool overflow = false;
    for (;;) {
        char ch;
        if (uart_read_bytes(PORT, &ch, 1, portMAX_DELAY) != 1 || ch == '\r') continue;
        if (ch != '\n') {
            if (used < sizeof line - 1) line[used++] = ch;
            else overflow = true;
            continue;
        }
        line[used] = 0;
        if (overflow) reply("E");
        else if (used) execute(line);
        used = 0;
        overflow = false;
    }
}

void serial_io_start(void) {
    ESP_ERROR_CHECK(uart_driver_install(PORT, 256, 1024, 0, NULL, 0));
    uart_vfs_dev_use_driver(PORT); // Logs and replies share the driver lock.
    // Core 0, below the logger and away from OpENer on core 1.
    ESP_ERROR_CHECK(xTaskCreatePinnedToCore(serial_io_task, "serial_io", 4096, NULL, 2, NULL, 0)
                    == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
}
