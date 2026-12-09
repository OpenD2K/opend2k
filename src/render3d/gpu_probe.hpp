#pragma once
// --gpu-probe FILE (diagnostic, docs/tvos.md "GPU shader probe"): creates the graphics pipelines a spec file lists from MSL
// sources (files next to it, or the built-in ones) and logs which succeed, then the app quits. Made to find what a GPU's
// shader compiler cannot build (the A10X's crashed on the 3D model pass) without rebuilding the app per attempt.
//
// One pipeline per line, fields separated by '|' (blank lines and '#' comments skipped):
//   name | vs source | vs entry | vs samplers,uniforms,storage | fs source | fs entry | fs samplers,uniforms,storage |
//   blend 0/1 | msaa 1/2/4 | stencil 0/1 | layout model|none | colour 8|16f
// A source is a file name (relative to the spec file's folder) or @model / @terrain3 / @modelpbr (built in).

#include <SDL3/SDL.h>

#include <string>

namespace d2k::render3d {

// Runs the spec; returns the number of pipelines that failed (-1: the spec could not be read).
int runGpuProbe(SDL_GPUDevice* dev, const std::string& specPath);

// --gpu-probe-dump DIR: writes the built-in MSL sources (one .metal per entry point) to DIR - the starting point of variants.
void dumpBuiltinMsl(const std::string& dir);

}  // namespace d2k::render3d
