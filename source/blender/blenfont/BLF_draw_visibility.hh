/* SPDX-FileCopyrightText: 2026 Blender Authors
 *
 * SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

namespace blender {

namespace gpu {
class StorageBuf;
}

/**
 * Begin a text batch whose glyphs can be hidden using a GPU array of uint visibility values.
 * End with #BLF_batch_draw_end before releasing the array.
 */
void BLF_batch_draw_begin_with_visibility(gpu::StorageBuf &visibility);

/** Set the visibility index for subsequent glyphs. -1 draws without a visibility check. */
void BLF_batch_draw_set_visibility_index(int index);

}  // namespace blender
