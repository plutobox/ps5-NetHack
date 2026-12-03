#ifndef PS5TILES_H
#define PS5TILES_H

boolean ps5_load_tiles(const char *file);
char *ps5_choose_tiles(void);
int ps5_tile_char(int tile, int background, int fallback);
int ps5_tile_size(int *text_width);
int ps5_tile_slice(int row, int col, int left, int right);

#endif
