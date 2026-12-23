// From 4D Chart (Copyright (c) 2026 Keisuke Miyako, MIT licence); addTexture and removeTexture are new.
// Renders Dear ImGui draw data with Skia (CPU raster), honoring the ImGui 1.92+ texture protocol.
#pragma once

struct ImDrawData;
class SkCanvas;

namespace pv::ui {

// Processes texture requests and draws the frame into `canvas` (device pixels).
void renderImGui(ImDrawData* data, SkCanvas* canvas);

// Loads a platform UI font into the current ImGui context (falls back to the built-in font).
void loadPlatformFont(float sizePixels);

// A picture for ImGui::Image, from opaque BGRA pixels. Remove it when no frame uses it any more.
unsigned long long addTexture(const void* bgra, int width, int height);
void removeTexture(unsigned long long id);

}  // namespace pv::ui
