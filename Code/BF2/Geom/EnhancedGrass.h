// [CHOSEN, not recovered] Grass without visible polygons, rows and dark lines. Client only, renderer image.
// Switches: openbf2.gfx.enhanced.grassShape (0 or 1): other shapes and places for the tufts, EnhancedGrassShapes.h.
//           openbf2.gfx.enhanced.grassBlend (0..1): the foot of the grass gets the colour of the ground (obf2_bf2_Undergrowth.fx).
//           openbf2.gfx.enhanced.grassTufts (0 or 1): free-standing tufts in place of the wide cards, EnhancedGrassTufts.h. DX11/DX12 with shaders of tier 2020 and up. What is no wall of grass
//           (stones, ferns, single plants, planted rows) is drawn as with grassShape 1. Set it before a level is loaded: the buffers get their size there. Later on = coarser tufts.
// Off = the grass of the original game, to the last bit. Both work at once in a running game: the cells near the camera are built again.
// Not thread safe: load, clear and render of the one UndergrowthSystem.
#pragma once
#include "UndergrowthSystem.h"

namespace dice { namespace hfe { namespace geom {

// True once after a switch changed: the caller builds all cells again.
bool enhancedGrassChanged();

// grassShape or grassTufts is on for the cells that are built now.
bool enhancedGrassScatters();

// A level goes: the shapes belong to its meshes.
void enhancedGrassForget();

// Vertices (indices = false) or indices that a cell buffer needs so that the new shapes fit too. stock = what the original count gives; never less than that.
unsigned int enhancedGrassCapacity(const std::vector<UndergrowthMaterial>& materials, float cellSize, unsigned int stock, bool indices);

// UndergrowthPatchVertex::heightByte of one vertex. The original puts the height of the tuft there, and no shader of the game reads it. With grassBlend it is how far the vertex is above the foot:
// 85 for each metre, 255 = no grass (stones, rubbish, ferns: these keep their foot). above = metres.
unsigned char enhancedGrassHeightByte(const UndergrowthType& type, float above, unsigned char heightByte);

} } }
