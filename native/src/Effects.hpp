#pragma once

/**
 * @file Effects.hpp
 * @brief The world-pass colour grader.
 *
 * A single full-screen pass runs at the end of the game's player pass (the render callback fires
 * with the GL context current). It copies the frame into a texture with `glBlitFramebuffer` and
 * draws one triangle over it with a shader that applies every enabled grade in one pass.
 *
 * The pass is skipped entirely when every grade is neutral, so a user who leaves the visual
 * modules off pays nothing. If the shader or any GL entry point is missing, the pass reports
 * itself unavailable and never runs again this session.
 */

#include <pl/Render.hpp>

namespace platinum::effects {

/// True when at least one grade is enabled.
bool wanted();

/// True when the pass can run (GL resolved and the shader linked).
bool available();

/// Runs the pass for this frame when wanted. Safe to call with no GL context: it returns.
void on_frame(const pl::render::RenderContext& context);

/// Releases the GL objects. Called from `disable` while the context is still current, if possible.
void shutdown();

const char* status();

}  // namespace platinum::effects
