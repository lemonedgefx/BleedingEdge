/* SPDX-FileCopyrightText: 2026 Blender Authors
 *
 * SPDX-License-Identifier: GPL-2.0-or-later */

#pragma once

#include "gpu_shader_compat.hh"

namespace draw::viewer_text {

struct VisibilityResources {
  [[sampler(0)]] const sampler2DDepth scene_depth_tx;
  [[sampler(1)]] const sampler2DDepth in_front_depth_tx;
  [[push_constant]] const float4x4 view_projection;
  [[push_constant]] const int anchor_count;
  [[push_constant]] const int dispatch_width;
  [[push_constant]] const bool has_in_front_depth;
  [[storage(0, read)]] const float4 (&anchors)[];
  [[storage(1, write)]] uint (&visibility)[];
  [[storage(2, read)]] const int4 (&triangle_ranges)[];
  [[storage(3, read)]] const float4 (&mesh_positions)[];
  [[storage(4, read)]] const int4 (&mesh_triangles)[];
  [[storage(5, read)]] const int (&triangle_indices)[];
};

struct DepthFootprint {
  int2 size;
  int2 lower;
  int2 upper;
  float4 depths;
};

int2 footprint_texel(const DepthFootprint &footprint, int index)
{
  return int2((index & 1) == 0 ? footprint.lower.x : footprint.upper.x,
              (index & 2) == 0 ? footprint.lower.y : footprint.upper.y);
}

DepthFootprint depth_near_anchor(sampler2DDepth depth_tx, float2 uv)
{
  DepthFootprint footprint;
  footprint.size = textureSize(depth_tx, 0);
  const int2 texel = int2(floor(uv * float2(footprint.size) - 0.5f));
  footprint.lower = clamp(texel, int2(0), footprint.size - 1);
  footprint.upper = clamp(texel + 1, int2(0), footprint.size - 1);
  for (int i = 0; i < 4; i++) {
    footprint.depths[i] = texelFetch(depth_tx, footprint_texel(footprint, i), 0).r;
  }
  return footprint;
}

float farthest_depth(const DepthFootprint &footprint)
{
  /* A surface at a subpixel anchor can be closer or farther at the surrounding pixel centers.
   * Keep labels at silhouettes and on sloped surfaces if one of these samples is behind them. */
  const float4 depths = footprint.depths;
  return max(max(depths.x, depths.y), max(depths.z, depths.w));
}

float cross_2d(float2 a, float2 b)
{
  return a.x * b.y - a.y * b.x;
}

float triangle_depth(float4 a, float4 b, float4 c, float2 ndc)
{
  /* Solve for barycentric weights at the pixel in clip space. This also handles triangles
   * crossing the near plane without dividing by the individual vertex w values. */
  const float2 qa = a.xy - ndc * a.w;
  const float2 qb = b.xy - ndc * b.w;
  const float2 qc = c.xy - ndc * c.w;
  const float3 weights = float3(cross_2d(qb, qc), cross_2d(qc, qa), cross_2d(qa, qb));
  const float sum = weights.x + weights.y + weights.z;
  if (sum == 0.0f) {
    return -1.0f;
  }
  const float3 barycentric = weights / sum;
  if (any(lessThan(barycentric, float3(-1e-5f)))) {
    return -1.0f;
  }
  const float2 zw = a.zw * barycentric.x + b.zw * barycentric.y + c.zw * barycentric.z;
  return zw.y > 0.0f ? 0.5f * (zw.x / zw.y) + 0.5f : -1.0f;
}

bool depth_matches_mesh(const VisibilityResources &srt,
                        int2 triangle_range,
                        const DepthFootprint &footprint,
                        float epsilon)
{
  float2 ndc[4];
  for (int i = 0; i < 4; i++) {
    ndc[i] = (float2(footprint_texel(footprint, i)) + 0.5f) *
                 (2.0f / float2(footprint.size)) -
             1.0f;
  }
  /* At a crease, all four depth samples can lie on incident faces in front of the anchor.
   * Compare each triangle and the depth buffer at the same pixel to identify those samples. */
  for (int j = 0; j < triangle_range.y; j++) {
    const int triangle = srt.triangle_indices[triangle_range.x + j];
    const int3 vertices = srt.mesh_triangles[triangle].xyz;
    const float4 a = srt.view_projection * srt.mesh_positions[vertices.x];
    const float4 b = srt.view_projection * srt.mesh_positions[vertices.y];
    const float4 c = srt.view_projection * srt.mesh_positions[vertices.z];
    for (int i = 0; i < 4; i++) {
      const float depth = triangle_depth(a, b, c, ndc[i]);
      if (depth >= 0.0f && depth <= 1.0f && abs(footprint.depths[i] - depth) <= epsilon) {
        return true;
      }
    }
  }
  return false;
}

[[compute, local_size(64)]] void visibility_main(
    [[resource_table]] VisibilityResources &srt,
    [[global_invocation_id]] const uint3 invocation)
{
  const int index = int(invocation.x + invocation.y * uint(srt.dispatch_width));
  if (index >= srt.anchor_count) {
    return;
  }
  const float4 anchor = srt.anchors[index];
  const float4 clip = srt.view_projection * float4(anchor.xyz, 1.0f);
  if (clip.w <= 0.0f) {
    srt.visibility[index] = 0u;
    return;
  }
  const float3 projected = (clip.xyz / clip.w) * 0.5f + 0.5f;
  if (!(all(greaterThanEqual(projected, float3(0.0f))) &&
        all(lessThanEqual(projected, float3(1.0f)))))
  {
    srt.visibility[index] = 0u;
    return;
  }

  const bool in_front = anchor.w != 0.0f;
  if (in_front && !srt.has_in_front_depth) {
    srt.visibility[index] = 1u;
    return;
  }
  /* In Front surfaces are composited above ordinary objects regardless of their depth. */
  if (!in_front && srt.has_in_front_depth &&
      farthest_depth(depth_near_anchor(srt.in_front_depth_tx, projected.xy)) < 1.0f)
  {
    srt.visibility[index] = 0u;
    return;
  }
  const DepthFootprint footprint = in_front ?
                                        depth_near_anchor(srt.in_front_depth_tx, projected.xy) :
                                        depth_near_anchor(srt.scene_depth_tx, projected.xy);
  /* Same depth precision allowance as the overlay outline occlusion test. */
  constexpr float epsilon = 3.0f / 8388608.0f;
  bool visible = projected.z <= farthest_depth(footprint) + epsilon;
  const int2 triangle_range = srt.triangle_ranges[index].xy;
  if (!visible && triangle_range.y > 0) {
    visible = depth_matches_mesh(srt, triangle_range, footprint, epsilon);
  }
  srt.visibility[index] = visible ? 1u : 0u;
}

}  // namespace draw::viewer_text

PipelineCompute draw_viewer_text_visibility(draw::viewer_text::visibility_main);
