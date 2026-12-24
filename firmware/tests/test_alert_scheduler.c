#include <stdio.h>
#include <assert.h>
#include <string.h>

#include "sprite_types.h"
#include "alert_filter.h"
#include "alert_queue.h"

static void test_ingress_filtering() {
    alert_scheduler_t sched;
    alert_scheduler_init(&sched);

    alert_payload_t low_alert = {.priority = PRIORITY_LOW, .duration_sec = 10};
    strncpy(low_alert.event_id, "evt_low", sizeof(low_alert.event_id));

    alert_payload_t med_alert = {.priority = PRIORITY_MEDIUM, .duration_sec = 10, .sound = SOUND_DING};
    strncpy(med_alert.event_id, "evt_med", sizeof(med_alert.event_id));

    alert_payload_t high_alert = {.priority = PRIORITY_HIGH, .duration_sec = 0, .sound = SOUND_ALERT_BEEP};
    strncpy(high_alert.event_id, "evt_high", sizeof(high_alert.event_id));

    // 1. Sleep 模式: Low 和 Medium 被静默丢弃
    int rc = alert_scheduler_push(&sched, &low_alert, WORK_MODE_SLEEP);
    assert(rc == 0);
    assert(!sched.has_active);

    rc = alert_scheduler_push(&sched, &med_alert, WORK_MODE_SLEEP);
    assert(rc == 0);
    assert(!sched.has_active);

    // Sleep 模式: High 强穿透
    rc = alert_scheduler_push(&sched, &high_alert, WORK_MODE_SLEEP);
    assert(rc == 2);
    assert(sched.has_active);
    assert(sched.active_alert.priority == PRIORITY_HIGH);

    alert_scheduler_init(&sched);

    // 2. Meeting 模式: Low 被丢弃，Medium 和 High 被静音接收
    rc = alert_scheduler_push(&sched, &low_alert, WORK_MODE_MEETING);
    assert(rc == 0);

    rc = alert_scheduler_push(&sched, &med_alert, WORK_MODE_MEETING);
    assert(rc == 2);
    assert(sched.has_active);
    assert(sched.active_alert.force_mute == true);

    alert_scheduler_init(&sched);

    // 3. Coding 模式: Low 仅打点 (返回 1，不进队列)
    rc = alert_scheduler_push(&sched, &low_alert, WORK_MODE_CODING);
    assert(rc == 1);
    assert(!sched.has_active);

    printf("[PASS] test_ingress_filtering\n");
}

static void test_high_preemption_and_idempotency() {
    alert_scheduler_t sched;
    alert_scheduler_init(&sched);

    alert_payload_t med = {.priority = PRIORITY_MEDIUM, .duration_sec = 10};
    strncpy(med.event_id, "evt_med_1", sizeof(med.event_id));

    alert_payload_t high_1 = {.priority = PRIORITY_HIGH, .duration_sec = 0};
    strncpy(high_1.event_id, "evt_high_1", sizeof(high_1.event_id));

    alert_payload_t high_2 = {.priority = PRIORITY_HIGH, .duration_sec = 0};
    strncpy(high_2.event_id, "evt_high_2", sizeof(high_2.event_id));

    // 弹出 Medium
    alert_scheduler_push(&sched, &med, WORK_MODE_CODING);
    assert(sched.has_active);
    assert(strcmp(sched.active_alert.event_id, "evt_med_1") == 0);

    // High 到达 -> 立即打断抢占 Medium
    int rc = alert_scheduler_push(&sched, &high_1, WORK_MODE_CODING);
    assert(rc == 3); // 抢占
    assert(strcmp(sched.active_alert.event_id, "evt_high_1") == 0);

    // 相同 event_id 的 High 再次到达 -> 幂等去重丢弃
    rc = alert_scheduler_push(&sched, &high_1, WORK_MODE_CODING);
    assert(rc == 0);
    assert(strcmp(sched.active_alert.event_id, "evt_high_1") == 0);

    // 不同 event_id 的 High 到达 -> 替换展示
    rc = alert_scheduler_push(&sched, &high_2, WORK_MODE_CODING);
    assert(rc == 5); // 替换
    assert(strcmp(sched.active_alert.event_id, "evt_high_2") == 0);

    printf("[PASS] test_high_preemption_and_idempotency\n");
}

static void test_egress_recheck_sleep_clears_queue() {
    alert_scheduler_t sched;
    alert_scheduler_init(&sched);

    alert_payload_t med_active = {.priority = PRIORITY_MEDIUM, .duration_sec = 2};
    strncpy(med_active.event_id, "med_active", sizeof(med_active.event_id));

    alert_payload_t med_queued = {.priority = PRIORITY_MEDIUM, .duration_sec = 10};
    strncpy(med_queued.event_id, "med_queued", sizeof(med_queued.event_id));

    // 1. Coding 模式下激活一条 Medium，排队一条 Medium
    alert_scheduler_push(&sched, &med_active, WORK_MODE_CODING);
    alert_scheduler_push(&sched, &med_queued, WORK_MODE_CODING);
    assert(sched.count == 1);

    // 2. 模拟排队期间 Mac 锁屏，当前模式突变为 Sleep
    // 3. active 告警结束 (或者用户消除)
    long long now = 1000;
    bool has_next = alert_scheduler_dismiss(&sched, now, WORK_MODE_SLEEP);

    // 动态复核检测到 Sleep，清空所有排队 Medium，绝不唤醒屏幕
    assert(!has_next);
    assert(!sched.has_active);
    assert(sched.count == 0);

    printf("[PASS] test_egress_recheck_sleep_clears_queue\n");
}

static void test_egress_recheck_expiration() {
    alert_scheduler_t sched;
    alert_scheduler_init(&sched);

    alert_payload_t med_active = {.priority = PRIORITY_MEDIUM, .duration_sec = 2, .expire_at = 2000};
    strncpy(med_active.event_id, "med_active", sizeof(med_active.event_id));

    alert_payload_t med_expired = {.priority = PRIORITY_MEDIUM, .duration_sec = 10, .expire_at = 900};
    strncpy(med_expired.event_id, "med_expired", sizeof(med_expired.event_id));

    alert_payload_t med_valid = {.priority = PRIORITY_MEDIUM, .duration_sec = 10, .expire_at = 2000};
    strncpy(med_valid.event_id, "med_valid", sizeof(med_valid.event_id));

    alert_scheduler_push(&sched, &med_active, WORK_MODE_CODING);
    alert_scheduler_push(&sched, &med_expired, WORK_MODE_CODING);
    alert_scheduler_push(&sched, &med_valid, WORK_MODE_CODING);
    assert(sched.count == 2);

    long long now = 1000; // now(1000) > med_expired.expire_at(900)
    bool has_next = alert_scheduler_dismiss(&sched, now, WORK_MODE_CODING);

    // med_expired 被静默跳过，成功拉取 med_valid
    assert(has_next);
    assert(sched.has_active);
    assert(strcmp(sched.active_alert.event_id, "med_valid") == 0);
    assert(sched.count == 0);

    printf("[PASS] test_egress_recheck_expiration\n");
}

static void test_bounded_dedup_history() {
    alert_scheduler_t sched;
    alert_scheduler_init(&sched);

    alert_payload_t med = {.priority = PRIORITY_MEDIUM, .duration_sec = 8};
    strncpy(med.event_id, "evt_dup", sizeof(med.event_id));
    strncpy(med.title, "first", sizeof(med.title));

    /* 1. 活跃项重投（即使改标题）不得替换或重播 */
    assert(alert_scheduler_push_at(&sched, &med, WORK_MODE_CODING, 1000) == 2);
    strncpy(med.title, "changed", sizeof(med.title));
    assert(alert_scheduler_push_at(&sched, &med, WORK_MODE_CODING, 1500) == 0);
    assert(strcmp(sched.active_alert.title, "first") == 0);

    /* 2. 抢占被挤出的 Medium 进入历史，窗口内重投被拦截 */
    alert_payload_t high = {.priority = PRIORITY_HIGH, .duration_sec = 0};
    strncpy(high.event_id, "evt_h_preempt", sizeof(high.event_id));
    assert(alert_scheduler_push_at(&sched, &high, WORK_MODE_CODING, 2000) == 3);
    assert(alert_scheduler_push_at(&sched, &med, WORK_MODE_CODING, 2500) == 0);

    /* 3. 过滤丢弃的 sleep medium 同样记入历史 */
    alert_payload_t dropped = {.priority = PRIORITY_MEDIUM, .duration_sec = 8};
    strncpy(dropped.event_id, "evt_sleep_drop", sizeof(dropped.event_id));
    assert(alert_scheduler_push_at(&sched, &dropped, WORK_MODE_SLEEP, 3000) == 0);
    assert(alert_scheduler_push_at(&sched, &dropped, WORK_MODE_CODING, 3100) == 0);
    assert(sched.count == 0);

    /* 4. 300s 窗口到期后允许重新投递 */
    assert(alert_scheduler_push_at(&sched, &dropped, WORK_MODE_CODING, 3000 + ALERT_DEDUP_WINDOW_MS) == 4);
    assert(sched.count == 1);

    /* 5. 容量上限 32：写入第 33 项后淘汰最老项 */
    alert_scheduler_init(&sched);
    for (int i = 0; i < 33; i++) {
        alert_payload_t item = {.priority = PRIORITY_MEDIUM, .duration_sec = 8};
        snprintf(item.event_id, sizeof(item.event_id), "hist_%d", i);
        assert(alert_scheduler_push_at(&sched, &item, WORK_MODE_SLEEP, (uint64_t)(10000 + i)) == 0);
    }
    assert(sched.history_count == ALERT_DEDUP_CAPACITY);
    alert_payload_t oldest = {.priority = PRIORITY_MEDIUM, .duration_sec = 8};
    strncpy(oldest.event_id, "hist_0", sizeof(oldest.event_id));
    assert(alert_scheduler_push_at(&sched, &oldest, WORK_MODE_CODING, 11000) == 2);

    alert_payload_t newest = {.priority = PRIORITY_MEDIUM, .duration_sec = 8};
    strncpy(newest.event_id, "hist_32", sizeof(newest.event_id));
    assert(alert_scheduler_push_at(&sched, &newest, WORK_MODE_CODING, 11000) == 0);

    printf("[PASS] test_bounded_dedup_history\n");
}

static void test_monotonic_lifetime_and_sntp_jump() {
    alert_scheduler_t sched;
    alert_scheduler_init(&sched);

    /* 1. 同一秒内开始展示，入场动作结束 (1.5s) 但通知 (8s) 未到期绝不提前关闭 */
    alert_payload_t med = {.priority = PRIORITY_MEDIUM, .duration_sec = 0, .expire_at = 2000};
    strncpy(med.event_id, "evt_mono_1", sizeof(med.event_id));
    assert(alert_scheduler_push_at(&sched, &med, WORK_MODE_CODING, 1200) == 2);
    assert(alert_scheduler_get_active_started_ms(&sched) == 1200);
    assert(alert_scheduler_get_remaining_sec_at(&sched, 1900) == 8);
    alert_scheduler_tick_at(&sched, 1000, 2700, WORK_MODE_CODING);
    assert(sched.has_active && strcmp(sched.active_alert.event_id, "evt_mono_1") == 0);

    /* 2. SNTP 大幅向前/向后跳时不影响当前展示的剩余单调时间 */
    alert_scheduler_tick_at(&sched, 9999999, 5200, WORK_MODE_CODING);
    assert(sched.has_active && alert_scheduler_get_remaining_sec_at(&sched, 5200) == 4);
    alert_scheduler_tick_at(&sched, 10, 8199, WORK_MODE_CODING);
    assert(sched.has_active && alert_scheduler_get_remaining_sec_at(&sched, 8199) == 2);
    alert_scheduler_tick_at(&sched, 10, 8200, WORK_MODE_CODING);
    assert(sched.has_active && alert_scheduler_get_remaining_sec_at(&sched, 8200) == 1);

    /* 3. 排队第二条，跨多秒停顿后直接超时并从此刻开始计第二条寿命 */
    alert_payload_t med2 = {.priority = PRIORITY_MEDIUM, .duration_sec = 3, .expire_at = 5000};
    strncpy(med2.event_id, "evt_mono_2", sizeof(med2.event_id));
    assert(alert_scheduler_push_at(&sched, &med2, WORK_MODE_CODING, 3000) == 4);

    /* 停顿到 20000ms (> 9200ms 截止时间)，直接超时并激活 med2 */
    alert_scheduler_tick_at(&sched, 1500, 20000, WORK_MODE_CODING);
    assert(sched.has_active && strcmp(sched.active_alert.event_id, "evt_mono_2") == 0);
    assert(alert_scheduler_get_active_started_ms(&sched) == 20000);
    assert(alert_scheduler_get_remaining_sec_at(&sched, 20000) == 3);

    /* 4. 时长边界钳制: 90s -> 60s */
    alert_payload_t med_long = {.priority = PRIORITY_MEDIUM, .duration_sec = 90};
    strncpy(med_long.event_id, "evt_mono_long", sizeof(med_long.event_id));
    assert(alert_scheduler_dismiss_at(&sched, 1500, 21000, WORK_MODE_CODING) == false);
    assert(alert_scheduler_push_at(&sched, &med_long, WORK_MODE_CODING, 22000) == 2);
    assert(alert_scheduler_get_remaining_sec_at(&sched, 22000) == 60);

    /* 5. High 永不自动关闭，不受长时间推进或 SNTP 跳变影响 */
    alert_payload_t high = {.priority = PRIORITY_HIGH, .duration_sec = 5, .expire_at = 100};
    strncpy(high.event_id, "evt_mono_high", sizeof(high.event_id));
    assert(alert_scheduler_push_at(&sched, &high, WORK_MODE_CODING, 23000) == 3);
    alert_scheduler_tick_at(&sched, 99999999, 23000 + 3600000ULL, WORK_MODE_CODING);
    assert(sched.has_active && strcmp(sched.active_alert.event_id, "evt_mono_high") == 0);
    assert(alert_scheduler_get_remaining_sec_at(&sched, 5000000ULL) == 0);

    printf("[PASS] test_monotonic_lifetime_and_sntp_jump\n");
}

int main(void) {
    printf("Running test_alert_scheduler...\n");
    test_ingress_filtering();
    test_high_preemption_and_idempotency();
    test_egress_recheck_sleep_clears_queue();
    test_egress_recheck_expiration();
    test_bounded_dedup_history();
    test_monotonic_lifetime_and_sntp_jump();
    printf("All test_alert_scheduler tests passed successfully!\n");
    return 0;
}
