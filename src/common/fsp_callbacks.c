#include "hal_data.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "collect/smell_collect.h"
#include "common/app_config.h"
#include "common/cloud_sync.h"
#include "FreeRTOS.h"
#include "task.h"
#include "SEGGER_RTT/SEGGER_RTT.h"

#define ESP32_RX_RING_BYTES              (8192U)
#define ESP32_RX_RING_MASK               (ESP32_RX_RING_BYTES - 1U)
#define ESP32_AT_LINE_BYTES              (256U)
#define ESP32_HTTP_HEADER_BYTES          (384U)
#define ESP32_HTTP_RESPONSE_BYTES        (8192U)
#define ESP32_SEND_CHUNK_BYTES           (256U)
#define CLOUD_SYNC_TASK_STACK_WORDS      (4096U)
#define CLOUD_SYNC_RECORD_JSON_BYTES     (8192U)
#define CLOUD_SYNC_HTTP_PORT_TEXT        "5000"

#define CLOUD_SYNC_ERR_BUSY              (-1)
#define CLOUD_SYNC_ERR_UART_OPEN         (-2)
#define CLOUD_SYNC_ERR_AT_TIMEOUT        (-3)
#define CLOUD_SYNC_ERR_WIFI              (-4)
#define CLOUD_SYNC_ERR_TCP               (-5)
#define CLOUD_SYNC_ERR_SEND              (-6)
#define CLOUD_SYNC_ERR_RESPONSE          (-7)
#define CLOUD_SYNC_ERR_JSON              (-8)

static void cloud_sync_task(void * p_context);
static void cloud_sync_snapshot_set_state(cloud_sync_state_t state, int32_t error_code, char const * p_error);
static void cloud_sync_snapshot_set_state_if_current(uint32_t generation,
                                                     cloud_sync_state_t state,
                                                     int32_t error_code,
                                                     char const * p_error);
static void cloud_sync_snapshot_set_success(cloud_sync_snapshot_t const * p_result);
static void cloud_sync_snapshot_set_success_if_current(uint32_t generation, cloud_sync_snapshot_t const * p_result);
static bool cloud_sync_generation_is_current(uint32_t generation);
static void cloud_uart_callback(uart_callback_args_t * p_args);
static void esp32_ring_push(uint8_t data);
static bool esp32_ring_pop(uint8_t * p_data);
static void esp32_ring_flush(void);
static bool esp32_uart_open(void);
static void esp32_uart_read_arm(void);
static bool esp32_uart_write(uint8_t const * p_data, size_t bytes, uint32_t timeout_ms);
static bool esp32_send_text(char const * p_text, uint32_t timeout_ms);
static bool esp32_send_command(char const * p_command,
                               char const * p_expect,
                               uint32_t timeout_ms,
                               char * p_response,
                               size_t response_size);
static bool esp32_wait_for(char const * p_expect, uint32_t timeout_ms, char * p_response, size_t response_size);
static bool esp32_at_test(void);
static bool esp32_wifi_connect(void);
static bool esp32_tcp_open(void);
static void esp32_tcp_close_quiet(void);
static bool esp32_http_post(char const * p_json, char * p_response, size_t response_size);
static bool esp32_http_collect_response(char * p_response, size_t response_size, uint32_t timeout_ms);
static bool cloud_parse_response(char const * p_response, cloud_sync_snapshot_t * p_result);
static bool cloud_json_bool_true(char const * p_json, char const * p_key);
static bool cloud_json_extract_string(char const * p_json, char const * p_key, char * p_dst, size_t dst_size);
static bool cloud_json_extract_compare_items(char const * p_json, cloud_sync_snapshot_t * p_result);
static int32_t cloud_json_hex_value(char value);
static bool cloud_json_append_utf8(char * p_dst, size_t dst_size, size_t * p_used, uint32_t codepoint);
static char const * cloud_find_http_body(char const * p_response);
static char const * cloud_find_text(char const * p_text, char const * p_pattern);
static void cloud_copy_text(char * p_dst, size_t dst_size, char const * p_src);

static volatile uint16_t g_esp32_rx_head;
static volatile uint16_t g_esp32_rx_tail;
static volatile uint32_t g_esp32_rx_byte_count;
static volatile uint32_t g_esp32_uart_errors;
static volatile uint32_t g_esp32_rx_overflow_count;
static volatile bool g_esp32_tx_complete = true;
static bool g_esp32_uart_ready;
static uint8_t g_esp32_rx_ring[ESP32_RX_RING_BYTES];
static uint8_t g_esp32_rx_byte;

static StaticTask_t g_cloud_sync_task_memory;
static StackType_t g_cloud_sync_task_stack[CLOUD_SYNC_TASK_STACK_WORDS];
static TaskHandle_t g_cloud_sync_task;
static bool g_cloud_sync_started;
static char g_cloud_sync_pending_json[CLOUD_SYNC_RECORD_JSON_BYTES];
static char g_cloud_sync_response[ESP32_HTTP_RESPONSE_BYTES];
static cloud_sync_snapshot_t g_cloud_sync_snapshot;
static uint32_t g_cloud_sync_generation;
static uint32_t g_cloud_sync_pending_generation;

void uart0_callback(uart_callback_args_t * p_args)
{
    cloud_uart_callback(p_args);
}

void uart9_callback(uart_callback_args_t * p_args)
{
    cloud_uart_callback(p_args);
}

static void cloud_uart_callback(uart_callback_args_t * p_args)
{
    if (NULL == p_args)
    {
        return;
    }

    if (UART_EVENT_RX_CHAR == p_args->event)
    {
        esp32_ring_push((uint8_t) p_args->data);
    }
    else if (UART_EVENT_RX_COMPLETE == p_args->event)
    {
        esp32_ring_push(g_esp32_rx_byte);
        esp32_uart_read_arm();
    }
    else if (UART_EVENT_TX_COMPLETE == p_args->event)
    {
        g_esp32_tx_complete = true;
    }
    else if ((UART_EVENT_ERR_PARITY == p_args->event) ||
             (UART_EVENT_ERR_FRAMING == p_args->event) ||
             (UART_EVENT_ERR_OVERFLOW == p_args->event) ||
             (UART_EVENT_BREAK_DETECT == p_args->event))
    {
        g_esp32_uart_errors++;
    }
}

void cloud_sync_init(void)
{
    if (g_cloud_sync_started)
    {
        return;
    }

    memset(&g_cloud_sync_snapshot, 0, sizeof(g_cloud_sync_snapshot));
    g_cloud_sync_snapshot.state = CLOUD_SYNC_STATE_IDLE;

    g_cloud_sync_task = xTaskCreateStatic(cloud_sync_task,
                                          "cloud",
                                          CLOUD_SYNC_TASK_STACK_WORDS,
                                          NULL,
                                          tskIDLE_PRIORITY + 1,
                                          g_cloud_sync_task_stack,
                                          &g_cloud_sync_task_memory);
    g_cloud_sync_started = (NULL != g_cloud_sync_task);
}

void cloud_sync_reset_session(void)
{
    uint32_t sequence;

    cloud_sync_init();

    taskENTER_CRITICAL();
    sequence = g_cloud_sync_snapshot.sequence + 1U;
    g_cloud_sync_generation++;
    g_cloud_sync_pending_generation = g_cloud_sync_generation;
    memset(g_cloud_sync_pending_json, 0, sizeof(g_cloud_sync_pending_json));
    memset(&g_cloud_sync_snapshot, 0, sizeof(g_cloud_sync_snapshot));
    g_cloud_sync_snapshot.state = CLOUD_SYNC_STATE_IDLE;
    g_cloud_sync_snapshot.sequence = sequence;
    taskEXIT_CRITICAL();
}

bool cloud_sync_submit_record(char const * p_json)
{
    size_t json_bytes;

    if (NULL == p_json)
    {
        return false;
    }

    cloud_sync_init();
    if (NULL == g_cloud_sync_task)
    {
        return false;
    }

    json_bytes = strlen(p_json);
    if ((0U == json_bytes) || (json_bytes >= sizeof(g_cloud_sync_pending_json)))
    {
        cloud_sync_snapshot_set_state(CLOUD_SYNC_STATE_FAILED, CLOUD_SYNC_ERR_JSON, "record json too large");
        return false;
    }

    taskENTER_CRITICAL();
    if ((CLOUD_SYNC_STATE_PENDING == g_cloud_sync_snapshot.state) ||
        (CLOUD_SYNC_STATE_ESP32_INIT == g_cloud_sync_snapshot.state) ||
        (CLOUD_SYNC_STATE_WIFI_CONNECTING == g_cloud_sync_snapshot.state) ||
        (CLOUD_SYNC_STATE_UPLOADING == g_cloud_sync_snapshot.state))
    {
        taskEXIT_CRITICAL();
        return false;
    }

    memcpy(g_cloud_sync_pending_json, p_json, json_bytes + 1U);
    g_cloud_sync_pending_generation = g_cloud_sync_generation;
    g_cloud_sync_snapshot.state = CLOUD_SYNC_STATE_PENDING;
    g_cloud_sync_snapshot.ok = false;
    g_cloud_sync_snapshot.error_code = 0;
    g_cloud_sync_snapshot.error[0] = '\0';
    g_cloud_sync_snapshot.record_id[0] = '\0';
    g_cloud_sync_snapshot.last_summary[0] = '\0';
    g_cloud_sync_snapshot.previous_main_tendency[0] = '\0';
    g_cloud_sync_snapshot.previous_evidence_level[0] = '\0';
    g_cloud_sync_snapshot.previous_wangzhen[0] = '\0';
    g_cloud_sync_snapshot.previous_wenzhen_audio[0] = '\0';
    g_cloud_sync_snapshot.previous_wenzhen_question[0] = '\0';
    g_cloud_sync_snapshot.previous_qiezhen[0] = '\0';
    g_cloud_sync_snapshot.compare_title[0] = '\0';
    g_cloud_sync_snapshot.compare_item_count = 0U;
    g_cloud_sync_snapshot.advice_recommended = false;
    g_cloud_sync_snapshot.advice_reason[0] = '\0';
    g_cloud_sync_snapshot.qrcode_url[0] = '\0';
    g_cloud_sync_snapshot.raw_response[0] = '\0';
    g_cloud_sync_snapshot.sequence++;
    taskEXIT_CRITICAL();

    (void) xTaskNotifyGive(g_cloud_sync_task);
    return true;
}

void cloud_sync_snapshot_get(cloud_sync_snapshot_t * p_snapshot)
{
    if (NULL == p_snapshot)
    {
        return;
    }

    taskENTER_CRITICAL();
    *p_snapshot = g_cloud_sync_snapshot;
    taskEXIT_CRITICAL();
}

char const * cloud_sync_state_text(cloud_sync_state_t state)
{
    switch (state)
    {
        case CLOUD_SYNC_STATE_IDLE:
            return "未同步";
        case CLOUD_SYNC_STATE_PENDING:
            return "等待同步";
        case CLOUD_SYNC_STATE_ESP32_INIT:
            return "检测ESP32";
        case CLOUD_SYNC_STATE_WIFI_CONNECTING:
            return "连接WiFi";
        case CLOUD_SYNC_STATE_UPLOADING:
            return "上传云端";
        case CLOUD_SYNC_STATE_SUCCESS:
            return "已同步云端";
        case CLOUD_SYNC_STATE_FAILED:
            return "同步失败";
        default:
            return "未知状态";
    }
}

static void cloud_sync_task(void * p_context)
{
    FSP_PARAMETER_NOT_USED(p_context);

    for (;;)
    {
        (void) ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

        uint32_t const generation = g_cloud_sync_pending_generation;
        if (!cloud_sync_generation_is_current(generation))
        {
            continue;
        }

        cloud_sync_snapshot_set_state_if_current(generation, CLOUD_SYNC_STATE_ESP32_INIT, 0, "");
        if (!esp32_uart_open() || !esp32_at_test())
        {
            cloud_sync_snapshot_set_state_if_current(generation,
                                                     CLOUD_SYNC_STATE_FAILED,
                                                     CLOUD_SYNC_ERR_AT_TIMEOUT,
                                                     "ESP32 AT timeout");
            continue;
        }

        cloud_sync_snapshot_set_state_if_current(generation, CLOUD_SYNC_STATE_WIFI_CONNECTING, 0, "");
        if (!esp32_wifi_connect())
        {
            cloud_sync_snapshot_set_state_if_current(generation,
                                                     CLOUD_SYNC_STATE_FAILED,
                                                     CLOUD_SYNC_ERR_WIFI,
                                                     "WiFi connect failed");
            continue;
        }

        cloud_sync_snapshot_set_state_if_current(generation, CLOUD_SYNC_STATE_UPLOADING, 0, "");
        memset(g_cloud_sync_response, 0, sizeof(g_cloud_sync_response));
        if (!esp32_http_post(g_cloud_sync_pending_json, g_cloud_sync_response, sizeof(g_cloud_sync_response)))
        {
            cloud_sync_snapshot_set_state_if_current(generation,
                                                     CLOUD_SYNC_STATE_FAILED,
                                                     CLOUD_SYNC_ERR_SEND,
                                                     "HTTP upload failed");
            continue;
        }

        cloud_sync_snapshot_t result;
        memset(&result, 0, sizeof(result));
        if (!cloud_parse_response(g_cloud_sync_response, &result))
        {
            result.state = CLOUD_SYNC_STATE_FAILED;
            result.ok = false;
            result.error_code = CLOUD_SYNC_ERR_RESPONSE;
            cloud_copy_text(result.error, sizeof(result.error), "uploaded but response parse failed");
            cloud_copy_text(result.raw_response, sizeof(result.raw_response), g_cloud_sync_response);
            cloud_sync_snapshot_set_success_if_current(generation, &result);
            continue;
        }

        result.state = CLOUD_SYNC_STATE_SUCCESS;
        result.ok = true;
        result.error_code = 0;
        cloud_sync_snapshot_set_success_if_current(generation, &result);
    }
}

static void cloud_sync_snapshot_set_state(cloud_sync_state_t state, int32_t error_code, char const * p_error)
{
    taskENTER_CRITICAL();
    g_cloud_sync_snapshot.state = state;
    g_cloud_sync_snapshot.error_code = error_code;
    if ((NULL != p_error) && ('\0' != p_error[0]))
    {
        cloud_copy_text(g_cloud_sync_snapshot.error, sizeof(g_cloud_sync_snapshot.error), p_error);
    }
    taskEXIT_CRITICAL();

    SEGGER_RTT_printf(0, "CLOUD_SYNC_STATE=%s err=%ld\r\n", cloud_sync_state_text(state), (long) error_code);
}

static void cloud_sync_snapshot_set_state_if_current(uint32_t generation,
                                                     cloud_sync_state_t state,
                                                     int32_t error_code,
                                                     char const * p_error)
{
    if (!cloud_sync_generation_is_current(generation))
    {
        return;
    }

    cloud_sync_snapshot_set_state(state, error_code, p_error);
}

static void cloud_sync_snapshot_set_success(cloud_sync_snapshot_t const * p_result)
{
    if (NULL == p_result)
    {
        return;
    }

    taskENTER_CRITICAL();
    uint32_t const sequence = g_cloud_sync_snapshot.sequence;
    g_cloud_sync_snapshot = *p_result;
    g_cloud_sync_snapshot.sequence = sequence + 1U;
    taskEXIT_CRITICAL();
}

static void cloud_sync_snapshot_set_success_if_current(uint32_t generation, cloud_sync_snapshot_t const * p_result)
{
    if (!cloud_sync_generation_is_current(generation))
    {
        return;
    }

    cloud_sync_snapshot_set_success(p_result);
}

static bool cloud_sync_generation_is_current(uint32_t generation)
{
    bool is_current;

    taskENTER_CRITICAL();
    is_current = (generation == g_cloud_sync_generation);
    taskEXIT_CRITICAL();

    return is_current;
}

static void esp32_ring_push(uint8_t data)
{
    uint16_t const next = (uint16_t) ((g_esp32_rx_head + 1U) & ESP32_RX_RING_MASK);
    if (next == g_esp32_rx_tail)
    {
        g_esp32_rx_overflow_count++;
        return;
    }

    g_esp32_rx_ring[g_esp32_rx_head] = data;
    g_esp32_rx_head = next;
    g_esp32_rx_byte_count++;
}

static bool esp32_ring_pop(uint8_t * p_data)
{
    if ((NULL == p_data) || (g_esp32_rx_tail == g_esp32_rx_head))
    {
        return false;
    }

    *p_data = g_esp32_rx_ring[g_esp32_rx_tail];
    g_esp32_rx_tail = (uint16_t) ((g_esp32_rx_tail + 1U) & ESP32_RX_RING_MASK);
    return true;
}

static void esp32_ring_flush(void)
{
    g_esp32_rx_tail = g_esp32_rx_head;
}

static bool esp32_uart_open(void)
{
    fsp_err_t err;

    if (g_esp32_uart_ready)
    {
        return true;
    }

    err = APP_CLOUD_UART_INSTANCE.p_api->open(APP_CLOUD_UART_INSTANCE.p_ctrl, APP_CLOUD_UART_INSTANCE.p_cfg);
    if ((FSP_SUCCESS != err) && (FSP_ERR_ALREADY_OPEN != err))
    {
        SEGGER_RTT_printf(0, "ESP32 %s open failed: %ld\r\n", APP_CLOUD_UART_NAME, (long) err);
        cloud_sync_snapshot_set_state(CLOUD_SYNC_STATE_FAILED, CLOUD_SYNC_ERR_UART_OPEN, "cloud UART open failed");
        return false;
    }

    g_esp32_uart_ready = true;
    esp32_ring_flush();
    esp32_uart_read_arm();
    return true;
}

static void esp32_uart_read_arm(void)
{
    if (!g_esp32_uart_ready)
    {
        return;
    }

    fsp_err_t const err = APP_CLOUD_UART_INSTANCE.p_api->read(APP_CLOUD_UART_INSTANCE.p_ctrl,
                                                              &g_esp32_rx_byte,
                                                              1U);
    if ((FSP_SUCCESS != err) && (FSP_ERR_IN_USE != err))
    {
        g_esp32_uart_errors++;
    }
}

static bool esp32_uart_write(uint8_t const * p_data, size_t bytes, uint32_t timeout_ms)
{
    size_t offset = 0U;
    TickType_t const deadline = xTaskGetTickCount() + pdMS_TO_TICKS(timeout_ms);

    if ((NULL == p_data) || (0U == bytes))
    {
        return true;
    }

    while (offset < bytes)
    {
        size_t const chunk = ((bytes - offset) > ESP32_SEND_CHUNK_BYTES) ? ESP32_SEND_CHUNK_BYTES : (bytes - offset);
        g_esp32_tx_complete = false;
        fsp_err_t const err = APP_CLOUD_UART_INSTANCE.p_api->write(APP_CLOUD_UART_INSTANCE.p_ctrl,
                                                                   &p_data[offset],
                                                                   (uint32_t) chunk);
        if (FSP_SUCCESS != err)
        {
            SEGGER_RTT_printf(0, "ESP32 %s write failed: %ld\r\n", APP_CLOUD_UART_NAME, (long) err);
            return false;
        }

        while (!g_esp32_tx_complete)
        {
            if ((int32_t) (xTaskGetTickCount() - deadline) >= 0)
            {
                return false;
            }
            vTaskDelay(pdMS_TO_TICKS(1U));
        }

        offset += chunk;
    }

    return true;
}

static bool esp32_send_text(char const * p_text, uint32_t timeout_ms)
{
    return esp32_uart_write((uint8_t const *) p_text, strlen(p_text), timeout_ms);
}

static bool esp32_send_command(char const * p_command,
                               char const * p_expect,
                               uint32_t timeout_ms,
                               char * p_response,
                               size_t response_size)
{
    char line[ESP32_AT_LINE_BYTES];

    if (NULL == p_command)
    {
        return false;
    }

    esp32_ring_flush();
    (void) snprintf(line, sizeof(line), "%s\r\n", p_command);
#if (APP_CLOUD_DEBUG_VERBOSE)
    SEGGER_RTT_printf(0, "ESP32_AT_TX: %s\r\n", p_command);
#endif
    if (!esp32_send_text(line, timeout_ms))
    {
        return false;
    }

    if (NULL == p_expect)
    {
        return true;
    }

    return esp32_wait_for(p_expect, timeout_ms, p_response, response_size);
}

static bool esp32_wait_for(char const * p_expect, uint32_t timeout_ms, char * p_response, size_t response_size)
{
    size_t used = 0U;
    uint8_t data;
    TickType_t const deadline = xTaskGetTickCount() + pdMS_TO_TICKS(timeout_ms);

    if ((NULL != p_response) && (response_size > 0U))
    {
        p_response[0] = '\0';
    }

    while ((int32_t) (xTaskGetTickCount() - deadline) < 0)
    {
        while (esp32_ring_pop(&data))
        {
            if ((NULL != p_response) && (used + 1U < response_size))
            {
                p_response[used++] = (char) data;
                p_response[used] = '\0';
            }

            if ((NULL != p_expect) && (NULL != p_response) && (NULL != strstr(p_response, p_expect)))
            {
#if (APP_CLOUD_DEBUG_VERBOSE)
                SEGGER_RTT_printf(0, "ESP32_AT_RX_MATCH: %s\r\n", p_expect);
#endif
                return true;
            }
        }
        vTaskDelay(pdMS_TO_TICKS(2U));
    }

    if ((NULL != p_response) && (used > 0U))
    {
#if (APP_CLOUD_DEBUG_VERBOSE)
        SEGGER_RTT_WriteString(0, "ESP32_AT_RX_TIMEOUT_PARTIAL:\r\n");
        SEGGER_RTT_Write(0, p_response, (unsigned) used);
        SEGGER_RTT_WriteString(0, "\r\n");
#endif
    }
    SEGGER_RTT_printf(0,
                      "ESP32_AT_TIMEOUT expect=%s used=%u rx_total=%lu uart_err=%lu overflow=%lu head=%u tail=%u\r\n",
                      (NULL != p_expect) ? p_expect : "-",
                      (unsigned int) used,
                      (unsigned long) g_esp32_rx_byte_count,
                      (unsigned long) g_esp32_uart_errors,
                      (unsigned long) g_esp32_rx_overflow_count,
                      (unsigned int) g_esp32_rx_head,
                      (unsigned int) g_esp32_rx_tail);
    return false;
}

static bool esp32_at_test(void)
{
    char response[ESP32_AT_LINE_BYTES];

    for (uint32_t i = 0U; i < 3U; i++)
    {
        if (esp32_send_command("AT", "OK", 1000U, response, sizeof(response)))
        {
            (void) esp32_send_command("ATE0", "OK", 1000U, response, sizeof(response));
            return true;
        }
        vTaskDelay(pdMS_TO_TICKS(200U));
    }

    return false;
}

static bool esp32_wifi_connect(void)
{
    char command[ESP32_AT_LINE_BYTES];
    char response[ESP32_AT_LINE_BYTES * 2U];

    esp32_tcp_close_quiet();
    if (!esp32_send_command("AT+CWMODE=1", "OK", 2000U, response, sizeof(response)))
    {
        return false;
    }

    (void) esp32_send_command("AT+CWQAP", "OK", 1500U, response, sizeof(response));
    (void) snprintf(command, sizeof(command), "AT+CWLAP=\"%s\"", APP_CLOUD_WIFI_SSID);
    if (esp32_send_command(command, "OK", 10000U, response, sizeof(response)))
    {
#if (APP_CLOUD_DEBUG_VERBOSE)
        SEGGER_RTT_WriteString(0, "ESP32_CWLAP_TARGET_BEGIN\r\n");
        SEGGER_RTT_Write(0, response, (unsigned) strlen(response));
        SEGGER_RTT_WriteString(0, "\r\nESP32_CWLAP_TARGET_END\r\n");
#endif
    }
    else
    {
        SEGGER_RTT_WriteString(0, "ESP32_CWLAP_TARGET_TIMEOUT_OR_NOT_FOUND\r\n");
    }

    (void) snprintf(command,
                    sizeof(command),
                    "AT+CWJAP=\"%s\",\"%s\"",
                    APP_CLOUD_WIFI_SSID,
                    APP_CLOUD_WIFI_PASSWORD);

    if (!esp32_send_command(command, "WIFI GOT IP", 20000U, response, sizeof(response)))
    {
        if (NULL == strstr(response, "OK"))
        {
            return false;
        }
    }

    if (esp32_send_command("AT+CIFSR", "OK", 3000U, response, sizeof(response)))
    {
#if (APP_CLOUD_DEBUG_VERBOSE)
        SEGGER_RTT_WriteString(0, "ESP32_IP_INFO_BEGIN\r\n");
        SEGGER_RTT_Write(0, response, (unsigned) strlen(response));
        SEGGER_RTT_WriteString(0, "\r\nESP32_IP_INFO_END\r\n");
#endif
    }

    return true;
}

static bool esp32_tcp_open(void)
{
    char command[ESP32_AT_LINE_BYTES];
    char response[ESP32_AT_LINE_BYTES * 2U];

    esp32_tcp_close_quiet();
    (void) snprintf(command,
                    sizeof(command),
                    "AT+CIPSTART=\"TCP\",\"%s\",%u",
                    APP_CLOUD_HOST,
                    (unsigned int) APP_CLOUD_PORT);
    return esp32_send_command(command, "CONNECT", 8000U, response, sizeof(response)) ||
           (NULL != strstr(response, "ALREADY CONNECTED"));
}

static void esp32_tcp_close_quiet(void)
{
    char response[ESP32_AT_LINE_BYTES];

    (void) esp32_send_command("AT+CIPCLOSE", NULL, 500U, NULL, 0U);
    (void) esp32_wait_for("OK", 1200U, response, sizeof(response));
    vTaskDelay(pdMS_TO_TICKS(300U));
    esp32_ring_flush();
}

static bool esp32_http_post(char const * p_json, char * p_response, size_t response_size)
{
    char header[ESP32_HTTP_HEADER_BYTES];
    char command[ESP32_AT_LINE_BYTES];
    char at_response[ESP32_AT_LINE_BYTES * 2U];
    size_t json_bytes;
    size_t header_bytes;
    size_t total_bytes;

    if (NULL == p_json)
    {
        return false;
    }

    if (!esp32_tcp_open())
    {
        return false;
    }

    json_bytes = strlen(p_json);
    header_bytes = (size_t) snprintf(header,
                                     sizeof(header),
                                     "POST /api/upload-record HTTP/1.1\r\n"
                                     "Host: %s:%u\r\n"
                                     "Content-Type: application/json; charset=utf-8\r\n"
                                     "Content-Length: %u\r\n"
                                     "Connection: close\r\n"
                                     "\r\n",
                                     APP_CLOUD_HOST,
                                     (unsigned int) APP_CLOUD_PORT,
                                     (unsigned int) json_bytes);
    if ((0U == header_bytes) || (header_bytes >= sizeof(header)))
    {
        return false;
    }

    total_bytes = header_bytes + json_bytes;
    (void) snprintf(command, sizeof(command), "AT+CIPSEND=%u", (unsigned int) total_bytes);
    if (!esp32_send_command(command, ">", 5000U, at_response, sizeof(at_response)))
    {
        return false;
    }

    SEGGER_RTT_printf(0, "ESP32_HTTP_POST bytes=%u json=%u\r\n",
                      (unsigned int) total_bytes,
                      (unsigned int) json_bytes);

    if (!esp32_uart_write((uint8_t const *) header, header_bytes, 5000U))
    {
        return false;
    }

    if (!esp32_uart_write((uint8_t const *) p_json, json_bytes, 15000U))
    {
        return false;
    }

    if (!esp32_wait_for("SEND OK", 10000U, at_response, sizeof(at_response)))
    {
        return false;
    }

    return esp32_http_collect_response(p_response, response_size, 15000U);
}

static bool esp32_http_collect_response(char * p_response, size_t response_size, uint32_t timeout_ms)
{
    size_t used = 0U;
    uint8_t data;
    bool saw_closed = false;
    TickType_t const deadline = xTaskGetTickCount() + pdMS_TO_TICKS(timeout_ms);

    if ((NULL == p_response) || (0U == response_size))
    {
        return false;
    }

    p_response[0] = '\0';
    while ((int32_t) (xTaskGetTickCount() - deadline) < 0)
    {
        while (esp32_ring_pop(&data))
        {
            if (used + 1U < response_size)
            {
                p_response[used++] = (char) data;
                p_response[used] = '\0';
            }

            if ((NULL != strstr(p_response, "CLOSED")) || (NULL != strstr(p_response, "Recv") && (NULL != strstr(p_response, "bytes"))))
            {
                saw_closed = true;
            }
        }

        if (saw_closed && (NULL != cloud_find_http_body(p_response)))
        {
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(5U));
    }

    bool const has_body = (NULL != cloud_find_http_body(p_response));
    SEGGER_RTT_printf(0,
                      "ESP32_HTTP_RESPONSE bytes=%u body=%s\r\n",
                      (unsigned int) strlen(p_response),
                      has_body ? "yes" : "no");
#if (APP_CLOUD_DEBUG_VERBOSE)
    SEGGER_RTT_WriteString(0, "ESP32_HTTP_RESPONSE_BEGIN\r\n");
    SEGGER_RTT_Write(0, p_response, (unsigned) strlen(p_response));
    SEGGER_RTT_WriteString(0, "\r\nESP32_HTTP_RESPONSE_END\r\n");
#endif
    return has_body;
}

static bool cloud_parse_response(char const * p_response, cloud_sync_snapshot_t * p_result)
{
    char const * p_body;
    char const * p_json;

    if ((NULL == p_response) || (NULL == p_result))
    {
        return false;
    }

    p_body = cloud_find_http_body(p_response);
    p_json = (NULL != p_body) ? p_body : p_response;
    p_json = strchr(p_json, '{');
    if (NULL == p_json)
    {
        return false;
    }

    cloud_copy_text(p_result->raw_response, sizeof(p_result->raw_response), p_json);
    if (!cloud_json_bool_true(p_json, "\"ok\""))
    {
        (void) cloud_json_extract_string(p_json, "\"error\"", p_result->error, sizeof(p_result->error));
        return false;
    }

    (void) cloud_json_extract_string(p_json, "\"record_id\"", p_result->record_id, sizeof(p_result->record_id));
    (void) cloud_json_extract_string(p_json, "\"qrcode_url\"", p_result->qrcode_url, sizeof(p_result->qrcode_url));
    (void) cloud_json_extract_string(p_json, "\"main_tendency\"", p_result->last_summary, sizeof(p_result->last_summary));
    (void) cloud_json_extract_string(p_json, "\"previous_main_tendency\"", p_result->previous_main_tendency, sizeof(p_result->previous_main_tendency));
    (void) cloud_json_extract_string(p_json, "\"previous_evidence_level\"", p_result->previous_evidence_level, sizeof(p_result->previous_evidence_level));
    (void) cloud_json_extract_string(p_json, "\"previous_wangzhen\"", p_result->previous_wangzhen, sizeof(p_result->previous_wangzhen));
    (void) cloud_json_extract_string(p_json, "\"previous_wenzhen_audio\"", p_result->previous_wenzhen_audio, sizeof(p_result->previous_wenzhen_audio));
    (void) cloud_json_extract_string(p_json, "\"previous_wenzhen_question\"", p_result->previous_wenzhen_question, sizeof(p_result->previous_wenzhen_question));
    (void) cloud_json_extract_string(p_json, "\"previous_qiezhen\"", p_result->previous_qiezhen, sizeof(p_result->previous_qiezhen));
    (void) cloud_json_extract_string(p_json, "\"title\"", p_result->compare_title, sizeof(p_result->compare_title));
    p_result->advice_recommended = cloud_json_bool_true(p_json, "\"advice_recommended\"");
    (void) cloud_json_extract_string(p_json, "\"advice_reason\"", p_result->advice_reason, sizeof(p_result->advice_reason));
    (void) cloud_json_extract_compare_items(p_json, p_result);
    return ('\0' != p_result->record_id[0]);
}

static bool cloud_json_bool_true(char const * p_json, char const * p_key)
{
    char const * p_value = cloud_find_text(p_json, p_key);
    if (NULL == p_value)
    {
        return false;
    }

    p_value = strchr(p_value, ':');
    if (NULL == p_value)
    {
        return false;
    }

    p_value++;
    while ((' ' == *p_value) || ('\t' == *p_value) || ('\r' == *p_value) || ('\n' == *p_value))
    {
        p_value++;
    }

    return 0 == strncmp(p_value, "true", 4U);
}

static bool cloud_json_extract_string(char const * p_json, char const * p_key, char * p_dst, size_t dst_size)
{
    char const * p_value = cloud_find_text(p_json, p_key);
    size_t used = 0U;
    bool escape = false;

    if ((NULL == p_value) || (NULL == p_dst) || (0U == dst_size))
    {
        return false;
    }

    p_dst[0] = '\0';
    p_value = strchr(p_value, ':');
    if (NULL == p_value)
    {
        return false;
    }

    p_value++;
    while ((' ' == *p_value) || ('\t' == *p_value) || ('\r' == *p_value) || ('\n' == *p_value))
    {
        p_value++;
    }

    if ('"' != *p_value)
    {
        return false;
    }
    p_value++;

    while ('\0' != *p_value)
    {
        char const ch = *p_value++;
        if (escape)
        {
            escape = false;
            if ('n' == ch)
            {
                if (used + 1U < dst_size)
                {
                    p_dst[used++] = '\n';
                }
            }
            else if ('r' == ch)
            {
                if (used + 1U < dst_size)
                {
                    p_dst[used++] = '\r';
                }
            }
            else if ('t' == ch)
            {
                if (used + 1U < dst_size)
                {
                    p_dst[used++] = '\t';
                }
            }
            else if ('u' == ch)
            {
                int32_t const h0 = cloud_json_hex_value(p_value[0]);
                int32_t const h1 = cloud_json_hex_value(p_value[1]);
                int32_t const h2 = cloud_json_hex_value(p_value[2]);
                int32_t const h3 = cloud_json_hex_value(p_value[3]);
                if ((h0 >= 0) && (h1 >= 0) && (h2 >= 0) && (h3 >= 0))
                {
                    uint32_t const codepoint = ((uint32_t) h0 << 12) |
                                               ((uint32_t) h1 << 8) |
                                               ((uint32_t) h2 << 4) |
                                               (uint32_t) h3;
                    (void) cloud_json_append_utf8(p_dst, dst_size, &used, codepoint);
                    p_value += 4;
                }
            }
            else
            {
                if (used + 1U < dst_size)
                {
                    p_dst[used++] = ch;
                }
            }
            continue;
        }

        if ('\\' == ch)
        {
            escape = true;
            continue;
        }

        if ('"' == ch)
        {
            p_dst[used] = '\0';
            return true;
        }

        if (used + 1U < dst_size)
        {
            p_dst[used++] = ch;
        }
    }

    p_dst[used] = '\0';
    return false;
}

static bool cloud_json_extract_compare_items(char const * p_json, cloud_sync_snapshot_t * p_result)
{
    char const * p_items;
    char const * p_cursor;

    if ((NULL == p_json) || (NULL == p_result))
    {
        return false;
    }

    p_result->compare_item_count = 0U;
    p_items = cloud_find_text(p_json, "\"items\"");
    if (NULL == p_items)
    {
        return false;
    }

    p_cursor = strchr(p_items, '[');
    if (NULL == p_cursor)
    {
        return false;
    }
    p_cursor++;

    while ((p_result->compare_item_count < CLOUD_SYNC_COMPARE_ITEM_MAX) && ('\0' != *p_cursor))
    {
        while ((' ' == *p_cursor) || ('\t' == *p_cursor) || ('\r' == *p_cursor) ||
               ('\n' == *p_cursor) || (',' == *p_cursor))
        {
            p_cursor++;
        }

        if (']' == *p_cursor)
        {
            return true;
        }

        if ('"' == *p_cursor)
        {
            char temp_key[16];
            (void) snprintf(temp_key, sizeof(temp_key), "\"%u\"", (unsigned int) p_result->compare_item_count);
            FSP_PARAMETER_NOT_USED(temp_key);
            p_cursor++;
            size_t used = 0U;
            bool escape = false;
            while (('\0' != *p_cursor) && ('"' != *p_cursor))
            {
                char const ch = *p_cursor++;
                if (escape)
                {
                    escape = false;
                    if ('n' == ch)
                    {
                        if (used + 1U < CLOUD_SYNC_TEXT_MAX)
                        {
                            p_result->compare_items[p_result->compare_item_count][used++] = '\n';
                        }
                    }
                    else if ('u' == ch)
                    {
                        int32_t const h0 = cloud_json_hex_value(p_cursor[0]);
                        int32_t const h1 = cloud_json_hex_value(p_cursor[1]);
                        int32_t const h2 = cloud_json_hex_value(p_cursor[2]);
                        int32_t const h3 = cloud_json_hex_value(p_cursor[3]);
                        if ((h0 >= 0) && (h1 >= 0) && (h2 >= 0) && (h3 >= 0))
                        {
                            uint32_t const codepoint = ((uint32_t) h0 << 12) |
                                                       ((uint32_t) h1 << 8) |
                                                       ((uint32_t) h2 << 4) |
                                                       (uint32_t) h3;
                            (void) cloud_json_append_utf8(p_result->compare_items[p_result->compare_item_count],
                                                          CLOUD_SYNC_TEXT_MAX,
                                                          &used,
                                                          codepoint);
                            p_cursor += 4;
                        }
                    }
                    else if (used + 1U < CLOUD_SYNC_TEXT_MAX)
                    {
                        p_result->compare_items[p_result->compare_item_count][used++] = ch;
                    }
                    continue;
                }

                if ('\\' == ch)
                {
                    escape = true;
                    continue;
                }

                if (used + 1U < CLOUD_SYNC_TEXT_MAX)
                {
                    p_result->compare_items[p_result->compare_item_count][used++] = ch;
                }
            }
            p_result->compare_items[p_result->compare_item_count][used] = '\0';
            p_result->compare_item_count++;
        }

        while (('\0' != *p_cursor) && (',' != *p_cursor) && (']' != *p_cursor))
        {
            p_cursor++;
        }
    }

    return p_result->compare_item_count > 0U;
}

static int32_t cloud_json_hex_value(char value)
{
    if (('0' <= value) && (value <= '9'))
    {
        return (int32_t) (value - '0');
    }

    if (('a' <= value) && (value <= 'f'))
    {
        return (int32_t) (value - 'a') + 10;
    }

    if (('A' <= value) && (value <= 'F'))
    {
        return (int32_t) (value - 'A') + 10;
    }

    return -1;
}

static bool cloud_json_append_utf8(char * p_dst, size_t dst_size, size_t * p_used, uint32_t codepoint)
{
    if ((NULL == p_dst) || (NULL == p_used) || (0U == dst_size))
    {
        return false;
    }

    if (codepoint <= 0x7FU)
    {
        if (*p_used + 1U >= dst_size)
        {
            return false;
        }
        p_dst[(*p_used)++] = (char) codepoint;
    }
    else if (codepoint <= 0x7FFU)
    {
        if (*p_used + 2U >= dst_size)
        {
            return false;
        }
        p_dst[(*p_used)++] = (char) (0xC0U | ((codepoint >> 6) & 0x1FU));
        p_dst[(*p_used)++] = (char) (0x80U | (codepoint & 0x3FU));
    }
    else
    {
        if (*p_used + 3U >= dst_size)
        {
            return false;
        }
        p_dst[(*p_used)++] = (char) (0xE0U | ((codepoint >> 12) & 0x0FU));
        p_dst[(*p_used)++] = (char) (0x80U | ((codepoint >> 6) & 0x3FU));
        p_dst[(*p_used)++] = (char) (0x80U | (codepoint & 0x3FU));
    }

    p_dst[*p_used] = '\0';
    return true;
}

static char const * cloud_find_http_body(char const * p_response)
{
    char const * p_body;

    if (NULL == p_response)
    {
        return NULL;
    }

    p_body = strstr(p_response, "\r\n\r\n");
    if (NULL != p_body)
    {
        return p_body + 4;
    }

    p_body = strchr(p_response, '{');
    return p_body;
}

static char const * cloud_find_text(char const * p_text, char const * p_pattern)
{
    if ((NULL == p_text) || (NULL == p_pattern))
    {
        return NULL;
    }

    return strstr(p_text, p_pattern);
}

static void cloud_copy_text(char * p_dst, size_t dst_size, char const * p_src)
{
    if ((NULL == p_dst) || (0U == dst_size))
    {
        return;
    }

    if (NULL == p_src)
    {
        p_dst[0] = '\0';
        return;
    }

    (void) snprintf(p_dst, dst_size, "%s", p_src);
}

__attribute__((weak)) void smell_collect_init(void)
{
}

__attribute__((weak)) fsp_err_t smell_collect_start(void)
{
    return FSP_ERR_UNSUPPORTED;
}

__attribute__((weak)) void smell_collect_set_mq136_raw(uint16_t raw)
{
    FSP_PARAMETER_NOT_USED(raw);
}

__attribute__((weak)) bool smell_collect_decode_sht40(uint8_t const data[6],
                                                      float * p_temperature_c,
                                                      float * p_humidity_rh)
{
    FSP_PARAMETER_NOT_USED(data);
    FSP_PARAMETER_NOT_USED(p_temperature_c);
    FSP_PARAMETER_NOT_USED(p_humidity_rh);
    return false;
}

__attribute__((weak)) void smell_collect_set_sht40_measurement(float temperature_c, float humidity_rh)
{
    FSP_PARAMETER_NOT_USED(temperature_c);
    FSP_PARAMETER_NOT_USED(humidity_rh);
}

__attribute__((weak)) void smell_collect_result_get(smell_collect_result_t * p_result)
{
    if (NULL != p_result)
    {
        memset(p_result, 0, sizeof(*p_result));
        p_result->adc_error = (int32_t) FSP_ERR_UNSUPPORTED;
        p_result->iic_error = (int32_t) FSP_ERR_UNSUPPORTED;
    }
}
