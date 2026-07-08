#ifndef SHIZHEN_UI_H_
#define SHIZHEN_UI_H_

#include <stdbool.h>
#include <stdint.h>

#define SHIZHEN_WENZHEN_NAME_MAX       (32U)
#define SHIZHEN_WENZHEN_SEX_MAX        (8U)
#define SHIZHEN_WENZHEN_PHONE_MAX      (16U)
#define SHIZHEN_WENZHEN_COMPLAINT_MAX  (96U)
#define SHIZHEN_WENZHEN_QUESTION_COUNT (24U)

typedef enum e_shizhen_wenzhen_answer
{
    SHIZHEN_WENZHEN_ANSWER_UNKNOWN = 0,
    SHIZHEN_WENZHEN_ANSWER_NO,
    SHIZHEN_WENZHEN_ANSWER_YES,
} shizhen_wenzhen_answer_t;

typedef struct st_shizhen_wenzhen_result
{
    char name[SHIZHEN_WENZHEN_NAME_MAX];
    uint16_t age;
    char sex[SHIZHEN_WENZHEN_SEX_MAX];
    char phone[SHIZHEN_WENZHEN_PHONE_MAX];
    char complaint[SHIZHEN_WENZHEN_COMPLAINT_MAX];
    shizhen_wenzhen_answer_t answers[SHIZHEN_WENZHEN_QUESTION_COUNT];
    bool completed;
} shizhen_wenzhen_result_t;

void shizhen_ui_init(void);
void shizhen_wenzhen_get_result(shizhen_wenzhen_result_t * p_result);

#endif /* SHIZHEN_UI_H_ */
