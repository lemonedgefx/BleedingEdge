/* SPDX-FileCopyrightText: 2016 Blender Authors
 *
 * SPDX-License-Identifier: GPL-2.0-or-later */

/** \file
 * \ingroup draw
 */

#include "BLI_array.hh"
#include "BLI_math_matrix_types.hh"
#include "BLI_sys_types.hh"

namespace blender {

#pragma once

struct ARegion;
struct DRWTextStore;
struct Mesh;
struct Object;
struct UnitSettings;
struct View3D;

namespace bke {
enum class AttrDomain : int8_t;
}

namespace gpu {
class StaticShader;
class Texture;
}

DRWTextStore *DRW_text_cache_create();
void DRW_text_cache_destroy(DRWTextStore *dt);

/* `draw_manager.cc` */
DRWTextStore *DRW_text_cache_ensure();

void DRW_text_cache_add(DRWTextStore *dt,
                        const float co[3],
                        const char *str,
                        int str_len,
                        short xoffs,
                        short yoffs,
                        short flag,
                        const uchar col[4],
                        const bool shadow = false,
                        const bool align_center = false,
                        const int visibility_index = -1);

/** Cache mesh triangles and return the range of incident triangles for each domain element. */
Array<int2> DRW_text_cache_add_visibility_mesh(DRWTextStore *dt,
                                              const Mesh &mesh,
                                              bke::AttrDomain domain,
                                              const float4x4 &object_to_world);

/** Add a world-space anchor for one label, shared by all its lines. */
int DRW_text_cache_add_visibility_anchor(DRWTextStore *dt,
                                        const float3 &position,
                                        const int2 &triangle_range,
                                        bool in_front);

/** Test label anchors against the viewport depth before drawing other overlays. */
void DRW_text_cache_compute_visibility(DRWTextStore *dt,
                                       gpu::StaticShader &visibility_shader,
                                       const float4x4 &view_projection,
                                       gpu::Texture *scene_depth,
                                       gpu::Texture *in_front_depth);

void DRW_text_cache_draw(DRWTextStore *dt, const ARegion *region, const View3D *v3d);

void DRW_text_edit_mesh_measure_stats(const ARegion *region,
                                      const View3D *v3d,
                                      const Object *ob,
                                      const UnitSettings &unit,
                                      DRWTextStore *dt = DRW_text_cache_ensure());

enum {
  // DRW_UNUSED_1 = (1 << 0),  /* dirty */
  DRW_TEXT_CACHE_GLOBALSPACE = (1 << 1),
  DRW_TEXT_CACHE_LOCALCLIP = (1 << 2),
  /* reference the string by pointer */
  DRW_TEXT_CACHE_STRING_PTR = (1 << 3),
};

}  // namespace blender
