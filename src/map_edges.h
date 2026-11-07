#ifndef MAP_EDGES_H
#define MAP_EDGES_H

#include "opentyr.h"

// Map cells the wide camera reveals beyond each layer's authored grid, from the pack's mapedges.bin.
void map_edges_begin_level(void);
// Records a defined entry of the layer's reference-to-tile table as JE_loadMap builds it.
void map_edges_reference(unsigned int layer, unsigned int reference, JE_byte *tile);
// Loads the level's edge columns and overrides; without them the camera shows only authored cells.
void map_edges_load(unsigned int episode, unsigned int level);
// Fills the two padding rows above each map with row 0, whatever edge data is loaded.
void map_edges_pad_maps(void);
// The tile at a logical cell: overrides inside the map, edge cells outside it; NULL where nothing is drawn.
JE_byte *map_edges_cell(unsigned int layer, int row, int col, JE_byte *const *map, int columns, int rows, bool *mirror);

#endif
