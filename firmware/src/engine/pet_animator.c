#include "pet_animator.h"

#include <stddef.h>

static bool is_valid_action(pet_action_t action) {
    return (int)action >= (int)PET_IDLE && (int)action <= (int)PET_SLEEP;
}

static void fill_fallback(pet_action_t action, bool quiet, uint64_t elapsed_ms, pet_frame_t *out_frame) {
    out_frame->action = is_valid_action(action) ? action : PET_IDLE;
    out_frame->phase = PET_ANIM_PHASE_FALLBACK;
    out_frame->pose_index = 0;
    out_frame->frame_in_phase = 0;
    out_frame->breathe_px = 0;
    out_frame->quiet = quiet;
    out_frame->fallback = true;
    out_frame->elapsed_ms = elapsed_ms;
}

static bool validate_segment(const pet_anim_table_t *table,
                             uint16_t start,
                             uint16_t count,
                             uint64_t *total_ms) {
    if (count == 0) {
        *total_ms = 0;
        return true;
    }
    if ((uint32_t)start + (uint32_t)count > (uint32_t)table->frame_ref_count) {
        return false;
    }
    uint64_t sum = 0;
    for (uint16_t i = 0; i < count; i++) {
        const pet_anim_frame_ref_t *ref = &table->frames[start + i];
        if (ref->duration_ms == 0 || ref->pose_index >= table->pose_count) {
            return false;
        }
        sum += ref->duration_ms;
    }
    *total_ms = sum;
    return sum > 0;
}

static bool sample_segment(const pet_anim_table_t *table,
                           uint16_t start,
                           uint16_t count,
                           uint64_t offset_ms,
                           uint16_t *out_pose,
                           uint16_t *out_frame_idx) {
    uint64_t cursor = 0;
    for (uint16_t i = 0; i < count; i++) {
        const pet_anim_frame_ref_t *ref = &table->frames[start + i];
        uint64_t next = cursor + ref->duration_ms;
        if (offset_ms < next) {
            *out_pose = ref->pose_index;
            *out_frame_idx = i;
            return true;
        }
        cursor = next;
    }
    return false;
}

static int8_t compute_breathe_px(pet_action_t action, pet_anim_phase_t phase, uint64_t elapsed_ms) {
    bool active = (action == PET_IDLE || action == PET_MEETING) ||
                  (phase == PET_ANIM_PHASE_HOLD && (action == PET_CHEER || action == PET_SIGH));
    if (!active) {
        return 0;
    }
    uint64_t phase_ms = elapsed_ms % PET_ANIM_BREATHE_PERIOD_MS;
    return phase_ms >= (PET_ANIM_BREATHE_PERIOD_MS / 2u) ? 1 : 0;
}

void pet_animator_init(pet_animator_t *animator, pet_action_t initial_action, uint64_t now_ms) {
    if (animator == NULL) {
        return;
    }
    animator->action = is_valid_action(initial_action) ? initial_action : PET_IDLE;
    animator->quiet = false;
    animator->started_at_ms = now_ms;
}

void pet_animator_set_action(pet_animator_t *animator,
                             pet_action_t action,
                             bool quiet,
                             uint64_t now_ms,
                             bool force_restart) {
    if (animator == NULL) {
        return;
    }
    pet_action_t target = is_valid_action(action) ? action : PET_IDLE;
    if (!force_restart && animator->action == target && animator->quiet == quiet) {
        return;
    }
    animator->action = target;
    animator->quiet = quiet;
    animator->started_at_ms = now_ms;
}

uint64_t pet_animator_quantize_8fps(uint64_t now_ms) {
    return (now_ms / PET_ANIM_FRAME_STEP_MS) * PET_ANIM_FRAME_STEP_MS;
}

bool pet_animator_sample(const pet_animator_t *animator,
                         const pet_anim_table_t *table,
                         uint64_t now_ms,
                         pet_frame_t *out_frame) {
    if (out_frame == NULL) {
        return false;
    }
    if (animator == NULL) {
        fill_fallback(PET_IDLE, false, 0, out_frame);
        return false;
    }

    uint64_t elapsed = now_ms >= animator->started_at_ms ? (now_ms - animator->started_at_ms) : 0;
    if (table == NULL || table->frames == NULL || table->descs == NULL ||
        table->pose_count == 0 || table->frame_ref_count == 0 || table->action_count == 0) {
        fill_fallback(animator->action, animator->quiet, elapsed, out_frame);
        return false;
    }

    pet_action_t action = animator->action;
    if (!is_valid_action(action) || (uint16_t)action >= table->action_count) {
        fill_fallback(PET_IDLE, animator->quiet, elapsed, out_frame);
        return false;
    }

    const pet_anim_desc_t *desc = &table->descs[(uint16_t)action];
    if (desc->mode > (uint8_t)PET_ANIM_MODE_ENTRY_LOOP) {
        fill_fallback(action, animator->quiet, elapsed, out_frame);
        return false;
    }

    uint64_t entry_total = 0;
    uint64_t loop_total = 0;
    uint64_t quiet_total = 0;
    if (!validate_segment(table, desc->entry_start, desc->entry_count, &entry_total) ||
        !validate_segment(table, desc->loop_start, desc->loop_count, &loop_total) ||
        !validate_segment(table, desc->quiet_start, desc->quiet_count, &quiet_total)) {
        fill_fallback(action, animator->quiet, elapsed, out_frame);
        return false;
    }

    uint16_t active_loop_start = desc->loop_start;
    uint16_t active_loop_count = desc->loop_count;
    uint64_t active_loop_total = loop_total;
    if (animator->quiet && desc->quiet_count > 0) {
        active_loop_start = desc->quiet_start;
        active_loop_count = desc->quiet_count;
        active_loop_total = quiet_total;
    }

    pet_anim_phase_t phase = PET_ANIM_PHASE_LOOP;
    uint16_t pose_index = 0;
    uint16_t frame_in_phase = 0;
    bool ok = false;

    if (desc->mode == (uint8_t)PET_ANIM_MODE_LOOP) {
        if (active_loop_count == 0 || active_loop_total == 0) {
            fill_fallback(action, animator->quiet, elapsed, out_frame);
            return false;
        }
        phase = PET_ANIM_PHASE_LOOP;
        ok = sample_segment(table, active_loop_start, active_loop_count,
                            elapsed % active_loop_total, &pose_index, &frame_in_phase);
    } else if (desc->mode == (uint8_t)PET_ANIM_MODE_ENTRY_HOLD) {
        /* Quiet mode skips jump/exaggerated entry when quiet_loop is defined. */
        if (animator->quiet && desc->quiet_count > 0) {
            phase = PET_ANIM_PHASE_HOLD;
            ok = sample_segment(table, active_loop_start, active_loop_count,
                                elapsed % active_loop_total, &pose_index, &frame_in_phase);
        } else if (desc->entry_count > 0 && elapsed < entry_total) {
            phase = PET_ANIM_PHASE_ENTRY;
            ok = sample_segment(table, desc->entry_start, desc->entry_count,
                                elapsed, &pose_index, &frame_in_phase);
        } else if (active_loop_count > 0 && active_loop_total > 0) {
            uint64_t hold_elapsed = desc->entry_count > 0 ? (elapsed - entry_total) : elapsed;
            phase = PET_ANIM_PHASE_HOLD;
            ok = sample_segment(table, active_loop_start, active_loop_count,
                                hold_elapsed % active_loop_total, &pose_index, &frame_in_phase);
        } else if (desc->entry_count > 0) {
            const pet_anim_frame_ref_t *last = &table->frames[desc->entry_start + desc->entry_count - 1u];
            phase = PET_ANIM_PHASE_HOLD;
            pose_index = last->pose_index;
            frame_in_phase = desc->entry_count - 1u;
            ok = true;
        }
    } else {
        /* PET_ANIM_MODE_ENTRY_LOOP: play entry once (even in quiet meeting mode), then loop. */
        if (desc->entry_count > 0 && elapsed < entry_total) {
            phase = PET_ANIM_PHASE_ENTRY;
            ok = sample_segment(table, desc->entry_start, desc->entry_count,
                                elapsed, &pose_index, &frame_in_phase);
        } else if (active_loop_count > 0 && active_loop_total > 0) {
            uint64_t loop_elapsed = desc->entry_count > 0 ? (elapsed - entry_total) : elapsed;
            phase = PET_ANIM_PHASE_LOOP;
            ok = sample_segment(table, active_loop_start, active_loop_count,
                                loop_elapsed % active_loop_total, &pose_index, &frame_in_phase);
        } else if (desc->entry_count > 0) {
            phase = PET_ANIM_PHASE_LOOP;
            ok = sample_segment(table, desc->entry_start, desc->entry_count,
                                elapsed % entry_total, &pose_index, &frame_in_phase);
        }
    }

    if (!ok) {
        fill_fallback(action, animator->quiet, elapsed, out_frame);
        return false;
    }

    out_frame->action = action;
    out_frame->phase = phase;
    out_frame->pose_index = pose_index;
    out_frame->frame_in_phase = frame_in_phase;
    out_frame->breathe_px = compute_breathe_px(action, phase, elapsed);
    out_frame->quiet = animator->quiet;
    out_frame->fallback = false;
    out_frame->elapsed_ms = elapsed;
    return true;
}
