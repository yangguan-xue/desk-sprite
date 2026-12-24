#ifndef PET_ANIMATOR_H
#define PET_ANIMATOR_H

#include <stdbool.h>
#include <stdint.h>

#include "sprite_types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PET_ANIM_FRAME_STEP_MS 125u
#define PET_ANIM_BREATHE_PERIOD_MS 2400u

typedef enum {
    PET_ANIM_MODE_LOOP = 0,
    PET_ANIM_MODE_ENTRY_HOLD = 1,
    PET_ANIM_MODE_ENTRY_LOOP = 2
} pet_anim_mode_t;

typedef enum {
    PET_ANIM_PHASE_ENTRY = 0,
    PET_ANIM_PHASE_LOOP = 1,
    PET_ANIM_PHASE_HOLD = 2,
    PET_ANIM_PHASE_FALLBACK = 3
} pet_anim_phase_t;

/* Metadata mirror of generated pet_action_frame_ref_t in sakura_actions.h. */
typedef struct {
    uint16_t pose_index;
    uint16_t duration_ms;
} pet_anim_frame_ref_t;

/* Metadata mirror of generated pet_action_desc_t in sakura_actions.h. */
typedef struct {
    uint8_t mode;
    uint8_t reserved;
    uint16_t entry_start;
    uint16_t entry_count;
    uint16_t loop_start;
    uint16_t loop_count;
    uint16_t quiet_start;
    uint16_t quiet_count;
} pet_anim_desc_t;

typedef struct {
    uint16_t pose_count;
    uint16_t frame_ref_count;
    uint16_t action_count;
    const pet_anim_frame_ref_t *frames;
    const pet_anim_desc_t *descs;
} pet_anim_table_t;

typedef struct {
    pet_action_t action;
    bool quiet;
    uint64_t started_at_ms;
} pet_animator_t;

typedef struct {
    pet_action_t action;
    pet_anim_phase_t phase;
    uint16_t pose_index;
    uint16_t frame_in_phase;
    int8_t breathe_px;
    bool quiet;
    bool fallback;
    uint64_t elapsed_ms;
} pet_frame_t;

/* Initialize timeline state at monotonic millisecond timestamp. */
void pet_animator_init(pet_animator_t *animator, pet_action_t initial_action, uint64_t now_ms);

/* Switch action. Re-submitting the same action and quiet flag without
 * force_restart preserves started_at_ms so loops/entries never reset. */
void pet_animator_set_action(pet_animator_t *animator,
                             pet_action_t action,
                             bool quiet,
                             uint64_t now_ms,
                             bool force_restart);

/* Quantize logical monotonic time onto the 8 FPS (125 ms) display grid. */
uint64_t pet_animator_quantize_8fps(uint64_t now_ms);

/* Pure, side-effect-free timeline sampler. Returns false and fills a safe
 * idle fallback frame (pose_index=0, fallback=true) on invalid inputs or
 * malformed action metadata. */
bool pet_animator_sample(const pet_animator_t *animator,
                         const pet_anim_table_t *table,
                         uint64_t now_ms,
                         pet_frame_t *out_frame);

#ifdef __cplusplus
}
#endif

#endif /* PET_ANIMATOR_H */
