#ifndef CLOUD_SYNC_H_
#define CLOUD_SYNC_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum e_cloud_sync_state
{
    CLOUD_SYNC_STATE_IDLE = 0,
    CLOUD_SYNC_STATE_PENDING,
    CLOUD_SYNC_STATE_ESP32_INIT,
    CLOUD_SYNC_STATE_WIFI_CONNECTING,
    CLOUD_SYNC_STATE_UPLOADING,
    CLOUD_SYNC_STATE_SUCCESS,
    CLOUD_SYNC_STATE_FAILED,
} cloud_sync_state_t;

#define CLOUD_SYNC_COMPARE_ITEM_MAX (3U)
#define CLOUD_SYNC_TEXT_MAX         (256U)
#define CLOUD_SYNC_URL_MAX          (192U)
#define CLOUD_SYNC_RESPONSE_MAX     (512U)

typedef struct st_cloud_sync_snapshot
{
    cloud_sync_state_t state;
    bool ok;
    uint32_t sequence;
    int32_t error_code;
    char error[CLOUD_SYNC_TEXT_MAX];
    char record_id[48];
    char last_summary[CLOUD_SYNC_TEXT_MAX];
    char previous_main_tendency[CLOUD_SYNC_TEXT_MAX];
    char previous_evidence_level[CLOUD_SYNC_TEXT_MAX];
    char previous_wangzhen[CLOUD_SYNC_TEXT_MAX];
    char previous_wenzhen_audio[CLOUD_SYNC_TEXT_MAX];
    char previous_wenzhen_question[CLOUD_SYNC_TEXT_MAX];
    char previous_qiezhen[CLOUD_SYNC_TEXT_MAX];
    char compare_title[64];
    char compare_items[CLOUD_SYNC_COMPARE_ITEM_MAX][CLOUD_SYNC_TEXT_MAX];
    uint8_t compare_item_count;
    bool advice_recommended;
    char advice_reason[CLOUD_SYNC_TEXT_MAX];
    char qrcode_url[CLOUD_SYNC_URL_MAX];
    char raw_response[CLOUD_SYNC_RESPONSE_MAX];
} cloud_sync_snapshot_t;

void cloud_sync_init(void);
void cloud_sync_reset_session(void);
bool cloud_sync_submit_record(char const * p_json);
void cloud_sync_snapshot_get(cloud_sync_snapshot_t * p_snapshot);
char const * cloud_sync_state_text(cloud_sync_state_t state);

#endif /* CLOUD_SYNC_H_ */
