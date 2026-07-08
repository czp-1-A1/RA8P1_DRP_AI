#ifndef SHIZHEN_ASSESSMENT_H_
#define SHIZHEN_ASSESSMENT_H_

#include <stdbool.h>
#include <stdint.h>

#include "ui/shizhen_ui.h"

#define SHIZHEN_ASSESSMENT_TONGUE_HEAD_COUNT (5U)
#define SHIZHEN_ASSESSMENT_COMPANION_MAX     (2U)
#define SHIZHEN_ASSESSMENT_FINDING_MAX       (8U)
#define SHIZHEN_ASSESSMENT_EVIDENCE_MAX      (32U)
#define SHIZHEN_ASSESSMENT_TEXT_MAX          (1024U)
#define SHIZHEN_ASSESSMENT_DEBUG_TEXT_MAX    (1536U)

#ifndef SHIZHEN_SMELL_BAD_BREATH_RAW_THRESHOLD
#define SHIZHEN_SMELL_BAD_BREATH_RAW_THRESHOLD (2200U)
#endif

typedef enum e_shizhen_assessment_source
{
    SHIZHEN_ASSESSMENT_SOURCE_WANG       = (1U << 0),
    SHIZHEN_ASSESSMENT_SOURCE_WEN_SMELL  = (1U << 1),
    SHIZHEN_ASSESSMENT_SOURCE_WEN_ASK    = (1U << 2),
    SHIZHEN_ASSESSMENT_SOURCE_QIE        = (1U << 3),
} shizhen_assessment_source_t;

typedef enum e_shizhen_assessment_tendency
{
    SHIZHEN_ASSESSMENT_TENDENCY_NONE = 0,
    SHIZHEN_ASSESSMENT_TENDENCY_BALANCED,
    SHIZHEN_ASSESSMENT_TENDENCY_DAMP_HEAT,
    SHIZHEN_ASSESSMENT_TENDENCY_PHLEGM_FOOD,
    SHIZHEN_ASSESSMENT_TENDENCY_COLD_DAMP,
    SHIZHEN_ASSESSMENT_TENDENCY_QI_BLOOD_DEF,
    SHIZHEN_ASSESSMENT_TENDENCY_YIN_FLUID_DEF,
    SHIZHEN_ASSESSMENT_TENDENCY_QI_STAG_BLOOD_STASIS,
    SHIZHEN_ASSESSMENT_TENDENCY_EXTERIOR,
    SHIZHEN_ASSESSMENT_TENDENCY_MIXED,
    SHIZHEN_ASSESSMENT_TENDENCY_COUNT,
} shizhen_assessment_tendency_t;

typedef enum e_shizhen_assessment_evidence_level
{
    SHIZHEN_ASSESSMENT_EVIDENCE_INSUFFICIENT = 0,
    SHIZHEN_ASSESSMENT_EVIDENCE_GENERAL,
    SHIZHEN_ASSESSMENT_EVIDENCE_STRONG,
    SHIZHEN_ASSESSMENT_EVIDENCE_MIXED,
} shizhen_assessment_evidence_level_t;

typedef enum e_shizhen_assessment_pulse_tag
{
    SHIZHEN_ASSESSMENT_PULSE_NORMAL     = (1U << 0),
    SHIZHEN_ASSESSMENT_PULSE_FLOATING   = (1U << 1),
    SHIZHEN_ASSESSMENT_PULSE_DEEP       = (1U << 2),
    SHIZHEN_ASSESSMENT_PULSE_SLOW       = (1U << 3),
    SHIZHEN_ASSESSMENT_PULSE_RAPID      = (1U << 4),
    SHIZHEN_ASSESSMENT_PULSE_DEFICIENT  = (1U << 5),
    SHIZHEN_ASSESSMENT_PULSE_EXCESS     = (1U << 6),
    SHIZHEN_ASSESSMENT_PULSE_SLIPPERY   = (1U << 7),
    SHIZHEN_ASSESSMENT_PULSE_CHOPPY     = (1U << 8),
    SHIZHEN_ASSESSMENT_PULSE_WIRY       = (1U << 9),
    SHIZHEN_ASSESSMENT_PULSE_TIGHT      = (1U << 10),
    SHIZHEN_ASSESSMENT_PULSE_WEAK_WAVE  = (1U << 11),
} shizhen_assessment_pulse_tag_t;

typedef enum e_shizhen_assessment_missing
{
    SHIZHEN_ASSESSMENT_MISSING_WANG       = (1U << 0),
    SHIZHEN_ASSESSMENT_MISSING_WEN_SMELL  = (1U << 1),
    SHIZHEN_ASSESSMENT_MISSING_WEN_ASK    = (1U << 2),
    SHIZHEN_ASSESSMENT_MISSING_QIE        = (1U << 3),
} shizhen_assessment_missing_t;

typedef struct st_shizhen_assessment_pulse_features
{
    bool completed;
    bool valid;
    uint32_t tags;
    uint16_t average_peak_to_peak;
    uint16_t sample_count;
} shizhen_assessment_pulse_features_t;

typedef struct st_shizhen_assessment_input
{
    bool wang_valid;
    uint8_t tongue_results[SHIZHEN_ASSESSMENT_TONGUE_HEAD_COUNT];

    bool smell_valid;
    bool bad_breath;
    uint16_t smell_raw;

    shizhen_wenzhen_result_t wenzhen;
    shizhen_assessment_pulse_features_t pulse;
} shizhen_assessment_input_t;

typedef struct st_shizhen_assessment_evidence
{
    uint32_t tendency_mask;
    uint32_t source;
    char text[48];
} shizhen_assessment_evidence_t;

typedef struct st_shizhen_assessment_rule_score
{
    shizhen_assessment_tendency_t tendency;
    int16_t score;
    uint8_t core_count;
    uint8_t evidence_count;
    uint32_t source_flags;
} shizhen_assessment_rule_score_t;

typedef struct st_shizhen_assessment_report
{
    bool can_report;
    uint32_t missing_flags;
    shizhen_assessment_tendency_t primary;
    shizhen_assessment_tendency_t companions[SHIZHEN_ASSESSMENT_COMPANION_MAX];
    uint8_t companion_count;
    shizhen_assessment_evidence_level_t evidence_level;
    uint8_t finding_count;
    char findings[SHIZHEN_ASSESSMENT_FINDING_MAX][96];
    uint8_t evidence_count;
    shizhen_assessment_evidence_t evidence[SHIZHEN_ASSESSMENT_EVIDENCE_MAX];
    shizhen_assessment_rule_score_t scores[SHIZHEN_ASSESSMENT_TENDENCY_COUNT];
    char user_text[SHIZHEN_ASSESSMENT_TEXT_MAX];
    char debug_text[SHIZHEN_ASSESSMENT_DEBUG_TEXT_MAX];
} shizhen_assessment_report_t;

void shizhen_assessment_evaluate(shizhen_assessment_input_t const * p_input,
                                 shizhen_assessment_report_t * p_report);
char const * shizhen_assessment_tendency_name(shizhen_assessment_tendency_t tendency);
char const * shizhen_assessment_tendency_description(shizhen_assessment_tendency_t tendency);
char const * shizhen_assessment_evidence_level_name(shizhen_assessment_evidence_level_t level);
char const * shizhen_assessment_lifestyle_advice(shizhen_assessment_tendency_t tendency);
char const * shizhen_assessment_food_items(shizhen_assessment_tendency_t tendency);
char const * shizhen_assessment_medicine_consult(shizhen_assessment_tendency_t tendency);
char const * shizhen_assessment_caution_text(shizhen_assessment_tendency_t tendency);

#endif /* SHIZHEN_ASSESSMENT_H_ */
