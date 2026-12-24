#include "alert_queue.h"
#include <string.h>

static void dedup_prune(alert_scheduler_t* sched, uint64_t mono_now_ms) {
    int write_idx = 0;
    for (int i = 0; i < sched->history_count; i++) {
        const alert_dedup_entry_t* e = &sched->history[i];
        if (!e->valid) {
            continue;
        }
        bool expired = (mono_now_ms >= e->recorded_at_ms) &&
                       ((mono_now_ms - e->recorded_at_ms) >= ALERT_DEDUP_WINDOW_MS);
        if (!expired) {
            sched->history[write_idx++] = *e;
        }
    }
    sched->history_count = write_idx;
}

static bool dedup_contains(alert_scheduler_t* sched, const char* event_id, uint64_t mono_now_ms) {
    if (!event_id || event_id[0] == '\0') {
        return false;
    }
    if (sched->has_active && strcmp(sched->active_alert.event_id, event_id) == 0) {
        return true;
    }
    for (int i = 0; i < sched->count; i++) {
        if (strcmp(sched->queue[i].event_id, event_id) == 0) {
            return true;
        }
    }
    dedup_prune(sched, mono_now_ms);
    for (int i = 0; i < sched->history_count; i++) {
        if (sched->history[i].valid && strcmp(sched->history[i].event_id, event_id) == 0) {
            return true;
        }
    }
    return false;
}

static void dedup_record(alert_scheduler_t* sched, const char* event_id, uint64_t mono_now_ms) {
    if (!event_id || event_id[0] == '\0') {
        return;
    }
    dedup_prune(sched, mono_now_ms);
    for (int i = 0; i < sched->history_count; i++) {
        if (sched->history[i].valid && strcmp(sched->history[i].event_id, event_id) == 0) {
            sched->history[i].recorded_at_ms = mono_now_ms;
            return;
        }
    }
    if (sched->history_count >= ALERT_DEDUP_CAPACITY) {
        /* Evict oldest entry (index 0) to stay strictly bounded. */
        for (int i = 0; i < ALERT_DEDUP_CAPACITY - 1; i++) {
            sched->history[i] = sched->history[i + 1];
        }
        sched->history_count = ALERT_DEDUP_CAPACITY - 1;
    }
    alert_dedup_entry_t* slot = &sched->history[sched->history_count++];
    strncpy(slot->event_id, event_id, sizeof(slot->event_id) - 1);
    slot->event_id[sizeof(slot->event_id) - 1] = '\0';
    slot->recorded_at_ms = mono_now_ms;
    slot->valid = true;
}

static void clear_medium_internal(alert_scheduler_t* sched, uint64_t mono_now_ms, bool record_history) {
    if (!sched) return;
    int write_idx = 0;
    for (int i = 0; i < sched->count; i++) {
        if (sched->queue[i].priority == PRIORITY_HIGH) {
            sched->queue[write_idx++] = sched->queue[i];
        } else if (record_history) {
            dedup_record(sched, sched->queue[i].event_id, mono_now_ms);
        }
    }
    sched->count = write_idx;
}

static int normalize_duration_sec(int raw_sec) {
    if (raw_sec <= 0) {
        return ALERT_DEFAULT_DURATION_SEC;
    }
    if (raw_sec < ALERT_MIN_DURATION_SEC) {
        return ALERT_MIN_DURATION_SEC;
    }
    if (raw_sec > ALERT_MAX_DURATION_SEC) {
        return ALERT_MAX_DURATION_SEC;
    }
    return raw_sec;
}

static void activate_alert(alert_scheduler_t* sched, const alert_payload_t* item, uint64_t mono_now_ms) {
    sched->has_active = true;
    sched->active_alert = *item;
    sched->active_started_ms = mono_now_ms;
    if (item->priority == PRIORITY_HIGH) {
        sched->remaining_sec = 0;
        sched->active_deadline_ms = 0;
    } else {
        int dur_sec = normalize_duration_sec(item->duration_sec);
        sched->active_alert.duration_sec = dur_sec;
        sched->remaining_sec = dur_sec;
        sched->active_deadline_ms = mono_now_ms + (uint64_t)dur_sec * 1000ULL;
    }
}

void alert_scheduler_init(alert_scheduler_t* sched) {
    if (!sched) return;
    memset(sched, 0, sizeof(alert_scheduler_t));
}

void alert_scheduler_clear_medium(alert_scheduler_t* sched) {
    clear_medium_internal(sched, 0, false);
}

int alert_scheduler_push_at(alert_scheduler_t* sched,
                            const alert_payload_t* alert,
                            work_mode_t current_mode,
                            uint64_t mono_now_ms) {
    if (!sched || !alert) return 0;

    if (dedup_contains(sched, alert->event_id, mono_now_ms)) {
        return 0; // 当前项、等待项或去重历史内已存在，忽略内容变更与重播
    }

    alert_payload_t item = *alert;
    alert_ingress_decision_t decision = alert_filter_check_ingress(current_mode, &item);

    if (decision == ALERT_DECISION_DROP) {
        dedup_record(sched, item.event_id, mono_now_ms);
        return 0; // 静默丢弃
    }
    if (decision == ALERT_DECISION_STATUS_DOT) {
        dedup_record(sched, item.event_id, mono_now_ms);
        return 1; // 仅状态栏打点
    }

    // 若当前屏幕空闲，直接弹出
    if (!sched->has_active) {
        activate_alert(sched, &item, mono_now_ms);
        return 2; // 立即弹出
    }

    // 若当前正在展示 Medium
    if (sched->active_alert.priority == PRIORITY_MEDIUM) {
        if (item.priority == PRIORITY_HIGH) {
            // 被抢占的 Medium 进入历史，防止 QoS 重投重播
            dedup_record(sched, sched->active_alert.event_id, mono_now_ms);
            activate_alert(sched, &item, mono_now_ms);
            return 3; // 抢占
        } else {
            // 新到达的 Medium 进入排队队列
            if (sched->count >= ALERT_QUEUE_CAPACITY) {
                // 队列已满，丢弃最老的一条 Medium 并记入历史
                dedup_record(sched, sched->queue[0].event_id, mono_now_ms);
                for (int i = 0; i < ALERT_QUEUE_CAPACITY - 1; i++) {
                    sched->queue[i] = sched->queue[i + 1];
                }
                sched->count = ALERT_QUEUE_CAPACITY - 1;
            }
            sched->queue[sched->count++] = item;
            return 4; // 排队
        }
    }

    // 若当前正在展示 High
    if (sched->active_alert.priority == PRIORITY_HIGH) {
        if (item.priority == PRIORITY_HIGH) {
            // 不同 event_id 替换展示并重置，原 High 记入历史
            dedup_record(sched, sched->active_alert.event_id, mono_now_ms);
            activate_alert(sched, &item, mono_now_ms);
            return 5; // 替换
        } else {
            // 新到达的 Medium 进入排队
            if (sched->count >= ALERT_QUEUE_CAPACITY) {
                dedup_record(sched, sched->queue[0].event_id, mono_now_ms);
                for (int i = 0; i < ALERT_QUEUE_CAPACITY - 1; i++) {
                    sched->queue[i] = sched->queue[i + 1];
                }
                sched->count = ALERT_QUEUE_CAPACITY - 1;
            }
            sched->queue[sched->count++] = item;
            return 4; // 排队
        }
    }

    return 0;
}

int alert_scheduler_push(alert_scheduler_t* sched, const alert_payload_t* alert, work_mode_t current_mode) {
    return alert_scheduler_push_at(sched, alert, current_mode, 0);
}

static bool dismiss_internal(alert_scheduler_t* sched,
                             long long unix_now,
                             work_mode_t current_mode,
                             uint64_t mono_now_ms,
                             bool record_history) {
    if (!sched) return false;

    if (sched->has_active && record_history) {
        dedup_record(sched, sched->active_alert.event_id, mono_now_ms);
    }
    sched->has_active = false;
    memset(&sched->active_alert, 0, sizeof(alert_payload_t));
    sched->remaining_sec = 0;
    sched->active_started_ms = 0;
    sched->active_deadline_ms = 0;

    while (sched->count > 0) {
        // 出队队首元素
        alert_payload_t next = sched->queue[0];
        for (int i = 0; i < sched->count - 1; i++) {
            sched->queue[i] = sched->queue[i + 1];
        }
        sched->count--;

        bool clear_all_med = false;
        bool valid = alert_filter_check_egress(current_mode, &next, unix_now, &clear_all_med);

        if (clear_all_med) {
            if (record_history) {
                dedup_record(sched, next.event_id, mono_now_ms);
            }
            clear_medium_internal(sched, mono_now_ms, record_history);
            return false;
        }

        if (valid) {
            activate_alert(sched, &next, mono_now_ms);
            return true;
        }
        if (record_history) {
            dedup_record(sched, next.event_id, mono_now_ms);
        }
    }

    return false;
}

bool alert_scheduler_dismiss_at(alert_scheduler_t* sched,
                                long long unix_now,
                                uint64_t mono_now_ms,
                                work_mode_t current_mode) {
    return dismiss_internal(sched, unix_now, current_mode, mono_now_ms, true);
}

void alert_scheduler_tick_at(alert_scheduler_t* sched,
                             long long unix_now,
                             uint64_t mono_now_ms,
                             work_mode_t current_mode) {
    if (!sched || !sched->has_active) return;

    // High 告警绝不受单调超时或墙上时钟跳变影响，必须手动确认
    if (sched->active_alert.priority == PRIORITY_HIGH) {
        return;
    }

    sched->remaining_sec = alert_scheduler_get_remaining_sec_at(sched, mono_now_ms);
    if (sched->active_deadline_ms > 0 && mono_now_ms >= sched->active_deadline_ms) {
        dismiss_internal(sched, unix_now, current_mode, mono_now_ms, true);
    }
}

int alert_scheduler_get_remaining_sec_at(const alert_scheduler_t* sched, uint64_t mono_now_ms) {
    if (!sched || !sched->has_active || sched->active_alert.priority == PRIORITY_HIGH) {
        return 0;
    }
    if (sched->active_deadline_ms == 0 || mono_now_ms >= sched->active_deadline_ms) {
        return 0;
    }
    uint64_t remain_ms = sched->active_deadline_ms - mono_now_ms;
    return (int)((remain_ms + 999ULL) / 1000ULL);
}

uint64_t alert_scheduler_get_active_started_ms(const alert_scheduler_t* sched) {
    if (!sched || !sched->has_active) {
        return 0;
    }
    return sched->active_started_ms;
}

bool alert_scheduler_dismiss(alert_scheduler_t* sched, long long now, work_mode_t current_mode) {
    return dismiss_internal(sched, now, current_mode, 0, true);
}

void alert_scheduler_tick(alert_scheduler_t* sched, long long now, work_mode_t current_mode) {
    if (!sched || !sched->has_active) return;

    // High 告警绝不受倒计时自动关闭影响，必须物理确认
    if (sched->active_alert.priority == PRIORITY_HIGH) {
        return;
    }

    if (sched->remaining_sec > 0) {
        sched->remaining_sec--;
        if (sched->remaining_sec <= 0) {
            alert_scheduler_dismiss(sched, now, current_mode);
        }
    }
}

const alert_payload_t* alert_scheduler_get_active(const alert_scheduler_t* sched) {
    if (!sched || !sched->has_active) return NULL;
    return &sched->active_alert;
}

int alert_scheduler_get_remaining_sec(const alert_scheduler_t* sched) {
    if (!sched || !sched->has_active) return 0;
    return sched->remaining_sec;
}
