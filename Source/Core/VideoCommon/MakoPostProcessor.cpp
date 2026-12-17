// SPDX-License-Identifier: GPL-3.0-or-later
//
// Open MAKO Spatial Scaler (GPL-3.0-or-later, from MAKO) and SMAA 1x HIGH (MIT,
// Copyright (C) 2013 Jorge Jimenez et al.) rendered through Dolphin's
// AbstractGfx fragment pipelines for Deko3D, Drako3D, and Vulkan.

#include "VideoCommon/MakoPostProcessor.h"

#include <algorithm>
#include <vector>

#include "Common/Logging/Log.h"
#include "VideoCommon/AbstractFramebuffer.h"
#include "VideoCommon/AbstractGfx.h"
#include "VideoCommon/AbstractPipeline.h"
#include "VideoCommon/AbstractShader.h"
#include "VideoCommon/AbstractTexture.h"
#include "VideoCommon/MakoSmaaTables.h"
#include "VideoCommon/RenderState.h"
#include "VideoCommon/TextureConfig.h"
#include "VideoCommon/VertexManagerBase.h"
#include "VideoCommon/VideoConfig.h"

namespace VideoCommon
{
namespace
{
struct MakoUniforms
{
  s32 src_offset_x = 0;
  s32 src_offset_y = 0;
  s32 src_size_x = 1;
  s32 src_size_y = 1;
  s32 src_tex_size_x = 1;
  s32 src_tex_size_y = 1;
  s32 dst_size_x = 1;
  s32 dst_size_y = 1;
  float sharpness = 0.5f;
  float pad0 = 0.0f;
  float pad1 = 0.0f;
  float pad2 = 0.0f;
};
static_assert(sizeof(MakoUniforms) == 48);

constexpr const char* MAKO_VERTEX_SHADER = R"(
VARYING_LOCATION(0) out vec2 v_uv;

void main() {
  v_uv = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
  vec2 pos = v_uv * vec2(2.0, -2.0) + vec2(-1.0, 1.0);
  gl_Position = vec4(pos.x, -pos.y, 0.0, 1.0);
}
)";

// Open MAKO Spatial Scaler (GPL-3.0-or-later).
// 9-tap folded sharpened cubic kernel (reconstructionTension = 0.8) with
// contrast-aware anti-ringing and bounded local sharpening (baseline = 3.0).
constexpr const char* MAKO_SCALER_FRAGMENT_SHADER = R"(
UBO_BINDING(std140, 1) uniform MakoBlock {
  ivec2 srcOffset;
  ivec2 srcSize;
  ivec2 srcTexSize;
  ivec2 dstSize;
  float sharpness;
  float pad0;
  float pad1;
  float pad2;
};

SAMPLER_BINDING(0) uniform sampler2DArray imgSrc;
VARYING_LOCATION(0) in vec2 v_uv;
FRAGMENT_OUTPUT_LOCATION(0) out vec4 ocol0;

float makoLuma(vec3 color) {
  return dot(color, vec3(0.2126, 0.7152, 0.0722));
}

vec4 sharpenedCubicWeights(float fraction) {
  float f2 = fraction * fraction;
  float f3 = f2 * fraction;
  const float reconstructionTension = 0.8;
  return vec4(
      reconstructionTension * (-fraction + 2.0 * f2 - f3),
      1.0 + (reconstructionTension - 3.0) * f2 + (2.0 - reconstructionTension) * f3,
      reconstructionTension * fraction + (3.0 - 2.0 * reconstructionTension) * f2 +
          (reconstructionTension - 2.0) * f3,
      reconstructionTension * (-f2 + f3));
}

void main() {
  vec2 dstCoord = gl_FragCoord.xy - vec2(0.5);
  vec2 texSize = max(vec2(srcTexSize), vec2(1.0));
  vec2 srcMin = vec2(srcOffset);
  vec2 srcMax = vec2(srcOffset + srcSize - ivec2(1));
  vec2 uvMin = (srcMin + vec2(0.5)) / texSize;
  vec2 uvMax = (srcMax + vec2(0.5)) / texSize;

  vec2 dstSizeF = max(vec2(dstSize), vec2(1.0));
  vec2 srcSizeF = max(vec2(srcSize), vec2(1.0));
  vec2 srcPos = srcMin + ((dstCoord + vec2(0.5)) * (srcSizeF / dstSizeF)) - vec2(0.5);
  vec2 base = floor(srcPos);
  vec2 fracVal = clamp(srcPos - base, vec2(0.0), vec2(1.0));

  vec4 wx = sharpenedCubicWeights(fracVal.x);
  vec4 wy = sharpenedCubicWeights(fracVal.y);

  float xWeight[3];
  float xCoord[3];
  xWeight[0] = wx.x;
  xCoord[0] = base.x - 1.0;
  float xCenterWeight = wx.y + wx.z;
  xWeight[1] = xCenterWeight;
  xCoord[1] = base.x + (abs(xCenterWeight) > 1e-6 ? (wx.z / xCenterWeight) : 0.5);
  xWeight[2] = wx.w;
  xCoord[2] = base.x + 2.0;

  float yWeight[3];
  float yCoord[3];
  yWeight[0] = wy.x;
  yCoord[0] = base.y - 1.0;
  float yCenterWeight = wy.y + wy.z;
  yWeight[1] = yCenterWeight;
  yCoord[1] = base.y + (abs(yCenterWeight) > 1e-6 ? (wy.z / yCenterWeight) : 0.5);
  yWeight[2] = wy.w;
  yCoord[2] = base.y + 2.0;

  vec4 reconstructed = vec4(0.0);
  for (int j = 0; j < 3; ++j) {
    vec4 row = vec4(0.0);
    for (int i = 0; i < 3; ++i) {
      vec2 uv = clamp((vec2(xCoord[i], yCoord[j]) + vec2(0.5)) / texSize, uvMin, uvMax);
      row += textureLod(imgSrc, vec3(uv, 0.0), 0.0) * xWeight[i];
    }
    reconstructed += row * yWeight[j];
  }

  ivec2 iMin = srcOffset;
  ivec2 iMax = srcOffset + srcSize - ivec2(1);
  ivec2 c00 = clamp(ivec2(base), iMin, iMax);
  ivec2 c10 = clamp(ivec2(base) + ivec2(1, 0), iMin, iMax);
  ivec2 c01 = clamp(ivec2(base) + ivec2(0, 1), iMin, iMax);
  ivec2 c11 = clamp(ivec2(base) + ivec2(1, 1), iMin, iMax);

  vec4 center00 = texelFetch(imgSrc, ivec3(c00, 0), 0);
  vec4 center10 = texelFetch(imgSrc, ivec3(c10, 0), 0);
  vec4 center01 = texelFetch(imgSrc, ivec3(c01, 0), 0);
  vec4 center11 = texelFetch(imgSrc, ivec3(c11, 0), 0);

  vec4 bilinear =
      mix(mix(center00, center10, fracVal.x), mix(center01, center11, fracVal.x), fracVal.y);
  vec4 localMinimum = min(min(center00, center10), min(center01, center11));
  vec4 localMaximum = max(max(center00, center10), max(center01, center11));
  reconstructed = clamp(reconstructed, localMinimum, localMaximum);

  float l00 = makoLuma(center00.rgb);
  float l10 = makoLuma(center10.rgb);
  float l01 = makoLuma(center01.rgb);
  float l11 = makoLuma(center11.rgb);
  float minimumLuma = min(min(l00, l10), min(l01, l11));
  float maximumLuma = max(max(l00, l10), max(l01, l11));
  float contrast = maximumLuma - minimumLuma;
  float ringingRisk = smoothstep(0.06, 0.30, contrast);
  vec3 baseColor = mix(reconstructed.rgb, bilinear.rgb, ringingRisk * 0.22);

  vec3 localAverage = 0.25 * (center00.rgb + center10.rgb + center01.rgb + center11.rgb);
  float horizontalEdge = abs(l10 - l00) + abs(l11 - l01);
  float verticalEdge = abs(l01 - l00) + abs(l11 - l10);
  float edgeDirectionConfidence =
      abs(horizontalEdge - verticalEdge) / (horizontalEdge + verticalEdge + 0.0001);

  const float sharpeningBaseline = 3.0;
  float sharp = clamp(sharpness, 0.0, 1.0);
  float sharpeningGain = sharpeningBaseline * sharp * mix(0.18, 0.32, edgeDirectionConfidence) *
                         mix(1.0, 0.55, ringingRisk);
  vec3 sharpened = baseColor + (baseColor - localAverage) * sharpeningGain;

  vec3 envelope = vec3(sharpeningBaseline * (0.02 + contrast * 0.08));
  sharpened = clamp(sharpened, localMinimum.rgb - envelope, localMaximum.rgb + envelope);

  ocol0 = vec4(clamp(sharpened, vec3(0.0), vec3(1.0)), clamp(reconstructed.a, 0.0, 1.0));
}
)";

// SMAA 1x HIGH preset (MIT License, Copyright (C) 2013 Jorge Jimenez et al.)
// Pass 1: Luma edge detection within [srcOffset, srcOffset + srcSize).
constexpr const char* MAKO_SMAA_EDGES_FRAGMENT_SHADER = R"(
UBO_BINDING(std140, 1) uniform MakoBlock {
  ivec2 srcOffset;
  ivec2 srcSize;
  ivec2 srcTexSize;
  ivec2 dstSize;
  float sharpness;
  float pad0;
  float pad1;
  float pad2;
};

SAMPLER_BINDING(0) uniform sampler2DArray colorTex;
VARYING_LOCATION(0) in vec2 v_uv;
FRAGMENT_OUTPUT_LOCATION(0) out vec4 ocol0;

#define SMAA_THRESHOLD 0.1
#define SMAA_LOCAL_CONTRAST_ADAPTATION_FACTOR 2.0

void main() {
  ivec2 position = ivec2(gl_FragCoord.xy);
  ivec2 minCoord = srcOffset;
  ivec2 maxCoord = srcOffset + srcSize - ivec2(1);
  ivec2 base = clamp(srcOffset + position, minCoord, maxCoord);

  vec3 weights = vec3(0.2126, 0.7152, 0.0722);
  float L = dot(texelFetch(colorTex, ivec3(base, 0), 0).rgb, weights);
  float Lleft =
      dot(texelFetch(colorTex, ivec3(clamp(base + ivec2(-1, 0), minCoord, maxCoord), 0), 0).rgb,
          weights);
  float Ltop =
      dot(texelFetch(colorTex, ivec3(clamp(base + ivec2(0, -1), minCoord, maxCoord), 0), 0).rgb,
          weights);

  vec4 delta;
  delta.xy = abs(L - vec2(Lleft, Ltop));
  vec2 edges = step(vec2(SMAA_THRESHOLD), delta.xy);

  if (dot(edges, vec2(1.0)) == 0.0) {
    ocol0 = vec4(0.0);
    return;
  }

  float Lright =
      dot(texelFetch(colorTex, ivec3(clamp(base + ivec2(1, 0), minCoord, maxCoord), 0), 0).rgb,
          weights);
  float Lbottom =
      dot(texelFetch(colorTex, ivec3(clamp(base + ivec2(0, 1), minCoord, maxCoord), 0), 0).rgb,
          weights);
  delta.zw = abs(L - vec2(Lright, Lbottom));

  vec2 maxDelta = max(delta.xy, delta.zw);

  float Lleftleft =
      dot(texelFetch(colorTex, ivec3(clamp(base + ivec2(-2, 0), minCoord, maxCoord), 0), 0).rgb,
          weights);
  float Ltoptop =
      dot(texelFetch(colorTex, ivec3(clamp(base + ivec2(0, -2), minCoord, maxCoord), 0), 0).rgb,
          weights);
  delta.zw = abs(vec2(Lleft, Ltop) - vec2(Lleftleft, Ltoptop));

  maxDelta = max(maxDelta.xy, delta.zw);
  float finalDelta = max(maxDelta.x, maxDelta.y);

  edges.xy *= step(finalDelta, SMAA_LOCAL_CONTRAST_ADAPTATION_FACTOR * delta.xy);
  ocol0 = vec4(edges, 0.0, 1.0);
}
)";

// SMAA 1x HIGH preset (MIT License, Copyright (C) 2013 Jorge Jimenez et al.)
// Pass 2: Blending weight calculation using embedded AreaTex and SearchTex LUTs.
constexpr const char* MAKO_SMAA_WEIGHTS_FRAGMENT_SHADER = R"(
UBO_BINDING(std140, 1) uniform MakoBlock {
  ivec2 srcOffset;
  ivec2 srcSize;
  ivec2 srcTexSize;
  ivec2 dstSize;
  float sharpness;
  float pad0;
  float pad1;
  float pad2;
};

SAMPLER_BINDING(0) uniform sampler2DArray edgesTex;
SAMPLER_BINDING(1) uniform sampler2DArray areaTex;
SAMPLER_BINDING(2) uniform sampler2DArray searchTex;
VARYING_LOCATION(0) in vec2 v_uv;
FRAGMENT_OUTPUT_LOCATION(0) out vec4 ocol0;

#define SMAA_MAX_SEARCH_STEPS 16
#define SMAA_MAX_SEARCH_STEPS_DIAG 8
#define SMAA_CORNER_ROUNDING 25
#define SMAA_AREATEX_MAX_DISTANCE 16
#define SMAA_AREATEX_MAX_DISTANCE_DIAG 20
#define SMAA_AREATEX_PIXEL_SIZE (1.0 / vec2(160.0, 80.0))
#define SMAA_SEARCHTEX_SIZE vec2(66.0, 33.0)
#define SMAA_SEARCHTEX_PACKED_SIZE vec2(64.0, 16.0)
#define SMAA_CORNER_ROUNDING_NORM (float(SMAA_CORNER_ROUNDING) / 100.0)

void movc(bvec2 cond, inout vec2 variable, vec2 value) {
  if (cond.x) variable.x = value.x;
  if (cond.y) variable.y = value.y;
}

vec2 decodeDiagBilinearAccess(vec2 e) {
  e.r = e.r * abs(5.0 * e.r - 5.0 * 0.75);
  return roundEven(e);
}

vec4 decodeDiagBilinearAccess(vec4 e) {
  e.rb = e.rb * abs(5.0 * e.rb - 5.0 * 0.75);
  return roundEven(e);
}

vec2 searchDiag1(vec2 texcoord, vec2 direction, vec4 metrics, out vec2 e) {
  vec4 coord = vec4(texcoord, -1.0, 1.0);
  vec3 t = vec3(metrics.xy, 1.0);
  e = vec2(0.0);
  while (coord.z < float(SMAA_MAX_SEARCH_STEPS_DIAG - 1) && coord.w > 0.9) {
    coord.xyz = t * vec3(direction, 1.0) + coord.xyz;
    e = textureLod(edgesTex, vec3(coord.xy, 0.0), 0.0).rg;
    coord.w = dot(e, vec2(0.5));
  }
  return coord.zw;
}

vec2 searchDiag2(vec2 texcoord, vec2 direction, vec4 metrics, out vec2 e) {
  vec4 coord = vec4(texcoord, -1.0, 1.0);
  coord.x += 0.25 * metrics.x;
  vec3 t = vec3(metrics.xy, 1.0);
  e = vec2(0.0);
  while (coord.z < float(SMAA_MAX_SEARCH_STEPS_DIAG - 1) && coord.w > 0.9) {
    coord.xyz = t * vec3(direction, 1.0) + coord.xyz;
    e = textureLod(edgesTex, vec3(coord.xy, 0.0), 0.0).rg;
    e = decodeDiagBilinearAccess(e);
    coord.w = dot(e, vec2(0.5));
  }
  return coord.zw;
}

vec2 areaDiag(vec2 dist, vec2 e) {
  vec2 texcoord = vec2(SMAA_AREATEX_MAX_DISTANCE_DIAG) * e + dist;
  texcoord = SMAA_AREATEX_PIXEL_SIZE * texcoord + 0.5 * SMAA_AREATEX_PIXEL_SIZE;
  texcoord.x += 0.5;
  return textureLod(areaTex, vec3(texcoord, 0.0), 0.0).rg;
}

vec2 calculateDiagWeights(vec2 texcoord, vec2 e, vec4 metrics) {
  vec2 weights = vec2(0.0);
  vec4 d;
  vec2 end;
  if (e.r > 0.0) {
    d.xz = searchDiag1(texcoord, vec2(-1.0, 1.0), metrics, end);
    d.x += float(end.y > 0.9);
  } else {
    d.xz = vec2(0.0);
  }
  d.yw = searchDiag1(texcoord, vec2(1.0, -1.0), metrics, end);

  if (d.x + d.y > 2.0) {
    vec4 coords = vec4(-d.x + 0.25, d.x, d.y, -d.y - 0.25) * metrics.xyxy + texcoord.xyxy;
    vec4 c;
    c.xy = textureLodOffset(edgesTex, vec3(coords.xy, 0.0), 0.0, ivec2(-1, 0)).rg;
    c.zw = textureLodOffset(edgesTex, vec3(coords.zw, 0.0), 0.0, ivec2(1, 0)).rg;
    c.yxwz = decodeDiagBilinearAccess(c.xyzw);
    vec2 cc = vec2(2.0) * c.xz + c.yw;
    movc(bvec2(step(0.9, d.zw)), cc, vec2(0.0));
    weights += areaDiag(d.xy, cc);
  }

  d.xz = searchDiag2(texcoord, vec2(-1.0, -1.0), metrics, end);
  if (textureLodOffset(edgesTex, vec3(texcoord, 0.0), 0.0, ivec2(1, 0)).r > 0.0) {
    d.yw = searchDiag2(texcoord, vec2(1.0, 1.0), metrics, end);
    d.y += float(end.y > 0.9);
  } else {
    d.yw = vec2(0.0);
  }

  if (d.x + d.y > 2.0) {
    vec4 coords = vec4(-d.x, -d.x, d.y, d.y) * metrics.xyxy + texcoord.xyxy;
    vec4 c;
    c.x = textureLodOffset(edgesTex, vec3(coords.xy, 0.0), 0.0, ivec2(-1, 0)).g;
    c.y = textureLodOffset(edgesTex, vec3(coords.xy, 0.0), 0.0, ivec2(0, -1)).r;
    c.zw = textureLodOffset(edgesTex, vec3(coords.zw, 0.0), 0.0, ivec2(1, 0)).gr;
    vec2 cc = vec2(2.0) * c.xz + c.yw;
    movc(bvec2(step(0.9, d.zw)), cc, vec2(0.0));
    weights += areaDiag(d.xy, cc).gr;
  }
  return weights;
}

float searchLength(vec2 e, float offset) {
  vec2 scale = SMAA_SEARCHTEX_SIZE * vec2(0.5, -1.0);
  vec2 bias = SMAA_SEARCHTEX_SIZE * vec2(offset, 1.0);
  scale += vec2(-1.0, 1.0);
  bias += vec2(0.5, -0.5);
  scale *= 1.0 / SMAA_SEARCHTEX_PACKED_SIZE;
  bias *= 1.0 / SMAA_SEARCHTEX_PACKED_SIZE;
  return textureLod(searchTex, vec3(scale * e + bias, 0.0), 0.0).r;
}

float searchXLeft(vec2 texcoord, float end, vec4 metrics) {
  vec2 e = vec2(0.0, 1.0);
  while (texcoord.x > end && e.g > 0.8281 && e.r == 0.0) {
    e = textureLod(edgesTex, vec3(texcoord, 0.0), 0.0).rg;
    texcoord = -vec2(2.0, 0.0) * metrics.xy + texcoord;
  }
  float offset = -(255.0 / 127.0) * searchLength(e, 0.0) + 3.25;
  return metrics.x * offset + texcoord.x;
}

float searchXRight(vec2 texcoord, float end, vec4 metrics) {
  vec2 e = vec2(0.0, 1.0);
  while (texcoord.x < end && e.g > 0.8281 && e.r == 0.0) {
    e = textureLod(edgesTex, vec3(texcoord, 0.0), 0.0).rg;
    texcoord = vec2(2.0, 0.0) * metrics.xy + texcoord;
  }
  float offset = -(255.0 / 127.0) * searchLength(e, 0.5) + 3.25;
  return -metrics.x * offset + texcoord.x;
}

float searchYUp(vec2 texcoord, float end, vec4 metrics) {
  vec2 e = vec2(1.0, 0.0);
  while (texcoord.y > end && e.r > 0.8281 && e.g == 0.0) {
    e = textureLod(edgesTex, vec3(texcoord, 0.0), 0.0).rg;
    texcoord = -vec2(0.0, 2.0) * metrics.xy + texcoord;
  }
  float offset = -(255.0 / 127.0) * searchLength(e.gr, 0.0) + 3.25;
  return metrics.y * offset + texcoord.y;
}

float searchYDown(vec2 texcoord, float end, vec4 metrics) {
  vec2 e = vec2(1.0, 0.0);
  while (texcoord.y < end && e.r > 0.8281 && e.g == 0.0) {
    e = textureLod(edgesTex, vec3(texcoord, 0.0), 0.0).rg;
    texcoord = vec2(0.0, 2.0) * metrics.xy + texcoord;
  }
  float offset = -(255.0 / 127.0) * searchLength(e.gr, 0.5) + 3.25;
  return -metrics.y * offset + texcoord.y;
}

vec2 area(vec2 dist, float e1, float e2) {
  vec2 texcoord = vec2(SMAA_AREATEX_MAX_DISTANCE) * roundEven(4.0 * vec2(e1, e2)) + dist;
  texcoord = SMAA_AREATEX_PIXEL_SIZE * texcoord + 0.5 * SMAA_AREATEX_PIXEL_SIZE;
  return textureLod(areaTex, vec3(texcoord, 0.0), 0.0).rg;
}

void detectHorizontalCornerPattern(inout vec2 weights, vec4 texcoord, vec2 d) {
  vec2 leftRight = step(d.xy, d.yx);
  vec2 rounding = (1.0 - SMAA_CORNER_ROUNDING_NORM) * leftRight;
  rounding /= leftRight.x + leftRight.y;
  vec2 factor = vec2(1.0);
  factor.x -= rounding.x * textureLodOffset(edgesTex, vec3(texcoord.xy, 0.0), 0.0, ivec2(0, 1)).r;
  factor.x -= rounding.y * textureLodOffset(edgesTex, vec3(texcoord.zw, 0.0), 0.0, ivec2(1, 1)).r;
  factor.y -= rounding.x * textureLodOffset(edgesTex, vec3(texcoord.xy, 0.0), 0.0, ivec2(0, -2)).r;
  factor.y -= rounding.y * textureLodOffset(edgesTex, vec3(texcoord.zw, 0.0), 0.0, ivec2(1, -2)).r;
  weights *= clamp(factor, 0.0, 1.0);
}

void detectVerticalCornerPattern(inout vec2 weights, vec4 texcoord, vec2 d) {
  vec2 leftRight = step(d.xy, d.yx);
  vec2 rounding = (1.0 - SMAA_CORNER_ROUNDING_NORM) * leftRight;
  rounding /= leftRight.x + leftRight.y;
  vec2 factor = vec2(1.0);
  factor.x -= rounding.x * textureLodOffset(edgesTex, vec3(texcoord.xy, 0.0), 0.0, ivec2(1, 0)).g;
  factor.x -= rounding.y * textureLodOffset(edgesTex, vec3(texcoord.zw, 0.0), 0.0, ivec2(1, 1)).g;
  factor.y -= rounding.x * textureLodOffset(edgesTex, vec3(texcoord.xy, 0.0), 0.0, ivec2(-2, 0)).g;
  factor.y -= rounding.y * textureLodOffset(edgesTex, vec3(texcoord.zw, 0.0), 0.0, ivec2(-2, 1)).g;
  weights *= clamp(factor, 0.0, 1.0);
}

void main() {
  ivec2 position = ivec2(gl_FragCoord.xy);
  ivec2 size = max(dstSize, ivec2(1));
  vec4 metrics = vec4(vec2(1.0) / vec2(size), vec2(size));

  vec2 e = texelFetch(edgesTex, ivec3(clamp(position, ivec2(0), size - ivec2(1)), 0), 0).rg;
  if (e.r == 0.0 && e.g == 0.0) {
    ocol0 = vec4(0.0);
    return;
  }

  vec2 texcoord = (vec2(position) + vec2(0.5)) * metrics.xy;
  vec2 pixcoord = texcoord * metrics.zw;
  vec4 offset[3];
  offset[0] = metrics.xyxy * vec4(-0.25, -0.125, 1.25, -0.125) + texcoord.xyxy;
  offset[1] = metrics.xyxy * vec4(-0.125, -0.25, -0.125, 1.25) + texcoord.xyxy;
  offset[2] = metrics.xxyy * (vec4(-2.0, 2.0, -2.0, 2.0) * float(SMAA_MAX_SEARCH_STEPS)) +
              vec4(offset[0].xz, offset[1].yw);

  vec4 weights = vec4(0.0);
  if (e.g > 0.0) {
    weights.rg = calculateDiagWeights(texcoord, e, metrics);
    if (weights.r == -weights.g) {
      vec2 d;
      vec3 coords;
      coords.x = searchXLeft(offset[0].xy, offset[2].x, metrics);
      coords.y = offset[1].y;
      d.x = coords.x;
      float e1 = textureLod(edgesTex, vec3(coords.xy, 0.0), 0.0).r;
      coords.z = searchXRight(offset[0].zw, offset[2].y, metrics);
      d.y = coords.z;
      d = abs(roundEven(metrics.zz * d - pixcoord.xx));
      vec2 sqrtD = sqrt(d);
      float e2 = textureLodOffset(edgesTex, vec3(coords.zy, 0.0), 0.0, ivec2(1, 0)).r;
      weights.rg = area(sqrtD, e1, e2);
      coords.y = texcoord.y;
      detectHorizontalCornerPattern(weights.rg, coords.xyzy, d);
    } else {
      e.r = 0.0;
    }
  }

  if (e.r > 0.0) {
    vec2 d;
    vec3 coords;
    coords.y = searchYUp(offset[1].xy, offset[2].z, metrics);
    coords.x = offset[0].x;
    d.x = coords.y;
    float e1 = textureLod(edgesTex, vec3(coords.xy, 0.0), 0.0).g;
    coords.z = searchYDown(offset[1].zw, offset[2].w, metrics);
    d.y = coords.z;
    d = abs(roundEven(metrics.ww * d - pixcoord.yy));
    vec2 sqrtD = sqrt(d);
    float e2 = textureLodOffset(edgesTex, vec3(coords.xz, 0.0), 0.0, ivec2(0, 1)).g;
    weights.ba = area(sqrtD, e1, e2);
    coords.x = texcoord.x;
    detectVerticalCornerPattern(weights.ba, coords.xyxz, d);
  }

  ocol0 = weights;
}
)";

// SMAA 1x HIGH preset (MIT License, Copyright (C) 2013 Jorge Jimenez et al.)
// Pass 3: Neighborhood blending (samples colorTex inside [srcOffset, srcOffset + srcSize)).
constexpr const char* MAKO_SMAA_BLEND_FRAGMENT_SHADER = R"(
UBO_BINDING(std140, 1) uniform MakoBlock {
  ivec2 srcOffset;
  ivec2 srcSize;
  ivec2 srcTexSize;
  ivec2 dstSize;
  float sharpness;
  float pad0;
  float pad1;
  float pad2;
};

SAMPLER_BINDING(0) uniform sampler2DArray colorTex;
SAMPLER_BINDING(1) uniform sampler2DArray blendTex;
VARYING_LOCATION(0) in vec2 v_uv;
FRAGMENT_OUTPUT_LOCATION(0) out vec4 ocol0;

void movc(bvec2 cond, inout vec2 variable, vec2 value) {
  if (cond.x) variable.x = value.x;
  if (cond.y) variable.y = value.y;
}

void movc(bvec4 cond, inout vec4 variable, vec4 value) {
  movc(cond.xy, variable.xy, value.xy);
  movc(cond.zw, variable.zw, value.zw);
}

void main() {
  ivec2 position = ivec2(gl_FragCoord.xy);
  ivec2 size = max(srcSize, ivec2(1));
  vec2 sizeF = vec2(size);
  vec2 rcpSize = vec2(1.0) / sizeF;
  vec2 texcoord = (vec2(position) + vec2(0.5)) * rcpSize;
  vec4 offset = rcpSize.xyxy * vec4(1.0, 0.0, 0.0, 1.0) + texcoord.xyxy;

  vec4 a;
  a.x = textureLod(blendTex, vec3(offset.xy, 0.0), 0.0).a;
  a.y = textureLod(blendTex, vec3(offset.zw, 0.0), 0.0).g;
  a.wz = textureLod(blendTex, vec3(texcoord, 0.0), 0.0).xz;

  vec4 color;
  if (dot(a, vec4(1.0)) < 1e-5) {
    ivec2 coord = clamp(srcOffset + position, srcOffset, srcOffset + size - ivec2(1));
    color = texelFetch(colorTex, ivec3(coord, 0), 0);
  } else {
    bool h = max(a.x, a.z) > max(a.y, a.w);
    vec4 blendingOffset = vec4(0.0, a.y, 0.0, a.w);
    vec2 blendingWeight = a.yw;
    movc(bvec4(h), blendingOffset, vec4(a.x, 0.0, a.z, 0.0));
    movc(bvec2(h), blendingWeight, a.xz);
    blendingWeight /= dot(blendingWeight, vec2(1.0));
    vec4 blendingCoord = blendingOffset * vec4(rcpSize, -rcpSize) + texcoord.xyxy;

    vec2 colorTexSizeF = max(vec2(srcTexSize), vec2(1.0));
    vec2 srcMinF = vec2(srcOffset);
    vec2 colorUvMin = (srcMinF + vec2(0.5)) / colorTexSizeF;
    vec2 colorUvMax = (srcMinF + sizeF - vec2(0.5)) / colorTexSizeF;
    vec2 uv0 = clamp((srcMinF + blendingCoord.xy * sizeF) / colorTexSizeF, colorUvMin, colorUvMax);
    vec2 uv1 = clamp((srcMinF + blendingCoord.zw * sizeF) / colorTexSizeF, colorUvMin, colorUvMax);

    color = blendingWeight.x * textureLod(colorTex, vec3(uv0, 0.0), 0.0);
    color += blendingWeight.y * textureLod(colorTex, vec3(uv1, 0.0), 0.0);
  }
  ocol0 = color;
}
)";

std::unique_ptr<AbstractPipeline> MakeRGBA8Pipeline(const AbstractShader* vs,
                                                    const AbstractShader* ps)
{
  if (!vs || !ps)
    return nullptr;
  AbstractPipelineConfig cfg = {};
  cfg.vertex_shader = vs;
  cfg.pixel_shader = ps;
  cfg.rasterization_state = RenderState::GetNoCullRasterizationState(PrimitiveType::Triangles);
  cfg.depth_state = RenderState::GetNoDepthTestingDepthState();
  cfg.blending_state = RenderState::GetNoBlendingBlendState();
  cfg.framebuffer_state = RenderState::GetColorFramebufferState(AbstractTextureFormat::RGBA8);
  cfg.usage = AbstractPipelineUsage::Utility;
  return g_gfx->CreatePipeline(cfg);
}

bool CreateRenderTarget(u32 width, u32 height, std::unique_ptr<AbstractTexture>& tex,
                        std::unique_ptr<AbstractFramebuffer>& fb, const char* name)
{
  fb.reset();
  tex.reset();
  const TextureConfig cfg(width, height, 1, 1, 1, AbstractTextureFormat::RGBA8,
                          AbstractTextureFlag_RenderTarget, AbstractTextureType::Texture_2DArray);
  tex = g_gfx->CreateTexture(cfg, name);
  if (!tex)
    return false;
  fb = g_gfx->CreateFramebuffer(tex.get(), nullptr);
  if (!fb)
  {
    tex.reset();
    return false;
  }
  return true;
}
}  // namespace

MakoPostProcessor::~MakoPostProcessor() = default;

bool MakoPostProcessor::EnsureVertexShader()
{
  if (m_vertex_shader)
    return true;
  if (m_vertex_attempted)
    return false;
  m_vertex_attempted = true;
  m_vertex_shader = g_gfx->CreateShaderFromSource(ShaderStage::Vertex, MAKO_VERTEX_SHADER, nullptr,
                                                  "MAKO fullscreen vertex shader");
  if (!m_vertex_shader)
    ERROR_LOG_FMT(VIDEO, "MAKO: failed to compile fullscreen vertex shader");
  return m_vertex_shader != nullptr;
}

bool MakoPostProcessor::EnsureSmaaResources()
{
  if (m_smaa_edges_pipeline && m_smaa_weights_pipeline && m_smaa_blend_pipeline &&
      m_smaa_area_tex && m_smaa_search_tex)
  {
    return true;
  }
  if (m_smaa_attempted)
    return false;
  m_smaa_attempted = true;

  if (!EnsureVertexShader())
    return false;

  m_smaa_edges_ps = g_gfx->CreateShaderFromSource(
      ShaderStage::Pixel, MAKO_SMAA_EDGES_FRAGMENT_SHADER, nullptr, "MAKO SMAA edges");
  m_smaa_weights_ps = g_gfx->CreateShaderFromSource(
      ShaderStage::Pixel, MAKO_SMAA_WEIGHTS_FRAGMENT_SHADER, nullptr, "MAKO SMAA weights");
  m_smaa_blend_ps = g_gfx->CreateShaderFromSource(
      ShaderStage::Pixel, MAKO_SMAA_BLEND_FRAGMENT_SHADER, nullptr, "MAKO SMAA blend");
  m_smaa_edges_pipeline = MakeRGBA8Pipeline(m_vertex_shader.get(), m_smaa_edges_ps.get());
  m_smaa_weights_pipeline = MakeRGBA8Pipeline(m_vertex_shader.get(), m_smaa_weights_ps.get());
  m_smaa_blend_pipeline = MakeRGBA8Pipeline(m_vertex_shader.get(), m_smaa_blend_ps.get());

  if (!m_smaa_edges_pipeline || !m_smaa_weights_pipeline || !m_smaa_blend_pipeline)
  {
    ERROR_LOG_FMT(VIDEO, "MAKO: failed to compile SMAA 1x shaders/pipelines");
    return false;
  }

  // Expand R8G8 area LUT and R8 search LUT into RGBA8 textures for universal AbstractGfx support.
  {
    constexpr u32 w = mako::layer::embedded::smaaAreaTableWidth;
    constexpr u32 h = mako::layer::embedded::smaaAreaTableHeight;
    std::vector<u8> rgba(static_cast<size_t>(w) * h * 4u);
    for (size_t i = 0; i < static_cast<size_t>(w) * h; ++i)
    {
      rgba[i * 4u + 0u] = mako::layer::embedded::smaaAreaTable[i * 2u + 0u];
      rgba[i * 4u + 1u] = mako::layer::embedded::smaaAreaTable[i * 2u + 1u];
      rgba[i * 4u + 2u] = 0u;
      rgba[i * 4u + 3u] = 255u;
    }
    const TextureConfig cfg(w, h, 1, 1, 1, AbstractTextureFormat::RGBA8, 0,
                            AbstractTextureType::Texture_2DArray);
    m_smaa_area_tex = g_gfx->CreateTexture(cfg, "MAKO SMAA area LUT");
    if (!m_smaa_area_tex)
      return false;
    m_smaa_area_tex->Load(0, w, h, w, rgba.data(), rgba.size(), 0);
  }
  {
    constexpr u32 w = mako::layer::embedded::smaaSearchTableWidth;
    constexpr u32 h = mako::layer::embedded::smaaSearchTableHeight;
    std::vector<u8> rgba(static_cast<size_t>(w) * h * 4u);
    for (size_t i = 0; i < static_cast<size_t>(w) * h; ++i)
    {
      rgba[i * 4u + 0u] = mako::layer::embedded::smaaSearchTable[i];
      rgba[i * 4u + 1u] = 0u;
      rgba[i * 4u + 2u] = 0u;
      rgba[i * 4u + 3u] = 255u;
    }
    const TextureConfig cfg(w, h, 1, 1, 1, AbstractTextureFormat::RGBA8, 0,
                            AbstractTextureType::Texture_2DArray);
    m_smaa_search_tex = g_gfx->CreateTexture(cfg, "MAKO SMAA search LUT");
    if (!m_smaa_search_tex)
      return false;
    m_smaa_search_tex->Load(0, w, h, w, rgba.data(), rgba.size(), 0);
  }

  return true;
}

bool MakoPostProcessor::EnsureScalerResources()
{
  if (m_scaler_pipeline)
    return true;
  if (m_scaler_attempted)
    return false;
  m_scaler_attempted = true;

  if (!EnsureVertexShader())
    return false;

  m_scaler_ps = g_gfx->CreateShaderFromSource(ShaderStage::Pixel, MAKO_SCALER_FRAGMENT_SHADER,
                                              nullptr, "MAKO spatial scaler");
  m_scaler_pipeline = MakeRGBA8Pipeline(m_vertex_shader.get(), m_scaler_ps.get());
  if (!m_scaler_pipeline)
  {
    ERROR_LOG_FMT(VIDEO, "MAKO: failed to compile spatial scaler shader/pipeline");
    return false;
  }
  return true;
}

bool MakoPostProcessor::EnsureSmaaTargets(u32 width, u32 height)
{
  if (m_smaa_edges_fb && m_smaa_weights_fb && m_smaa_output_fb && m_smaa_width == width &&
      m_smaa_height == height)
  {
    return true;
  }
  if (!CreateRenderTarget(width, height, m_smaa_edges_tex, m_smaa_edges_fb, "MAKO SMAA edges") ||
      !CreateRenderTarget(width, height, m_smaa_weights_tex, m_smaa_weights_fb,
                          "MAKO SMAA weights") ||
      !CreateRenderTarget(width, height, m_smaa_output_tex, m_smaa_output_fb, "MAKO SMAA output"))
  {
    m_smaa_width = 0;
    m_smaa_height = 0;
    return false;
  }
  m_smaa_width = width;
  m_smaa_height = height;
  return true;
}

bool MakoPostProcessor::EnsureScaleTarget(u32 width, u32 height)
{
  if (m_scale_output_fb && m_scale_width == width && m_scale_height == height)
    return true;
  if (!CreateRenderTarget(width, height, m_scale_output_tex, m_scale_output_fb,
                          "MAKO scale output"))
  {
    m_scale_width = 0;
    m_scale_height = 0;
    return false;
  }
  m_scale_width = width;
  m_scale_height = height;
  return true;
}

void MakoPostProcessor::ReleaseTargets()
{
  m_smaa_edges_fb.reset();
  m_smaa_edges_tex.reset();
  m_smaa_weights_fb.reset();
  m_smaa_weights_tex.reset();
  m_smaa_output_fb.reset();
  m_smaa_output_tex.reset();
  m_smaa_width = 0;
  m_smaa_height = 0;

  m_scale_output_fb.reset();
  m_scale_output_tex.reset();
  m_scale_width = 0;
  m_scale_height = 0;
}

MakoPostProcessor::Output MakoPostProcessor::Process(const AbstractTexture* source_texture,
                                                     const MathUtil::Rectangle<int>& source_rc,
                                                     const MathUtil::Rectangle<int>& target_rc,
                                                     bool smaa_enabled, bool scaler_enabled,
                                                     u32 scaler_sharpness)
{
  Output result{source_texture, source_rc};
  if (!source_texture || g_backend_info.api_type != APIType::Vulkan ||
      source_rc.GetWidth() <= 0 || source_rc.GetHeight() <= 0 || target_rc.GetWidth() <= 0 ||
      target_rc.GetHeight() <= 0)
  {
    return result;
  }

  if (!smaa_enabled && !scaler_enabled)
  {
    if (m_smaa_output_tex || m_scale_output_tex)
      ReleaseTargets();
    return result;
  }

  const u32 src_w = static_cast<u32>(source_rc.GetWidth());
  const u32 src_h = static_cast<u32>(source_rc.GetHeight());
  const u32 dst_w = static_cast<u32>(target_rc.GetWidth());
  const u32 dst_h = static_cast<u32>(target_rc.GetHeight());
  const bool run_scaler = scaler_enabled && (src_w < dst_w || src_h < dst_h);

  if (!smaa_enabled && !run_scaler)
    return result;

  AbstractFramebuffer* const previous_fb = g_gfx->GetCurrentFramebuffer();
  const SamplerState linear_sampler = RenderState::GetLinearSamplerState();

  const AbstractTexture* current_tex = source_texture;
  MathUtil::Rectangle<int> current_rc = source_rc;
  bool switched_fb = false;

  if (smaa_enabled && EnsureSmaaResources() && EnsureSmaaTargets(src_w, src_h))
  {
    const MathUtil::Rectangle<int> smaa_rect(0, 0, static_cast<int>(src_w),
                                             static_cast<int>(src_h));
    MakoUniforms u{};
    u.src_offset_x = current_rc.left;
    u.src_offset_y = current_rc.top;
    u.src_size_x = static_cast<s32>(src_w);
    u.src_size_y = static_cast<s32>(src_h);
    u.src_tex_size_x = static_cast<s32>(current_tex->GetWidth());
    u.src_tex_size_y = static_cast<s32>(current_tex->GetHeight());
    u.dst_size_x = static_cast<s32>(src_w);
    u.dst_size_y = static_cast<s32>(src_h);

    // Pass 1: Edge detection.
    g_gfx->SetTexture(0, current_tex);
    g_gfx->SetSamplerState(0, linear_sampler);
    g_vertex_manager->UploadUtilityUniforms(&u, sizeof(u));
    g_gfx->SetAndDiscardFramebuffer(m_smaa_edges_fb.get());
    switched_fb = true;
    g_gfx->SetViewportAndScissor(smaa_rect);
    g_gfx->SetPipeline(m_smaa_edges_pipeline.get());
    g_gfx->Draw(0, 3);
    m_smaa_edges_tex->FinishedRendering();

    // Pass 2: Blending weights.
    g_gfx->SetTexture(0, m_smaa_edges_tex.get());
    g_gfx->SetTexture(1, m_smaa_area_tex.get());
    g_gfx->SetTexture(2, m_smaa_search_tex.get());
    g_gfx->SetSamplerState(0, linear_sampler);
    g_gfx->SetSamplerState(1, linear_sampler);
    g_gfx->SetSamplerState(2, linear_sampler);
    g_vertex_manager->UploadUtilityUniforms(&u, sizeof(u));
    g_gfx->SetAndDiscardFramebuffer(m_smaa_weights_fb.get());
    g_gfx->SetViewportAndScissor(smaa_rect);
    g_gfx->SetPipeline(m_smaa_weights_pipeline.get());
    g_gfx->Draw(0, 3);
    m_smaa_weights_tex->FinishedRendering();

    // Pass 3: Neighborhood blending.
    g_gfx->SetTexture(0, current_tex);
    g_gfx->SetTexture(1, m_smaa_weights_tex.get());
    g_gfx->SetSamplerState(0, linear_sampler);
    g_gfx->SetSamplerState(1, linear_sampler);
    g_vertex_manager->UploadUtilityUniforms(&u, sizeof(u));
    g_gfx->SetAndDiscardFramebuffer(m_smaa_output_fb.get());
    g_gfx->SetViewportAndScissor(smaa_rect);
    g_gfx->SetPipeline(m_smaa_blend_pipeline.get());
    g_gfx->Draw(0, 3);
    m_smaa_output_tex->FinishedRendering();

    current_tex = m_smaa_output_tex.get();
    current_rc = smaa_rect;
  }

  if (run_scaler && EnsureScalerResources() && EnsureScaleTarget(dst_w, dst_h))
  {
    const MathUtil::Rectangle<int> dst_rect(0, 0, static_cast<int>(dst_w),
                                            static_cast<int>(dst_h));
    MakoUniforms u{};
    u.src_offset_x = current_rc.left;
    u.src_offset_y = current_rc.top;
    u.src_size_x = current_rc.GetWidth();
    u.src_size_y = current_rc.GetHeight();
    u.src_tex_size_x = static_cast<s32>(current_tex->GetWidth());
    u.src_tex_size_y = static_cast<s32>(current_tex->GetHeight());
    u.dst_size_x = static_cast<s32>(dst_w);
    u.dst_size_y = static_cast<s32>(dst_h);
    u.sharpness = static_cast<float>(std::min(scaler_sharpness, 100u)) * 0.01f;

    g_gfx->SetTexture(0, current_tex);
    g_gfx->SetSamplerState(0, linear_sampler);
    g_vertex_manager->UploadUtilityUniforms(&u, sizeof(u));
    g_gfx->SetAndDiscardFramebuffer(m_scale_output_fb.get());
    switched_fb = true;
    g_gfx->SetViewportAndScissor(dst_rect);
    g_gfx->SetPipeline(m_scaler_pipeline.get());
    g_gfx->Draw(0, 3);
    m_scale_output_tex->FinishedRendering();

    current_tex = m_scale_output_tex.get();
    current_rc = dst_rect;
  }

  if (switched_fb && previous_fb)
    g_gfx->SetFramebuffer(previous_fb);

  result.texture = current_tex;
  result.source_rc = current_rc;
  return result;
}
}  // namespace VideoCommon
