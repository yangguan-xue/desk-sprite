#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "pet_animator.h"
#include "../ui/assets/sakura_actions.h"

static pet_anim_frame_ref_t g_frames[PET_ACTION_FRAME_REF_COUNT];
static pet_anim_desc_t g_descs[PET_ACTION_COUNT];

static pet_anim_table_t build_real_table(void) {
    assert(sizeof(pet_anim_frame_ref_t) == sizeof(pet_action_frame_ref_t));
    assert(sizeof(pet_anim_desc_t) == sizeof(pet_action_desc_t));
    for (int i = 0; i < PET_ACTION_FRAME_REF_COUNT; i++) {
        g_frames[i].pose_index = pet_action_frames[i].pose_index;
        g_frames[i].duration_ms = pet_action_frames[i].duration_ms;
    }
    for (int i = 0; i < PET_ACTION_COUNT; i++) {
        g_descs[i].mode = pet_action_descs[i].mode;
        g_descs[i].reserved = pet_action_descs[i].reserved;
        g_descs[i].entry_start = pet_action_descs[i].entry_start;
        g_descs[i].entry_count = pet_action_descs[i].entry_count;
        g_descs[i].loop_start = pet_action_descs[i].loop_start;
        g_descs[i].loop_count = pet_action_descs[i].loop_count;
        g_descs[i].quiet_start = pet_action_descs[i].quiet_start;
        g_descs[i].quiet_count = pet_action_descs[i].quiet_count;
    }
    pet_anim_table_t tbl = {
        .pose_count = PET_ACTION_POSE_COUNT,
        .frame_ref_count = PET_ACTION_FRAME_REF_COUNT,
        .action_count = PET_ACTION_COUNT,
        .frames = g_frames,
        .descs = g_descs,
    };
    return tbl;
}

static void test_enum_alignment_and_determinism(const pet_anim_table_t *tbl) {
    assert(PET_IDLE == 0 && PET_CODING == 1 && PET_MEETING == 2);
    assert(PET_CHEER == 3 && PET_SIGH == 4 && PET_ALERT == 5 && PET_SLEEP == 6);
    assert(tbl->descs[PET_IDLE].mode == PET_ANIM_MODE_LOOP);
    assert(tbl->descs[PET_CODING].mode == PET_ANIM_MODE_LOOP);
    assert(tbl->descs[PET_MEETING].mode == PET_ANIM_MODE_LOOP);
    assert(tbl->descs[PET_CHEER].mode == PET_ANIM_MODE_ENTRY_HOLD);
    assert(tbl->descs[PET_SIGH].mode == PET_ANIM_MODE_ENTRY_HOLD);
    assert(tbl->descs[PET_ALERT].mode == PET_ANIM_MODE_ENTRY_LOOP);
    assert(tbl->descs[PET_SLEEP].mode == PET_ANIM_MODE_LOOP);

    pet_animator_t anim;
    pet_animator_init(&anim, PET_CODING, 10000);
    pet_frame_t a, b;
    assert(pet_animator_sample(&anim, tbl, 10750, &a));
    assert(pet_animator_sample(&anim, tbl, 10750, &b));
    assert(memcmp(&a, &b, sizeof(a)) == 0);
    assert(!a.fallback);
    printf("[PASS] test_enum_alignment_and_determinism\n");
}

static void test_idle_blink_and_8fps_quantization(const pet_anim_table_t *tbl) {
    pet_animator_t anim;
    pet_animator_init(&anim, PET_IDLE, 1000);
    pet_frame_t f;

    assert(pet_animator_quantize_8fps(1000) == 1000);
    assert(pet_animator_quantize_8fps(1124) == 1000);
    assert(pet_animator_quantize_8fps(1125) == 1125);

    /* Open: [0, 5075), blink: [5075, 5300), repeats at 5300. */
    assert(pet_animator_sample(&anim, tbl, 1000 + 0, &f));
    assert(f.frame_in_phase == 0 && f.phase == PET_ANIM_PHASE_LOOP);
    assert(f.breathe_px == 0);

    assert(pet_animator_sample(&anim, tbl, 1000 + 1200, &f));
    assert(f.breathe_px == 1);

    assert(pet_animator_sample(&anim, tbl, 1000 + 5074, &f));
    assert(f.frame_in_phase == 0);

    assert(pet_animator_sample(&anim, tbl, 1000 + 5075, &f));
    assert(f.frame_in_phase == 1);

    assert(pet_animator_sample(&anim, tbl, 1000 + 5300, &f));
    assert(f.frame_in_phase == 0);

    /* Long time jump (>1 hour) stays bounded and exact. */
    assert(pet_animator_sample(&anim, tbl, 1000 + 5300ull * 1000ull + 5100ull, &f));
    assert(f.frame_in_phase == 1);
    printf("[PASS] test_idle_blink_and_8fps_quantization\n");
}

static void test_one_shot_entry_hold_and_quiet_cheer(const pet_anim_table_t *tbl) {
    pet_animator_t anim;
    pet_animator_init(&anim, PET_CHEER, 5000);
    pet_frame_t f;

    /* Normal cheer: 200+200+250+250+200+400 = 1500ms entry, then holds cheer_6. */
    assert(pet_animator_sample(&anim, tbl, 5000 + 0, &f));
    assert(f.phase == PET_ANIM_PHASE_ENTRY && f.frame_in_phase == 0);
    uint16_t start_pose = f.pose_index;

    assert(pet_animator_sample(&anim, tbl, 5000 + 400, &f));
    assert(f.phase == PET_ANIM_PHASE_ENTRY && f.frame_in_phase == 2); /* jump peak */

    assert(pet_animator_sample(&anim, tbl, 5000 + 1499, &f));
    assert(f.phase == PET_ANIM_PHASE_ENTRY && f.frame_in_phase == 5);
    uint16_t settle_pose = f.pose_index;
    assert(settle_pose != start_pose);

    /* Entry finishes once and stays on settle pose forever (no replay). */
    assert(pet_animator_sample(&anim, tbl, 5000 + 1500, &f));
    assert(f.phase == PET_ANIM_PHASE_HOLD && f.pose_index == settle_pose);
    assert(pet_animator_sample(&anim, tbl, 5000 + 60000, &f));
    assert(f.phase == PET_ANIM_PHASE_HOLD && f.pose_index == settle_pose);

    /* Meeting quiet variant skips jump frames and holds smile immediately. */
    pet_animator_set_action(&anim, PET_CHEER, true, 70000, false);
    assert(pet_animator_sample(&anim, tbl, 70000, &f));
    assert(f.phase == PET_ANIM_PHASE_HOLD && f.pose_index == settle_pose && f.quiet);
    printf("[PASS] test_one_shot_entry_hold_and_quiet_cheer\n");
}

static void test_alert_entry_loop_and_repeat_mode_stability(const pet_anim_table_t *tbl) {
    pet_animator_t anim;
    pet_animator_init(&anim, PET_ALERT, 2000);
    pet_frame_t f;

    /* Entry: 500 + 500 = 1000ms; loop: 1000 + 1000 = 2000ms. */
    assert(pet_animator_sample(&anim, tbl, 2000, &f));
    assert(f.phase == PET_ANIM_PHASE_ENTRY && f.frame_in_phase == 0);
    assert(pet_animator_sample(&anim, tbl, 2500, &f));
    assert(f.phase == PET_ANIM_PHASE_ENTRY && f.frame_in_phase == 1);
    assert(pet_animator_sample(&anim, tbl, 3000, &f));
    assert(f.phase == PET_ANIM_PHASE_LOOP && f.frame_in_phase == 0);
    assert(pet_animator_sample(&anim, tbl, 4000, &f));
    assert(f.phase == PET_ANIM_PHASE_LOOP && f.frame_in_phase == 1);
    assert(pet_animator_sample(&anim, tbl, 5000, &f));
    assert(f.phase == PET_ANIM_PHASE_LOOP && f.frame_in_phase == 0);

    /* Re-submitting same action + quiet flag preserves started_at_ms. */
    uint64_t orig_start = anim.started_at_ms;
    pet_animator_set_action(&anim, PET_ALERT, false, 9999, false);
    assert(anim.started_at_ms == orig_start);

    /* Clock moving backward clamps elapsed to 0 instead of underflowing. */
    assert(pet_animator_sample(&anim, tbl, 100, &f));
    assert(f.elapsed_ms == 0 && f.phase == PET_ANIM_PHASE_ENTRY && f.frame_in_phase == 0);

    /* force_restart resets timeline start. */
    pet_animator_set_action(&anim, PET_ALERT, false, 9999, true);
    assert(anim.started_at_ms == 9999);
    printf("[PASS] test_alert_entry_loop_and_repeat_mode_stability\n");
}

static void test_invalid_resources_fallback_to_idle(const pet_anim_table_t *tbl) {
    pet_animator_t anim;
    pet_animator_init(&anim, PET_CODING, 100);
    pet_frame_t f;

    assert(!pet_animator_sample(&anim, NULL, 200, &f));
    assert(f.fallback && f.pose_index == 0 && f.phase == PET_ANIM_PHASE_FALLBACK);

    /* Zero-duration frame must be rejected cleanly. */
    pet_anim_frame_ref_t bad_frames[1] = {{0, 0}};
    pet_anim_desc_t bad_descs[1] = {{PET_ANIM_MODE_LOOP, 0, 0, 0, 0, 1, 0, 0}};
    pet_anim_table_t bad_tbl = {1, 1, 1, bad_frames, bad_descs};
    pet_animator_init(&anim, PET_IDLE, 100);
    assert(!pet_animator_sample(&anim, &bad_tbl, 200, &f));
    assert(f.fallback && f.pose_index == 0);

    /* Out-of-range pose_index must be rejected cleanly. */
    bad_frames[0].duration_ms = 500;
    bad_frames[0].pose_index = 99;
    assert(!pet_animator_sample(&anim, &bad_tbl, 200, &f));
    assert(f.fallback && f.pose_index == 0);

    /* Out-of-range action enum falls back safely to PET_IDLE. */
    pet_animator_set_action(&anim, (pet_action_t)99, false, 500, false);
    assert(anim.action == PET_IDLE);
    assert(pet_animator_sample(&anim, tbl, 500, &f));
    assert(!f.fallback && f.action == PET_IDLE);
    printf("[PASS] test_invalid_resources_fallback_to_idle\n");
}

int main(void) {
    pet_anim_table_t tbl = build_real_table();
    printf("Running test_pet_animator...\n");
    test_enum_alignment_and_determinism(&tbl);
    test_idle_blink_and_8fps_quantization(&tbl);
    test_one_shot_entry_hold_and_quiet_cheer(&tbl);
    test_alert_entry_loop_and_repeat_mode_stability(&tbl);
    test_invalid_resources_fallback_to_idle(&tbl);
    printf("All test_pet_animator tests passed successfully!\n");
    return 0;
}
