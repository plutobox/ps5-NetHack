#include "pdcsdl.h"
#include "hack.h"
#include "tileset.h"
#include "ps5tiles.h"
#include <dirent.h>

#define TILE_DIR "/app0/tilesets"
#define DEFAULT_TILES "Vanilla NetHack Tiles.png"
/* Private map cells pass through curses' map cache and screen composition. */
#define TILE_CELL 0x120000
#define TILE_TEXT_COLS 512
#define TILE_INDEX_MASK 0xfff

struct tile_slice {
    int left, right;
    unsigned revision;
};

static struct tile_slice slices[ROWNO][TILE_TEXT_COLS];

extern int total_tiles_used, maxobjtile, maxothtile, Tile_delimiter;

static SDL_Surface *atlas;
static unsigned tile_w, tile_h, columns, tile_count;
static boolean attempted;

static void
key_sprites(struct TileSetImage *image, const char *name, unsigned w, unsigned h)
{
    static const struct {
        const char *name;
        struct Pixel key;
    } keys[] = {
        { "DuskHack.png", { 0, 0, 0, 255 } },
        { "NetHack Modern.png", { 0, 0, 0, 255 } },
        { "Nevanda.png", { 70, 109, 108, 255 } },
        { "Vanilla NetHack Tiles.png", { 71, 108, 108, 255 } },
    };
    unsigned cols = image->width / w;
    boolean pattern = !strcmpi(name, "Geoduck.bmp") || !strcmpi(name, "PixelHack.png");
    const struct Pixel *key = NULL;
    const struct Pixel *reference = NULL;

    if (pattern)
        reference = image->pixels + (size_t) (Tile_delimiter / cols) * h
                                     * image->width + Tile_delimiter % cols * w;
    else
        for (unsigned i = 0; i < SIZE(keys); ++i)
            if (!strcmpi(name, keys[i].name)) {
                key = &keys[i].key;
                break;
            }
    if (!key && !reference)
        return;

    /* The terrain tiles retain their own backgrounds. Key the preceding
       monsters and objects and the statues after the terrain range. */
    for (int tile = 0; tile < Tile_delimiter; ++tile) {
        if (tile > maxobjtile && tile <= maxothtile)
            continue;
        struct Pixel *origin = image->pixels + (size_t) (tile / cols) * h
                                               * image->width + tile % cols * w;
        for (unsigned y = 0; y < h; ++y)
            for (unsigned x = 0; x < w; ++x) {
                size_t offset = (size_t) y * image->width + x;
                struct Pixel *p = origin + offset;
                const struct Pixel *bg = reference ? reference + offset : key;

                if (p->r == bg->r && p->g == bg->g && p->b == bg->b)
                    p->a = 0;
            }
    }
}

boolean
ps5_load_tiles(const char *file)
{
    struct TileSetImage image;
    SDL_Surface *surface = NULL;
    char path[BUFSZ];
    const char *name;
    unsigned w, h, source_columns, source_rows, draw_height;
    uint64_t draw_width;

    attempted = TRUE;
    if (!file || !*file)
        file = DEFAULT_TILES;
    if (*file != '/') {
        if (snprintf(path, sizeof path, TILE_DIR "/%s", file) >= (int) sizeof path)
            return FALSE;
        file = path;
    }
    if (!read_tile_image(&image, file, TRUE)) {
        fprintf(stderr, "tileset: cannot decode %s\n", file);
        return FALSE;
    }

    name = strrchr(file, '/');
    w = iflags.wc_tile_width > 0 ? (unsigned) iflags.wc_tile_width : image.tile_width;
    h = !strcmpi(name + 1, "Geoduck.bmp") ? 25 : image.tile_height;
    if (iflags.wc_tile_height > 0)
        h = iflags.wc_tile_height;
    if (w && h && image.width % w == 0 && image.height % h == 0
        && (uint64_t) (image.width / w) * (image.height / h)
               >= (unsigned) total_tiles_used
        && image.width <= INT_MAX / 4 && image.height <= INT_MAX) {
        key_sprites(&image, name + 1, w, h);
        SDL_Surface *pixels = SDL_CreateRGBSurfaceWithFormatFrom(
            image.pixels, image.width, image.height, 32, image.width * 4,
            SDL_PIXELFORMAT_RGBA32);
        source_columns = image.width / w;
        source_rows = image.height / h;
        draw_height = pdc_fheight;
        draw_width = SDL_max((unsigned) pdc_fwidth,
                             ((uint64_t) w * draw_height + h / 2) / h);
        if (pixels) {
            if (draw_height && source_columns <= INT_MAX / 4 / draw_width
                && source_rows <= INT_MAX / draw_height)
                surface = SDL_CreateRGBSurfaceWithFormat(
                    0, source_columns * draw_width, source_rows * draw_height,
                    32, SDL_PIXELFORMAT_RGBA32);
            SDL_SetSurfaceBlendMode(pixels, SDL_BLENDMODE_NONE);
            if (surface && SDL_BlitScaled(pixels, NULL, surface, NULL) < 0) {
                SDL_FreeSurface(surface);
                surface = NULL;
            }
            SDL_FreeSurface(pixels);
        }
        if (!surface)
            fprintf(stderr, "tileset: cannot create atlas for %s: %s\n",
                    file, SDL_GetError());
    } else {
        fprintf(stderr, "tileset: invalid grid for %s (%ux%u image, %ux%u tiles)\n",
                file, image.width, image.height, w, h);
    }
    if (surface) {
        SDL_SetSurfaceBlendMode(surface, SDL_BLENDMODE_BLEND);
        SDL_FreeSurface(atlas);
        atlas = surface;
        tile_w = draw_width;
        tile_h = draw_height;
        columns = source_columns;
        tile_count = columns * source_rows;
        if (curscr)
            clearok(curscr, TRUE);
    }
    free_tile_image(&image);
    return surface != NULL;
}

char *
ps5_choose_tiles(void)
{
    struct tile_file {
        struct tile_file *next;
        char name[sizeof ((struct dirent *) 0)->d_name];
    } *files = NULL, *entry;
    DIR *dir = opendir(TILE_DIR);
    struct dirent *file;
    winid menu;
    menu_item *picked = NULL;
    char *choice = NULL;

    if (!dir) {
        pline("Unable to open %s.", TILE_DIR);
        return NULL;
    }
    menu = create_nhwindow(NHW_MENU);
    start_menu(menu, MENU_BEHAVE_STANDARD);
    while ((file = readdir(dir)) != NULL) {
        const char *ext = strrchr(file->d_name, '.');
        anything id = cg.zeroany;

        if (!ext || strpbrk(file->d_name, ",\r\n")
            || strlen(file->d_name) >= BUFSZ / 2
            || (strcmpi(ext, ".png") && strcmpi(ext, ".bmp")
                && strcmpi(ext, ".gif")))
            continue;
        entry = (struct tile_file *) alloc(sizeof *entry);
        Strcpy(entry->name, file->d_name);
        entry->next = files;
        files = entry;
        id.a_void = entry;
        add_menu(menu, &nul_glyphinfo, &id, 0, 0, ATR_NONE, NO_COLOR,
                 entry->name, MENU_ITEMFLAGS_NONE);
    }
    closedir(dir);
    if (files) {
        end_menu(menu, "Choose a tileset");
        if (select_menu(menu, PICK_ONE, &picked) > 0)
            choice = dupstr(((struct tile_file *) picked[0].item.a_void)->name);
    } else {
        pline("No tilesets found in %s.", TILE_DIR);
    }
    destroy_nhwindow(menu);
    free(picked);
    while ((entry = files) != NULL) {
        files = entry->next;
        free(entry);
    }
    return choice;
}

int
ps5_tile_char(int tile, int background, int fallback)
{
    if (!iflags.wc_tiled_map)
        return fallback;
    if (!attempted)
        (void) ps5_load_tiles(iflags.wc_tile_file);
    if (!atlas || tile < 0 || tile > TILE_INDEX_MASK
        || (unsigned) tile >= tile_count)
        return fallback;
    if (background == tile || background < 0 || background >= TILE_INDEX_MASK
        || (unsigned) background >= tile_count)
        background = -1;
    /* The map cache holds both indices. Only slice markers reach PDCurses. */
    return TILE_CELL + ((background + 1) << 12) + tile;
}

void __real_PDC_transform_line(int, int, int, const chtype *);

int
ps5_tile_size(int *text_width)
{
    *text_width = pdc_fwidth;
    return iflags.wc_tiled_map && atlas ? tile_w : 0;
}

int
ps5_tile_slice(int row, int col, int left, int right)
{
    struct tile_slice *slice;

    if (col >= TILE_TEXT_COLS)
        return ' ';
    slice = &slices[row][col];
    if (slice->left != left || slice->right != right) {
        slice->left = left;
        slice->right = right;
        ++slice->revision;
    }
    return TILE_CELL + ((slice->revision & 31) << 14)
           + row * TILE_TEXT_COLS + col;
}

static void
blit_tile(unsigned tile, unsigned offset, unsigned width, SDL_Rect dst)
{
    SDL_Rect src = { (tile % columns) * tile_w + offset,
                     (tile / columns) * tile_h, width, tile_h };

    SDL_BlitSurface(atlas, &src, pdc_screen, &dst);
}

static void
draw_slice(int ch, unsigned offset, unsigned width, SDL_Rect dst)
{
    if (ch >= TILE_CELL && width) {
        unsigned layers = ch - TILE_CELL;
        unsigned background = layers >> 12;

        if (background)
            blit_tile(background - 1, offset, width, dst);
        blit_tile(layers & TILE_INDEX_MASK, offset, width, dst);
    }
}

void
__wrap_PDC_transform_line(int row, int col, int count, const chtype *cells)
{
    int start = 0;

    for (int i = 0; i < count; ++i) {
        unsigned ch = cells[i] & A_CHARTEXT;
        if (ch >= TILE_CELL && ch < TILE_CELL + (32 << 14) && atlas) {
            unsigned index = (ch - TILE_CELL) & 0x3fff;
            unsigned offset = (index % TILE_TEXT_COLS) * pdc_fwidth % tile_w;
            unsigned first = SDL_min((unsigned) pdc_fwidth, tile_w - offset);
            const struct tile_slice *slice =
                &slices[index / TILE_TEXT_COLS][index % TILE_TEXT_COLS];
            const chtype blank = ' ';
            SDL_Rect dst = { pdc_xoffset + (col + i) * pdc_fwidth,
                             pdc_yoffset + row * pdc_fheight,
                             pdc_fwidth, pdc_fheight };

            if (i > start)
                __real_PDC_transform_line(row, col + start, i - start,
                                          cells + start);
            /* Let PDCurses queue the dirty rectangle before painting it. */
            __real_PDC_transform_line(row, col + i, 1, &blank);
            SDL_FillRect(pdc_screen, &dst, SDL_MapRGB(pdc_screen->format, 0, 0, 0));
            draw_slice(slice->left, offset, first, dst);
            dst.x += first;
            draw_slice(slice->right, 0, pdc_fwidth - first, dst);
            if (SP->drawing_cursor) {
                Uint32 white = SDL_MapRGB(pdc_screen->format, 255, 255, 255);

                dst.x -= first;
                dst.h = 1;
                SDL_FillRect(pdc_screen, &dst, white);
                dst.y += pdc_fheight - 1;
                SDL_FillRect(pdc_screen, &dst, white);
            }
            start = i + 1;
        }
    }
    if (count > start)
        __real_PDC_transform_line(row, col + start, count - start,
                                  cells + start);
}
