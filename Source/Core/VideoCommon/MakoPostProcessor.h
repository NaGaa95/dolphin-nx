// SPDX-License-Identifier: GPL-3.0-or-later
//
// Open MAKO post-processing (Spatial Scaler + SMAA 1x HIGH) implemented via
// Dolphin's AbstractGfx fragment pipelines so it runs identically on Deko3D,
// Drako3D, and Vulkan without requiring Lossless.dll.

#pragma once

#include <memory>

#include "Common/CommonTypes.h"
#include "Common/MathUtil.h"

class AbstractFramebuffer;
class AbstractPipeline;
class AbstractShader;
class AbstractTexture;

namespace VideoCommon
{
class MakoPostProcessor
{
public:
  MakoPostProcessor() = default;
  ~MakoPostProcessor();

  MakoPostProcessor(const MakoPostProcessor&) = delete;
  MakoPostProcessor& operator=(const MakoPostProcessor&) = delete;

  struct Output
  {
    const AbstractTexture* texture = nullptr;
    MathUtil::Rectangle<int> source_rc{};
  };

  // Applies enabled MAKO SMAA 1x HIGH and/or MAKO Spatial Scaler passes to
  // `source_texture` within `source_rc`, targeting `target_rc` dimensions.
  // Saves and restores the caller's currently bound framebuffer.
  // If neither pass runs (or initialization fails), returns {source_texture, source_rc}.
  Output Process(const AbstractTexture* source_texture, const MathUtil::Rectangle<int>& source_rc,
                 const MathUtil::Rectangle<int>& target_rc, bool smaa_enabled, bool scaler_enabled,
                 u32 scaler_sharpness);

private:
  bool EnsureVertexShader();
  bool EnsureSmaaResources();
  bool EnsureScalerResources();
  bool EnsureSmaaTargets(u32 width, u32 height);
  bool EnsureScaleTarget(u32 width, u32 height);
  void ReleaseTargets();

  bool m_vertex_attempted = false;
  bool m_smaa_attempted = false;
  bool m_scaler_attempted = false;

  std::unique_ptr<AbstractShader> m_vertex_shader;

  std::unique_ptr<AbstractShader> m_smaa_edges_ps;
  std::unique_ptr<AbstractShader> m_smaa_weights_ps;
  std::unique_ptr<AbstractShader> m_smaa_blend_ps;
  std::unique_ptr<AbstractPipeline> m_smaa_edges_pipeline;
  std::unique_ptr<AbstractPipeline> m_smaa_weights_pipeline;
  std::unique_ptr<AbstractPipeline> m_smaa_blend_pipeline;
  std::unique_ptr<AbstractTexture> m_smaa_area_tex;
  std::unique_ptr<AbstractTexture> m_smaa_search_tex;

  std::unique_ptr<AbstractTexture> m_smaa_edges_tex;
  std::unique_ptr<AbstractFramebuffer> m_smaa_edges_fb;
  std::unique_ptr<AbstractTexture> m_smaa_weights_tex;
  std::unique_ptr<AbstractFramebuffer> m_smaa_weights_fb;
  std::unique_ptr<AbstractTexture> m_smaa_output_tex;
  std::unique_ptr<AbstractFramebuffer> m_smaa_output_fb;
  u32 m_smaa_width = 0;
  u32 m_smaa_height = 0;

  std::unique_ptr<AbstractShader> m_scaler_ps;
  std::unique_ptr<AbstractPipeline> m_scaler_pipeline;
  std::unique_ptr<AbstractTexture> m_scale_output_tex;
  std::unique_ptr<AbstractFramebuffer> m_scale_output_fb;
  u32 m_scale_width = 0;
  u32 m_scale_height = 0;
};
}  // namespace VideoCommon
