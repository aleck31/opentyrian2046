#include "map_edges.h"

#include "hd_assets.h"
#include "varz.h"

#include <stdlib.h>
#include <string.h>

enum { LAYERS = 3, REFERENCES = 128, MIRROR = 256 };

typedef struct
{
	unsigned int left, right, columns, rows;
	const Uint16 *left_cells, *right_cells, *top_cells;
} EdgeLayer;

typedef struct
{
	Uint8 layer, col;
	Uint16 row, cell;
} EdgeOverride;

static Uint8 *file_data;
static size_t file_size;
static bool file_read;
static Uint16 *level_cells;
static EdgeLayer layers[LAYERS];
static EdgeOverride *overrides;
static unsigned int override_count;
static JE_byte *references[LAYERS][REFERENCES];
static bool defined[LAYERS][REFERENCES];

static const unsigned int MAP_COLUMNS[LAYERS] = { 14, 14, 15 }, MAP_ROWS[LAYERS] = { 300, 600, 600 };

static Uint16 u16(const Uint8 *p) { return p[0] | (Uint16)p[1] << 8; }
static Uint32 u32(const Uint8 *p) { return p[0] | (Uint32)p[1] << 8 | (Uint32)p[2] << 16 | (Uint32)p[3] << 24; }

static void read_file(void)
{
	file_read = true;
	FILE *file = hd_companion_open("mapedges.bin");
	if (!file)
	{
		SDL_Log("Map edges: mapedges.bin not found; the wide camera shows only authored map cells");
		return;
	}
	long length = -1;
	if (!fseek(file, 0, SEEK_END))
		length = ftell(file);
	if (length >= 12 && length <= 16 * 1024 * 1024 && !fseek(file, 0, SEEK_SET) && (file_data = malloc(length)) &&
	    fread(file_data, 1, length, file) == (size_t)length && !memcmp(file_data, "OTEDGES2", 8) &&
	    (size_t)length >= 12 + 12 * (size_t)u32(file_data + 8))
		file_size = length;
	else
	{
		free(file_data);
		file_data = NULL;
		SDL_Log("Map edges: mapedges.bin is invalid; the wide camera shows only authored map cells");
	}
	fclose(file);
}

void map_edges_begin_level(void)
{
	memset(defined, 0, sizeof(defined));
	free(level_cells);
	level_cells = NULL;
	free(overrides);
	overrides = NULL;
	override_count = 0;
	memset(layers, 0, sizeof(layers));
}

void map_edges_reference(unsigned int layer, unsigned int reference, JE_byte *tile)
{
	references[layer][reference] = tile;
	defined[layer][reference] = true;
}

static bool parse_level(const Uint8 *p, size_t length)
{
	const Uint8 *end = p + length;
	size_t cells = 0;
	const Uint8 *cursor = p;
	for (unsigned int i = 0; i < LAYERS; ++i)
	{
		if (end - cursor < 6)
			return false;
		const unsigned int left = cursor[0], right = cursor[1], columns = u16(cursor + 2), rows = u16(cursor + 4);
		if (!left || !right || columns != MAP_COLUMNS[i] || rows != MAP_ROWS[i])
			return false;
		const size_t count = (size_t)(left + right) * rows + 2 * (size_t)(left + columns + right);
		cursor += 6;
		if ((size_t)(end - cursor) < 2 * count)
			return false;
		cursor += 2 * count;
		cells += count;
	}
	if (end - cursor < 2)
		return false;
	const unsigned int count = u16(cursor);
	cursor += 2;
	if ((size_t)(end - cursor) != 6 * (size_t)count)
		return false;

	level_cells = malloc(cells * sizeof(*level_cells));
	overrides = count ? malloc(count * sizeof(*overrides)) : NULL;
	if (!level_cells || (count && !overrides))
		abort();
	Uint16 *out = level_cells;
	cursor = p;
	for (unsigned int i = 0; i < LAYERS; ++i)
	{
		EdgeLayer *layer = &layers[i];
		*layer = (EdgeLayer){ cursor[0], cursor[1], u16(cursor + 2), u16(cursor + 4), NULL, NULL, NULL };
		cursor += 6;
		const size_t n = (size_t)(layer->left + layer->right) * layer->rows + 2 * (size_t)(layer->left + layer->columns + layer->right);
		for (size_t k = 0; k < n; ++k, cursor += 2)
		{
			out[k] = u16(cursor);
			if (out[k] >= 2 * MIRROR)
				return false;
		}
		layer->left_cells = out;
		layer->right_cells = out + (size_t)layer->left * layer->rows;
		layer->top_cells = layer->right_cells + (size_t)layer->right * layer->rows;
		out += n;
	}
	cursor += 2;
	for (unsigned int i = 0; i < count; ++i, cursor += 6)
	{
		overrides[i] = (EdgeOverride){ cursor[0], cursor[1], u16(cursor + 2), u16(cursor + 4) };
		if (overrides[i].layer >= LAYERS || overrides[i].col >= MAP_COLUMNS[overrides[i].layer] ||
		    overrides[i].row >= MAP_ROWS[overrides[i].layer] || overrides[i].cell >= 2 * MIRROR)
			return false;
	}
	override_count = count;
	return true;
}

void map_edges_load(unsigned int episode, unsigned int level)
{
	if (!file_read)
		read_file();
	if (!file_data)
		return;
	const Uint32 count = u32(file_data + 8);
	for (Uint32 i = 0; i < count; ++i)
	{
		const Uint8 *entry = file_data + 12 + 12 * i;
		if (entry[0] != episode || entry[1] != level)
			continue;
		const Uint32 offset = u32(entry + 4), length = u32(entry + 8);
		if (offset > file_size || length > file_size - offset || !parse_level(file_data + offset, length))
		{
			map_edges_begin_level();
			SDL_Log("Map edges: episode %u level %u record is invalid", episode, level);
		}
		return;
	}
	SDL_Log("Map edges: no record for episode %u level %u", episode, level);
}

static JE_byte *resolve(unsigned int layer, unsigned int cell, bool *mirror)
{
	*mirror = cell & MIRROR;
	cell &= MIRROR - 1;
	// References without a table entry would point at unrelated memory, so they draw nothing.
	return cell < REFERENCES && defined[layer][cell] ? references[layer][cell] : NULL;
}

JE_byte *map_edges_cell(unsigned int layer, int row, int col, JE_byte *const *map, int columns, int rows, bool *mirror)
{
	*mirror = false;
	const EdgeLayer *edge = &layers[layer];
	if (row >= 0 && row < rows && col >= 0 && col < columns)
	{
		for (unsigned int i = 0; i < override_count; ++i)
			if (overrides[i].layer == layer && overrides[i].row == row && overrides[i].col == col)
				return resolve(layer, overrides[i].cell, mirror);
		return map[row * columns + col];
	}
	if (!edge->rows || row < -2 || row >= (int)edge->rows || col < -(int)edge->left || col >= (int)(edge->columns + edge->right))
		return NULL;
	if (row < 0)
		return resolve(layer, edge->top_cells[(size_t)(row + 2) * (edge->left + edge->columns + edge->right) + col + edge->left], mirror);
	if (col < 0)
		return resolve(layer, edge->left_cells[(size_t)(-col - 1) * edge->rows + row], mirror);
	return resolve(layer, edge->right_cells[(size_t)(col - edge->columns) * edge->rows + row], mirror);
}

void map_edges_pad_maps(void)
{
	JE_byte **pads[LAYERS] = { &megaData1.top_pad[0][0], &megaData2.top_pad[0][0], &megaData3.top_pad[0][0] };
	JE_byte **maps[LAYERS] = { &megaData1.mainmap[0][0], &megaData2.mainmap[0][0], &megaData3.mainmap[0][0] };
	for (unsigned int i = 0; i < LAYERS; ++i)
		for (int row = -2; row < 0; ++row)
			for (unsigned int col = 0; col < MAP_COLUMNS[i]; ++col)
			{
				bool mirror = false;
				JE_byte *tile = layers[i].rows ? map_edges_cell(i, row, col, maps[i], MAP_COLUMNS[i], MAP_ROWS[i], &mirror) : maps[i][col];
				// The pointer walk cannot mirror; a mirrored top cell keeps row 0's tile.
				pads[i][(row + 2) * MAP_COLUMNS[i] + col] = mirror ? maps[i][col] : tile;
			}
}
