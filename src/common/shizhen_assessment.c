#include "common/shizhen_assessment.h"

#include <stdio.h>
#include <string.h>

typedef struct st_question_rule
{
    uint8_t index;
    shizhen_assessment_tendency_t tendency;
    uint8_t source;
    int8_t points;
    bool core;
} question_rule_t;

typedef struct st_rule_work
{
    int16_t score;
    uint8_t core_count;
    uint8_t evidence_count;
    uint32_t source_flags;
} rule_work_t;

static question_rule_t const g_question_rules[] =
{
    {0U,  SHIZHEN_ASSESSMENT_TENDENCY_COLD_DAMP,              SHIZHEN_ASSESSMENT_SOURCE_WEN_ASK, 2, true},
    {0U,  SHIZHEN_ASSESSMENT_TENDENCY_EXTERIOR,               SHIZHEN_ASSESSMENT_SOURCE_WEN_ASK, 1, false},
    {1U,  SHIZHEN_ASSESSMENT_TENDENCY_DAMP_HEAT,              SHIZHEN_ASSESSMENT_SOURCE_WEN_ASK, 1, false},
    {1U,  SHIZHEN_ASSESSMENT_TENDENCY_EXTERIOR,               SHIZHEN_ASSESSMENT_SOURCE_WEN_ASK, 2, true},
    {2U,  SHIZHEN_ASSESSMENT_TENDENCY_EXTERIOR,               SHIZHEN_ASSESSMENT_SOURCE_WEN_ASK, 2, true},
    {3U,  SHIZHEN_ASSESSMENT_TENDENCY_EXTERIOR,               SHIZHEN_ASSESSMENT_SOURCE_WEN_ASK, 1, false},
    {4U,  SHIZHEN_ASSESSMENT_TENDENCY_QI_BLOOD_DEF,           SHIZHEN_ASSESSMENT_SOURCE_WEN_ASK, 2, true},
    {5U,  SHIZHEN_ASSESSMENT_TENDENCY_YIN_FLUID_DEF,          SHIZHEN_ASSESSMENT_SOURCE_WEN_ASK, 2, true},
    {6U,  SHIZHEN_ASSESSMENT_TENDENCY_DAMP_HEAT,              SHIZHEN_ASSESSMENT_SOURCE_WEN_ASK, 1, false},
    {7U,  SHIZHEN_ASSESSMENT_TENDENCY_YIN_FLUID_DEF,          SHIZHEN_ASSESSMENT_SOURCE_WEN_ASK, 1, false},
    {8U,  SHIZHEN_ASSESSMENT_TENDENCY_EXTERIOR,               SHIZHEN_ASSESSMENT_SOURCE_WEN_ASK, 1, false},
    {9U,  SHIZHEN_ASSESSMENT_TENDENCY_QI_STAG_BLOOD_STASIS,   SHIZHEN_ASSESSMENT_SOURCE_WEN_ASK, 2, true},
    {10U, SHIZHEN_ASSESSMENT_TENDENCY_QI_STAG_BLOOD_STASIS,   SHIZHEN_ASSESSMENT_SOURCE_WEN_ASK, 2, true},
    {11U, SHIZHEN_ASSESSMENT_TENDENCY_PHLEGM_FOOD,            SHIZHEN_ASSESSMENT_SOURCE_WEN_ASK, 1, false},
    {11U, SHIZHEN_ASSESSMENT_TENDENCY_QI_STAG_BLOOD_STASIS,   SHIZHEN_ASSESSMENT_SOURCE_WEN_ASK, 1, false},
    {13U, SHIZHEN_ASSESSMENT_TENDENCY_EXTERIOR,               SHIZHEN_ASSESSMENT_SOURCE_WEN_ASK, 1, false},
    {13U, SHIZHEN_ASSESSMENT_TENDENCY_QI_STAG_BLOOD_STASIS,   SHIZHEN_ASSESSMENT_SOURCE_WEN_ASK, 1, false},
    {14U, SHIZHEN_ASSESSMENT_TENDENCY_PHLEGM_FOOD,            SHIZHEN_ASSESSMENT_SOURCE_WEN_ASK, 1, true},
    {14U, SHIZHEN_ASSESSMENT_TENDENCY_QI_BLOOD_DEF,           SHIZHEN_ASSESSMENT_SOURCE_WEN_ASK, 1, false},
    {15U, SHIZHEN_ASSESSMENT_TENDENCY_DAMP_HEAT,              SHIZHEN_ASSESSMENT_SOURCE_WEN_ASK, 1, false},
    {15U, SHIZHEN_ASSESSMENT_TENDENCY_YIN_FLUID_DEF,          SHIZHEN_ASSESSMENT_SOURCE_WEN_ASK, 1, true},
    {16U, SHIZHEN_ASSESSMENT_TENDENCY_DAMP_HEAT,              SHIZHEN_ASSESSMENT_SOURCE_WEN_ASK, 2, true},
    {17U, SHIZHEN_ASSESSMENT_TENDENCY_PHLEGM_FOOD,            SHIZHEN_ASSESSMENT_SOURCE_WEN_ASK, 1, false},
    {17U, SHIZHEN_ASSESSMENT_TENDENCY_QI_BLOOD_DEF,           SHIZHEN_ASSESSMENT_SOURCE_WEN_ASK, 1, false},
    {18U, SHIZHEN_ASSESSMENT_TENDENCY_YIN_FLUID_DEF,          SHIZHEN_ASSESSMENT_SOURCE_WEN_ASK, 1, false},
    {19U, SHIZHEN_ASSESSMENT_TENDENCY_PHLEGM_FOOD,            SHIZHEN_ASSESSMENT_SOURCE_WEN_ASK, 1, true},
    {19U, SHIZHEN_ASSESSMENT_TENDENCY_QI_BLOOD_DEF,           SHIZHEN_ASSESSMENT_SOURCE_WEN_ASK, 1, false},
    {20U, SHIZHEN_ASSESSMENT_TENDENCY_DAMP_HEAT,              SHIZHEN_ASSESSMENT_SOURCE_WEN_ASK, 2, true},
    {21U, SHIZHEN_ASSESSMENT_TENDENCY_COLD_DAMP,              SHIZHEN_ASSESSMENT_SOURCE_WEN_ASK, 2, true},
    {22U, SHIZHEN_ASSESSMENT_TENDENCY_YIN_FLUID_DEF,          SHIZHEN_ASSESSMENT_SOURCE_WEN_ASK, 1, true},
    {22U, SHIZHEN_ASSESSMENT_TENDENCY_DAMP_HEAT,              SHIZHEN_ASSESSMENT_SOURCE_WEN_ASK, 1, false},
    {23U, SHIZHEN_ASSESSMENT_TENDENCY_COLD_DAMP,              SHIZHEN_ASSESSMENT_SOURCE_WEN_ASK, 1, true},
    {23U, SHIZHEN_ASSESSMENT_TENDENCY_PHLEGM_FOOD,            SHIZHEN_ASSESSMENT_SOURCE_WEN_ASK, 1, false},
    {23U, SHIZHEN_ASSESSMENT_TENDENCY_QI_BLOOD_DEF,           SHIZHEN_ASSESSMENT_SOURCE_WEN_ASK, 1, false},
};

static void add_score(rule_work_t scores[SHIZHEN_ASSESSMENT_TENDENCY_COUNT],
                      shizhen_assessment_tendency_t tendency,
                      uint32_t source,
                      int16_t points,
                      bool core);
static uint8_t source_count(uint32_t flags);
static bool answer_yes(shizhen_wenzhen_result_t const * p_wenzhen, uint32_t index);
static bool qualifies(rule_work_t const * p_score);
static bool companion_qualifies(rule_work_t const * p_score);
static void copy_scores(shizhen_assessment_report_t * p_report,
                        rule_work_t const scores[SHIZHEN_ASSESSMENT_TENDENCY_COUNT]);
static void score_tongue(shizhen_assessment_input_t const * p_input,
                         rule_work_t scores[SHIZHEN_ASSESSMENT_TENDENCY_COUNT]);
static void score_smell(shizhen_assessment_input_t const * p_input,
                        rule_work_t scores[SHIZHEN_ASSESSMENT_TENDENCY_COUNT]);
static void score_questions(shizhen_assessment_input_t const * p_input,
                            rule_work_t scores[SHIZHEN_ASSESSMENT_TENDENCY_COUNT]);
static void select_result(shizhen_assessment_input_t const * p_input,
                          shizhen_assessment_report_t * p_report,
                          rule_work_t const scores[SHIZHEN_ASSESSMENT_TENDENCY_COUNT]);
static void build_text(shizhen_assessment_input_t const * p_input,
                       shizhen_assessment_report_t * p_report);

char const * shizhen_assessment_tendency_name(shizhen_assessment_tendency_t tendency)
{
    static char const * const names[] =
    {
        "未形成明确倾向",
        "未见明显偏向",
        "湿热倾向",
        "痰湿/食滞倾向",
        "寒湿/偏寒倾向",
        "气虚偏虚倾向",
        "阴虚虚热倾向",
        "气滞血瘀倾向",
        "表证/外感倾向",
        "暂未形成单一倾向",
    };

    if ((tendency >= SHIZHEN_ASSESSMENT_TENDENCY_COUNT) ||
        (tendency >= (sizeof(names) / sizeof(names[0]))))
    {
        return names[0];
    }

    return names[tendency];
}

char const * shizhen_assessment_tendency_description(shizhen_assessment_tendency_t tendency)
{
    static char const * const descriptions[] =
    {
        "本次信息不足，暂不做综合判断。",
        "当前采集信息整体较平稳，未见突出偏向。",
        "偏湿与偏热，可见口苦、口气重、尿黄、大便不爽等表现。",
        "偏湿滞或消化负担，可见困倦、食欲差、腹胀或便稀。",
        "偏寒与偏湿，可见怕冷、便稀、小便清长等表现。",
        "偏气血不足，可见疲乏、自汗、舌淡或齿痕。",
        "偏津液不足或虚热，可见口渴、夜汗、睡眠差、便干。",
        "偏气机不畅或血行不畅，可见胸闷、胀痛、固定疼痛。",
        "偏近期外感反应，可见怕冷、发热、头痛、汗出变化。",
        "信息较分散，暂不强行归为一种倾向。",
    };

    if ((tendency >= SHIZHEN_ASSESSMENT_TENDENCY_COUNT) ||
        (tendency >= (sizeof(descriptions) / sizeof(descriptions[0]))))
    {
        return descriptions[0];
    }

    return descriptions[tendency];
}

char const * shizhen_assessment_evidence_level_name(shizhen_assessment_evidence_level_t level)
{
    static char const * const names[] = {"证据不足", "证据一般", "证据较充分", "证据混杂"};

    if (level >= (sizeof(names) / sizeof(names[0])))
    {
        return names[0];
    }

    return names[level];
}

char const * shizhen_assessment_lifestyle_advice(shizhen_assessment_tendency_t tendency)
{
    static char const * const advice[] =
    {
        "先补齐采集信息，再生成调理建议。",
        "保持规律作息饮食，适量活动。",
        "少辛辣油腻，少酒，观察口苦口气和二便。",
        "少甜腻夜宵，规律进食，避免过饱。",
        "注意保暖，少生冷。",
        "避免过劳，规律睡眠，循序渐进活动。",
        "少熬夜辛辣，注意补水。",
        "适量活动，保持情绪舒展；胸痛明显应就医。",
        "休息保暖，补水，症状明显应就医。",
        "信息较分散，建议结合线下面诊。",
    };

    if ((tendency >= SHIZHEN_ASSESSMENT_TENDENCY_COUNT) ||
        (tendency >= (sizeof(advice) / sizeof(advice[0]))))
    {
        return advice[0];
    }

    return advice[tendency];
}

char const * shizhen_assessment_food_items(shizhen_assessment_tendency_t tendency)
{
    static char const * const items[] =
    {
        "暂不推荐具体物品。",
        "均衡饮食，适量运动。",
        "菊花、金银花、薏苡仁、绿豆，可作日常调养参考。",
        "山楂、陈皮、麦芽、薏苡仁、茯苓，可作日常调养参考。",
        "生姜、大枣、山药、茯苓，可作日常调养参考。",
        "山药、大枣、黄芪、党参，可作日常调养参考。",
        "枸杞、桑椹、百合、麦冬，可作日常调养参考。",
        "玫瑰花、山楂、佛手、陈皮，可作日常调养参考。",
        "生姜、葱白、紫苏、薄荷，可作日常调养参考。",
        "均衡饮食，适量运动；不主动推荐偏性强的物品。",
    };

    if ((tendency >= SHIZHEN_ASSESSMENT_TENDENCY_COUNT) ||
        (tendency >= (sizeof(items) / sizeof(items[0]))))
    {
        return items[0];
    }

    return items[tendency];
}

char const * shizhen_assessment_medicine_consult(shizhen_assessment_tendency_t tendency)
{
    static char const * const consult[] =
    {
        "暂不提示具体药名。",
        "未见明显偏向，暂不提示具体药名。",
        "可向医师或药师咨询龙胆泻肝丸、清热祛湿颗粒是否适合本人。",
        "可向医师或药师咨询保和丸、香砂六君丸是否适合本人。",
        "可向医师或药师咨询附子理中丸、藿香正气水或胶囊是否适合本人。",
        "可向医师或药师咨询补中益气丸、玉屏风颗粒是否适合本人。",
        "可向医师或药师咨询六味地黄丸、知柏地黄丸是否适合本人。",
        "可向医师或药师咨询逍遥丸、血府逐瘀丸是否适合本人。",
        "可向医师或药师咨询感冒清热颗粒、银翘解毒片是否适合本人。",
        "信息较分散，暂不提示具体药名。",
    };

    if ((tendency >= SHIZHEN_ASSESSMENT_TENDENCY_COUNT) ||
        (tendency >= (sizeof(consult) / sizeof(consult[0]))))
    {
        return consult[0];
    }

    return consult[tendency];
}

char const * shizhen_assessment_caution_text(shizhen_assessment_tendency_t tendency)
{
    static char const * const caution[] =
    {
        "本页不是处方；孕期、儿童、慢病或正在用药者应先咨询医生或药师。",
        "本页不是处方；保持观察，症状明显时及时就医。",
        "本页不是处方；湿热相关药物不建议自行长期使用。",
        "本页不是处方；胃痛明显、呕吐或腹泻较重时应就医。",
        "本页不是处方；发热明显者慎用温热类调理。",
        "本页不是处方；乏力明显或反复自汗时建议线下面诊。",
        "本页不是处方；口渴夜汗明显或长期睡眠差时建议线下面诊。",
        "本页不是处方；出血倾向或抗凝用药者不自行使用活血类。",
        "本页不是处方；寒热不明时不自行混用感冒类药品。",
        "本页不是处方；信息较分散时建议结合线下面诊。",
    };

    if ((tendency >= SHIZHEN_ASSESSMENT_TENDENCY_COUNT) ||
        (tendency >= (sizeof(caution) / sizeof(caution[0]))))
    {
        return caution[0];
    }

    return caution[tendency];
}

void shizhen_assessment_evaluate(shizhen_assessment_input_t const * p_input,
                                 shizhen_assessment_report_t * p_report)
{
    rule_work_t scores[SHIZHEN_ASSESSMENT_TENDENCY_COUNT];

    if (NULL == p_report)
    {
        return;
    }

    memset(p_report, 0, sizeof(*p_report));
    memset(scores, 0, sizeof(scores));
    p_report->primary = SHIZHEN_ASSESSMENT_TENDENCY_NONE;
    p_report->evidence_level = SHIZHEN_ASSESSMENT_EVIDENCE_INSUFFICIENT;

    if (NULL == p_input)
    {
        p_report->missing_flags = SHIZHEN_ASSESSMENT_MISSING_WANG |
                                  SHIZHEN_ASSESSMENT_MISSING_WEN_SMELL |
                                  SHIZHEN_ASSESSMENT_MISSING_WEN_ASK |
                                  SHIZHEN_ASSESSMENT_MISSING_QIE;
        build_text(NULL, p_report);
        return;
    }

    if (!p_input->wang_valid)
    {
        p_report->missing_flags |= SHIZHEN_ASSESSMENT_MISSING_WANG;
    }
    if (!p_input->smell_valid)
    {
        p_report->missing_flags |= SHIZHEN_ASSESSMENT_MISSING_WEN_SMELL;
    }
    if (!p_input->wenzhen.completed)
    {
        p_report->missing_flags |= SHIZHEN_ASSESSMENT_MISSING_WEN_ASK;
    }
    p_report->can_report = (0U == p_report->missing_flags);
    if (!p_report->can_report)
    {
        build_text(p_input, p_report);
        return;
    }

    score_tongue(p_input, scores);
    score_smell(p_input, scores);
    score_questions(p_input, scores);
    copy_scores(p_report, scores);
    select_result(p_input, p_report, scores);
    build_text(p_input, p_report);
}

static void add_score(rule_work_t scores[SHIZHEN_ASSESSMENT_TENDENCY_COUNT],
                      shizhen_assessment_tendency_t tendency,
                      uint32_t source,
                      int16_t points,
                      bool core)
{
    if ((tendency <= SHIZHEN_ASSESSMENT_TENDENCY_NONE) ||
        (tendency >= SHIZHEN_ASSESSMENT_TENDENCY_COUNT))
    {
        return;
    }

    scores[tendency].score = (int16_t) (scores[tendency].score + points);
    scores[tendency].source_flags |= source;
    scores[tendency].evidence_count++;
    if (core)
    {
        scores[tendency].core_count++;
    }
}

static uint8_t source_count(uint32_t flags)
{
    uint8_t count = 0U;
    while (0U != flags)
    {
        count = (uint8_t) (count + (uint8_t) (flags & 1U));
        flags >>= 1U;
    }
    return count;
}

static bool answer_yes(shizhen_wenzhen_result_t const * p_wenzhen, uint32_t index)
{
    return (index < SHIZHEN_WENZHEN_QUESTION_COUNT) &&
           (SHIZHEN_WENZHEN_ANSWER_YES == p_wenzhen->answers[index]);
}

static bool qualifies(rule_work_t const * p_score)
{
    uint8_t const sources = source_count(p_score->source_flags);
    return ((sources >= 3U) && (p_score->core_count >= 2U) && (p_score->score >= 4)) ||
           ((sources >= 2U) && (p_score->core_count >= 2U) && (p_score->score >= 5));
}

static bool companion_qualifies(rule_work_t const * p_score)
{
    return (source_count(p_score->source_flags) >= 2U) &&
           (p_score->core_count >= 1U) &&
           (p_score->score >= 3);
}

static void copy_scores(shizhen_assessment_report_t * p_report,
                        rule_work_t const scores[SHIZHEN_ASSESSMENT_TENDENCY_COUNT])
{
    for (uint32_t i = 0U; i < SHIZHEN_ASSESSMENT_TENDENCY_COUNT; i++)
    {
        p_report->scores[i].tendency = (shizhen_assessment_tendency_t) i;
        p_report->scores[i].score = scores[i].score;
        p_report->scores[i].core_count = scores[i].core_count;
        p_report->scores[i].evidence_count = scores[i].evidence_count;
        p_report->scores[i].source_flags = scores[i].source_flags;
    }
}

static void score_tongue(shizhen_assessment_input_t const * p_input,
                         rule_work_t scores[SHIZHEN_ASSESSMENT_TENDENCY_COUNT])
{
    uint8_t const tai = p_input->tongue_results[0];
    uint8_t const zhi = p_input->tongue_results[1];
    uint8_t const coating = p_input->tongue_results[2];
    uint8_t const fissure = p_input->tongue_results[3];
    uint8_t const toothmark = p_input->tongue_results[4];

    if (0U == tai)
    {
        add_score(scores, SHIZHEN_ASSESSMENT_TENDENCY_COLD_DAMP, SHIZHEN_ASSESSMENT_SOURCE_WANG, 1, true);
    }
    else if (1U == tai)
    {
        add_score(scores, SHIZHEN_ASSESSMENT_TENDENCY_DAMP_HEAT, SHIZHEN_ASSESSMENT_SOURCE_WANG, 1, true);
    }
    else if (2U == tai)
    {
        add_score(scores, SHIZHEN_ASSESSMENT_TENDENCY_DAMP_HEAT, SHIZHEN_ASSESSMENT_SOURCE_WANG, 2, true);
    }

    if (0U == zhi)
    {
        add_score(scores, SHIZHEN_ASSESSMENT_TENDENCY_QI_STAG_BLOOD_STASIS, SHIZHEN_ASSESSMENT_SOURCE_WANG, 2, true);
    }
    else if (1U == zhi)
    {
        add_score(scores, SHIZHEN_ASSESSMENT_TENDENCY_QI_BLOOD_DEF, SHIZHEN_ASSESSMENT_SOURCE_WANG, 2, true);
    }

    if (0U == coating)
    {
        add_score(scores, SHIZHEN_ASSESSMENT_TENDENCY_DAMP_HEAT, SHIZHEN_ASSESSMENT_SOURCE_WANG, 1, false);
        add_score(scores, SHIZHEN_ASSESSMENT_TENDENCY_PHLEGM_FOOD, SHIZHEN_ASSESSMENT_SOURCE_WANG, 2, true);
    }

    if (1U == fissure)
    {
        add_score(scores,
                  SHIZHEN_ASSESSMENT_TENDENCY_YIN_FLUID_DEF,
                  SHIZHEN_ASSESSMENT_SOURCE_WANG,
                  1,
                  true);
    }

    if (1U == toothmark)
    {
        add_score(scores,
                  SHIZHEN_ASSESSMENT_TENDENCY_QI_BLOOD_DEF,
                  SHIZHEN_ASSESSMENT_SOURCE_WANG,
                  1,
                  true);
        add_score(scores, SHIZHEN_ASSESSMENT_TENDENCY_COLD_DAMP, SHIZHEN_ASSESSMENT_SOURCE_WANG, 1, false);
    }
}

static void score_questions(shizhen_assessment_input_t const * p_input,
                            rule_work_t scores[SHIZHEN_ASSESSMENT_TENDENCY_COUNT])
{
    for (uint32_t i = 0U; i < (sizeof(g_question_rules) / sizeof(g_question_rules[0])); i++)
    {
        question_rule_t const * p_rule = &g_question_rules[i];
        if (answer_yes(&p_input->wenzhen, p_rule->index))
        {
            add_score(scores, p_rule->tendency, p_rule->source, p_rule->points, p_rule->core);
        }
    }
}

static void score_smell(shizhen_assessment_input_t const * p_input,
                        rule_work_t scores[SHIZHEN_ASSESSMENT_TENDENCY_COUNT])
{
    if ((NULL == p_input) || (!p_input->smell_valid) || (!p_input->bad_breath))
    {
        return;
    }

    add_score(scores, SHIZHEN_ASSESSMENT_TENDENCY_DAMP_HEAT, SHIZHEN_ASSESSMENT_SOURCE_WEN_SMELL, 1, false);
    add_score(scores, SHIZHEN_ASSESSMENT_TENDENCY_PHLEGM_FOOD, SHIZHEN_ASSESSMENT_SOURCE_WEN_SMELL, 1, false);
}

static void select_result(shizhen_assessment_input_t const * p_input,
                          shizhen_assessment_report_t * p_report,
                          rule_work_t const scores[SHIZHEN_ASSESSMENT_TENDENCY_COUNT])
{
    shizhen_assessment_tendency_t best = SHIZHEN_ASSESSMENT_TENDENCY_NONE;
    int16_t best_score = -1;

    for (uint32_t i = SHIZHEN_ASSESSMENT_TENDENCY_DAMP_HEAT;
         i <= SHIZHEN_ASSESSMENT_TENDENCY_EXTERIOR;
         i++)
    {
        if (qualifies(&scores[i]) && (scores[i].score > best_score))
        {
            best = (shizhen_assessment_tendency_t) i;
            best_score = scores[i].score;
        }
    }

    if (SHIZHEN_ASSESSMENT_TENDENCY_NONE != best)
    {
        int16_t const heat_cold_delta =
            (int16_t) (scores[SHIZHEN_ASSESSMENT_TENDENCY_DAMP_HEAT].score -
                       scores[SHIZHEN_ASSESSMENT_TENDENCY_COLD_DAMP].score);
        bool const heat_cold_mixed =
            companion_qualifies(&scores[SHIZHEN_ASSESSMENT_TENDENCY_DAMP_HEAT]) &&
            companion_qualifies(&scores[SHIZHEN_ASSESSMENT_TENDENCY_COLD_DAMP]) &&
            (heat_cold_delta >= -1) && (heat_cold_delta <= 1);

        p_report->primary = heat_cold_mixed ? SHIZHEN_ASSESSMENT_TENDENCY_MIXED : best;
        p_report->evidence_level = heat_cold_mixed ? SHIZHEN_ASSESSMENT_EVIDENCE_MIXED :
                                   ((source_count(scores[best].source_flags) >= 3U) ?
                                    SHIZHEN_ASSESSMENT_EVIDENCE_STRONG :
                                    SHIZHEN_ASSESSMENT_EVIDENCE_GENERAL);
    }
    else
    {
        bool const normal_tongue =
            (2U == p_input->tongue_results[1]) &&
            (1U == p_input->tongue_results[2]) &&
            (0U == p_input->tongue_results[3]) &&
            (0U == p_input->tongue_results[4]);
        if (normal_tongue)
        {
            p_report->primary = SHIZHEN_ASSESSMENT_TENDENCY_BALANCED;
            p_report->evidence_level = SHIZHEN_ASSESSMENT_EVIDENCE_GENERAL;
        }
        else
        {
            p_report->primary = SHIZHEN_ASSESSMENT_TENDENCY_MIXED;
            p_report->evidence_level = SHIZHEN_ASSESSMENT_EVIDENCE_INSUFFICIENT;
        }
    }

    if ((p_report->primary != SHIZHEN_ASSESSMENT_TENDENCY_MIXED) &&
        (p_report->primary != SHIZHEN_ASSESSMENT_TENDENCY_BALANCED))
    {
        for (uint32_t slot = 0U; slot < SHIZHEN_ASSESSMENT_COMPANION_MAX; slot++)
        {
            shizhen_assessment_tendency_t companion = SHIZHEN_ASSESSMENT_TENDENCY_NONE;
            int16_t companion_score = -1;

            for (uint32_t i = SHIZHEN_ASSESSMENT_TENDENCY_DAMP_HEAT;
                 i <= SHIZHEN_ASSESSMENT_TENDENCY_EXTERIOR;
                 i++)
            {
                bool selected = ((shizhen_assessment_tendency_t) i == p_report->primary);
                for (uint32_t j = 0U; j < p_report->companion_count; j++)
                {
                    selected = selected || ((shizhen_assessment_tendency_t) i == p_report->companions[j]);
                }
                if ((!selected) && companion_qualifies(&scores[i]) && (scores[i].score > companion_score))
                {
                    companion = (shizhen_assessment_tendency_t) i;
                    companion_score = scores[i].score;
                }
            }

            if (SHIZHEN_ASSESSMENT_TENDENCY_NONE == companion)
            {
                break;
            }
            p_report->companions[p_report->companion_count++] = companion;
        }
    }

    p_report->finding_count = 0U;
    if (p_input->smell_valid && p_input->bad_breath)
    {
        (void) snprintf(p_report->findings[p_report->finding_count],
                        sizeof(p_report->findings[p_report->finding_count]),
                        "闻诊提示: 口气偏重，闻诊参考值%u；需结合舌苔、口苦和二便判断。",
                        (unsigned int) p_input->smell_raw);
        p_report->finding_count++;
    }
}

static void build_text(shizhen_assessment_input_t const * p_input,
                       shizhen_assessment_report_t * p_report)
{
    char companion_text[384] = "";

    p_report->user_text[0] = '\0';
    p_report->debug_text[0] = '\0';

    if (!p_report->can_report)
    {
        (void) snprintf(p_report->user_text,
                        sizeof(p_report->user_text),
                        "综合报告\n\n请先完成：%s%s%s%s",
                        (0U != (p_report->missing_flags & SHIZHEN_ASSESSMENT_MISSING_WANG)) ? "望诊 " : "",
                        (0U != (p_report->missing_flags & SHIZHEN_ASSESSMENT_MISSING_WEN_SMELL)) ? "闻诊 " : "",
                        (0U != (p_report->missing_flags & SHIZHEN_ASSESSMENT_MISSING_WEN_ASK)) ? "问诊 " : "",
                        (0U != (p_report->missing_flags & SHIZHEN_ASSESSMENT_MISSING_QIE)) ? "切诊" : "");
        if (NULL != p_input)
        {
            (void) snprintf(p_report->debug_text,
                            sizeof(p_report->debug_text),
                            "miss=0x%08lx smell_valid=%u bad_breath=%u smell_raw=%u "
                            "pulse_completed=%u pulse_valid=%u pulse_samples=%u pulse_pp=%u pulse_tags=0x%08lx",
                            (unsigned long) p_report->missing_flags,
                            p_input->smell_valid ? 1U : 0U,
                            p_input->bad_breath ? 1U : 0U,
                            (unsigned int) p_input->smell_raw,
                            p_input->pulse.completed ? 1U : 0U,
                            p_input->pulse.valid ? 1U : 0U,
                            (unsigned int) p_input->pulse.sample_count,
                            (unsigned int) p_input->pulse.average_peak_to_peak,
                            (unsigned long) p_input->pulse.tags);
        }
        else
        {
            (void) snprintf(p_report->debug_text,
                            sizeof(p_report->debug_text),
                            "miss=0x%08lx input=null",
                            (unsigned long) p_report->missing_flags);
        }
        return;
    }

    for (uint32_t i = 0U; i < p_report->companion_count; i++)
    {
        size_t const used = strlen(companion_text);
        (void) snprintf(&companion_text[used],
                        sizeof(companion_text) - used,
                        "%s%s（%s）",
                        (0U == i) ? "" : "；",
                        shizhen_assessment_tendency_name(p_report->companions[i]),
                        shizhen_assessment_tendency_description(p_report->companions[i]));
    }

    (void) snprintf(p_report->user_text,
                    sizeof(p_report->user_text),
                    "综合报告\n\n%s%u岁 %s\n健康倾向: %s\n说明: %s\n%s%s%s%s\n\n调养建议: %s\n\n本结果仅供健康管理参考。",
                    ('\0' != p_input->wenzhen.name[0]) ? p_input->wenzhen.name : "",
                    (unsigned int) p_input->wenzhen.age,
                    p_input->wenzhen.sex,
                    shizhen_assessment_tendency_name(p_report->primary),
                    shizhen_assessment_tendency_description(p_report->primary),
                    (p_report->companion_count > 0U) ? "同时关注: " : "",
                    companion_text,
                    (p_report->finding_count > 0U) ? "\n单项发现: " : "",
                    (p_report->finding_count > 0U) ? p_report->findings[0] : "",
                    shizhen_assessment_lifestyle_advice(p_report->primary));

    (void) snprintf(p_report->debug_text,
                    sizeof(p_report->debug_text),
                    "miss=0x%08lx primary=%ld level=%ld scores[湿热=%d 痰食=%d 寒湿=%d 气虚=%d 阴虚=%d 瘀滞=%d 表=%d]",
                    (unsigned long) p_report->missing_flags,
                    (long) p_report->primary,
                    (long) p_report->evidence_level,
                    (int) p_report->scores[SHIZHEN_ASSESSMENT_TENDENCY_DAMP_HEAT].score,
                    (int) p_report->scores[SHIZHEN_ASSESSMENT_TENDENCY_PHLEGM_FOOD].score,
                    (int) p_report->scores[SHIZHEN_ASSESSMENT_TENDENCY_COLD_DAMP].score,
                    (int) p_report->scores[SHIZHEN_ASSESSMENT_TENDENCY_QI_BLOOD_DEF].score,
                    (int) p_report->scores[SHIZHEN_ASSESSMENT_TENDENCY_YIN_FLUID_DEF].score,
                    (int) p_report->scores[SHIZHEN_ASSESSMENT_TENDENCY_QI_STAG_BLOOD_STASIS].score,
                    (int) p_report->scores[SHIZHEN_ASSESSMENT_TENDENCY_EXTERIOR].score);
    {
        size_t const used = strlen(p_report->debug_text);
        (void) snprintf(&p_report->debug_text[used],
                        sizeof(p_report->debug_text) - used,
                        " smell_valid=%u bad_breath=%u smell_raw=%u "
                        "pulse_completed=%u pulse_valid=%u pulse_samples=%u pulse_pp=%u pulse_tags=0x%08lx",
                        p_input->smell_valid ? 1U : 0U,
                        p_input->bad_breath ? 1U : 0U,
                        (unsigned int) p_input->smell_raw,
                        p_input->pulse.completed ? 1U : 0U,
                        p_input->pulse.valid ? 1U : 0U,
                        (unsigned int) p_input->pulse.sample_count,
                        (unsigned int) p_input->pulse.average_peak_to_peak,
                        (unsigned long) p_input->pulse.tags);
    }
}
