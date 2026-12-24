#ifndef ALERT_QUEUE_H
#define ALERT_QUEUE_H

#include "sprite_types.h"
#include "alert_filter.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ALERT_QUEUE_CAPACITY 5
#define ALERT_DEDUP_CAPACITY 32
#define ALERT_DEDUP_WINDOW_MS 300000ULL
#define ALERT_DEFAULT_DURATION_SEC 8
#define ALERT_MIN_DURATION_SEC 3
#define ALERT_MAX_DURATION_SEC 60

typedef struct {
    char event_id[64];
    uint64_t recorded_at_ms;
    bool valid;
} alert_dedup_entry_t;

typedef struct {
    alert_payload_t queue[ALERT_QUEUE_CAPACITY];
    int count;
    bool has_active;
    alert_payload_t active_alert;
    int remaining_sec;
    uint64_t active_started_ms;
    uint64_t active_deadline_ms;
    alert_dedup_entry_t history[ALERT_DEDUP_CAPACITY];
    int history_count;
} alert_scheduler_t;

void alert_scheduler_init(alert_scheduler_t* sched);

// 投递新告警 (显式单调毫秒时钟, 覆盖当前/等待/历史有界去重)
int alert_scheduler_push_at(alert_scheduler_t* sched,
                            const alert_payload_t* alert,
                            work_mode_t current_mode,
                            uint64_t mono_now_ms);

// 单调截止时间驱动 (区分 unix_now 协议有效期 与 mono_now_ms 展示寿命)
void alert_scheduler_tick_at(alert_scheduler_t* sched,
                             long long unix_now,
                             uint64_t mono_now_ms,
                             work_mode_t current_mode);

// 手动消除或到期切换 (显式 unix_now 与 mono_now_ms)
bool alert_scheduler_dismiss_at(alert_scheduler_t* sched,
                                long long unix_now,
                                uint64_t mono_now_ms,
                                work_mode_t current_mode);

// 获取基于单调时钟的剩余展示秒数 (high 返回 0)
int alert_scheduler_get_remaining_sec_at(const alert_scheduler_t* sched, uint64_t mono_now_ms);

// 获取当前活跃告警真正开始展示的单调毫秒时刻
uint64_t alert_scheduler_get_active_started_ms(const alert_scheduler_t* sched);

// 迁移期兼容入口 (待 PA-14 在两端迁移后移除)
int alert_scheduler_push(alert_scheduler_t* sched, const alert_payload_t* alert, work_mode_t current_mode);
void alert_scheduler_tick(alert_scheduler_t* sched, long long now, work_mode_t current_mode);
bool alert_scheduler_dismiss(alert_scheduler_t* sched, long long now, work_mode_t current_mode);

// 获取当前展示中的活跃告警
const alert_payload_t* alert_scheduler_get_active(const alert_scheduler_t* sched);

// 获取当前活跃告警在调度器中的展示剩余秒数 (R3-07, 兼容入口)
int alert_scheduler_get_remaining_sec(const alert_scheduler_t* sched);

// 清空等待队列中的所有 Medium 告警
void alert_scheduler_clear_medium(alert_scheduler_t* sched);

#ifdef __cplusplus
}
#endif

#endif // ALERT_QUEUE_H
