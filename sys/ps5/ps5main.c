/* ps5main.c - PS5 entry point and DualSense input glue for NetHack.
 *
 * Two builds share the input glue:
 *
 * - The payload (nethack.elf): SDL's PS5 main() calls SDL_main().  We
 *   prepare the playground directory, install an SDL event filter that turns
 *   controller input into key events PDCurses understands, then hand off to
 *   NetHack's unixmain (renamed nethack_main at compile time).
 *
 * - The native title (PS5_NATIVE, eboot.bin): ps5-opengl's SDL2 has only an
 *   OpenGL window, no window surface.  We give PDCurses an off-screen
 *   surface and present it with OpenGL in place of SDL_UpdateWindowSurface.
 *   The game data is read-only at the title root, /app0; saves and scores go to
 *   /download0/nethack (NetHack's VAR_PLAYGROUND). The PS5 shell closes
 *   or restarts the title after NetHack finishes its cleanup.
 */
#include <SDL.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef PS5_NATIVE
#include <GL/glcorearb.h>
#include "ps5_marquee.h"
#endif

/* PDCursesMod's built-in 8x16 CP437 font (1bpp BMP), defined in pdcscrn.c */
extern unsigned char font437[4158];

extern int nethack_main(int argc, char **argv);
extern SDL_Surface *pdc_font; /* PDCurses uses this if set before initscr */

#define DEFAULT_HACKDIR "/data/NetHack"

#ifdef PS5_CONTROLLER
/* The native title's DualSense is sys/ps5/pad (pad.h): bindings by screen,
 * L1/R1 layers and radials, after Polypiled, GnollHack and Amphitere. */
#include "pad.h"
#else
/* The payload: each DualSense button sends one key. */
/* DualSense button indices from SDL's PS5 joystick driver. */
enum {
    B_CROSS = 0, B_CIRCLE, B_SQUARE, B_TRIANGLE, B_TOUCHPAD, B_SHARE,
    B_OPTIONS, B_L3, B_R3, B_L1, B_R1, B_UP, B_DOWN, B_LEFT, B_RIGHT,
    B_L2, B_R2, B_COUNT
};

/* What each button sends, as an SDL keycode: printable characters go to
 * PDCurses as text, everything else (Return, Escape, arrows) as key
 * presses. */
static const SDL_Keycode button_map[B_COUNT] = {
    [B_CROSS] = SDLK_RETURN,  /* confirm / continue --More-- */
    [B_CIRCLE] = SDLK_ESCAPE, /* cancel */
    [B_SQUARE] = ',',    /* pick up */
    [B_TRIANGLE] = 'i',  /* inventory */
    [B_TOUCHPAD] = ':',  /* look here */
    [B_OPTIONS] = '#',   /* extended command */
    [B_L3] = ';',        /* farlook */
    [B_R3] = 'x',        /* swap weapons */
    [B_L1] = '<',        /* go up */
    [B_R1] = '>',        /* go down */
    [B_UP] = 'k',
    [B_DOWN] = 'j',
    [B_LEFT] = 'h',
    [B_RIGHT] = 'l',
    [B_L2] = 's',        /* search */
    [B_R2] = '.',        /* rest */
};
static const SDL_Keycode stick_keys[3][3] = {
    /* dy=-1   dy=0   dy=1 */
    { 'y', 'h', 'b' }, /* dx=-1 */
    { 'k', 0, 'j' },   /* dx=0 */
    { 'u', 'l', 'n' }, /* dx=1 */
};

#define STICK_DEADZONE 16000
#define REPEAT_DELAY_MS 350
#define REPEAT_RATE_MS 110
#endif

/* Timing (debug builds, PS5_SCREENSHOT): per frame, the upload and the
 * swap; per key, how long from NetHack taking it to the screen showing the
 * result; and gaps in reading the pad.  One log line on /data costs about
 * 70 ms, so release builds write none. */
#ifdef PS5_SCREENSHOT
#define PERF_LOG 1
#else
#define PERF_LOG 0
#endif
static Uint64 perf_upload, perf_swap, perf_key, last_pad_read;
static long perf_upload_px;
static int perf_presents;               /* frames since the key */

static double perf_ms(Uint64 ticks)
{
    return ticks * 1000.0 / (double) SDL_GetPerformanceFrequency();
}

static void note_pad_read(void)
{
    Uint64 now = SDL_GetPerformanceCounter();

    if (PERF_LOG && last_pad_read && perf_ms(now - last_pad_read) > 60)
        printf("perf: pad not read for %.1f ms\n", perf_ms(now - last_pad_read));
    last_pad_read = now;
}

/* Keys for PDCurses: the payload's buttons, and the debug build's script. */
#if !defined(PS5_CONTROLLER) || defined(PS5_SCREENSHOT)
static void push_key(SDL_Keycode sym)
{
    SDL_Event e;

    memset(&e, 0, sizeof e);
    if (sym >= ' ' && sym < 127) {
        e.type = SDL_TEXTINPUT;
        e.text.text[0] = (char) sym;
        SDL_PushEvent(&e);
    } else {
        e.type = SDL_KEYDOWN;
        e.key.state = SDL_PRESSED;
        e.key.keysym.sym = sym;
        e.key.keysym.scancode = SDL_GetScancodeFromKey(sym);
        SDL_PushEvent(&e);
        e.type = SDL_KEYUP;
        e.key.state = SDL_RELEASED;
        SDL_PushEvent(&e);
    }
}
#endif

#ifdef PS5_CONTROLLER
/* The pad's repeats and settles run from PDCurses' own polling
 * (SDL_PollEvent is wrapped at link time): only after the controller's
 * pending events have been read, so a released button is never taken for a
 * held one.  A timer thread would repeat whenever a slow frame kept the
 * release unread, and a single press on the d-pad moved twice. */
static void refresh_hints(void);

#ifdef PS5_SCREENSHOT
static void save_screenshot(void);
static void script_poll(void);
#endif
int __real_SDL_PollEvent(SDL_Event *e);
int __wrap_SDL_PollEvent(SDL_Event *e)
{
    note_pad_read();
    if (__real_SDL_PollEvent(e)) {
        if (e->type == SDL_KEYDOWN || e->type == SDL_TEXTINPUT) {
            if (!perf_key) { /* NetHack takes a key */
                perf_key = SDL_GetPerformanceCounter();
                perf_presents = 0;
                perf_upload = perf_swap = 0;
                perf_upload_px = 0;
            }
        }
        return 1;
    }
#ifdef PS5_SCREENSHOT
    script_poll();
#endif
    ps5_pad_poll(SDL_GetTicks()); /* may send keys: repeats, settles */
    if (__real_SDL_PollEvent(e))
        return 1;
    /* waiting for a key: show the frame drawn since, and the hints */
    refresh_hints();
#ifdef PS5_SCREENSHOT
    if (!perf_key)
        save_screenshot();
#endif
    /* Waiting with nothing to do: the last key is done.  One line for it:
     * the whole time, the frames shown, and the upload and swap in them. */
    if (perf_key) {
        Uint64 now = SDL_GetPerformanceCounter();

        if (PERF_LOG)
            printf("perf: key done in %.1f ms: %d frames, upload %.1f ms of "
                   "%ld px, swap %.1f ms\n", perf_ms(now - perf_key),
                   perf_presents, perf_ms(perf_upload), perf_upload_px,
                   perf_ms(perf_swap));
        perf_key = 0;
        if (last_pad_read) /* the line's own write is not a gap */
            last_pad_read += SDL_GetPerformanceCounter() - now;
    }
    return 0;
}

/* PDCurses waits for a key in naps of 50 ms (getch), and animations nap
 * too.  The pad is read only when SDL pumps events, so a press and release
 * inside one nap would never be seen: nap in steps of 4 ms that read it,
 * and wake as soon as there is a key.  The frame drawn so far is shown
 * first. */
void __real_PDC_napms(int ms);
void __wrap_PDC_napms(int ms)
{
    Uint32 end = SDL_GetTicks() + (ms > 0 ? (Uint32) ms : 0);

    refresh_hints();
    for (;;) {
        Uint32 now;

        note_pad_read();
        SDL_PumpEvents();
        ps5_pad_poll(SDL_GetTicks());
        if (SDL_PeepEvents(NULL, 0, SDL_PEEKEVENT, SDL_KEYDOWN, SDL_TEXTINPUT) > 0)
            break;
        now = SDL_GetTicks();
        if (SDL_TICKS_PASSED(now, end))
            break;
        SDL_Delay(end - now < 4 ? end - now : 4);
    }
    __real_PDC_napms(0); /* PDCurses's own: blinking, and its update */
}

/* Every joystick event is the pad's (sys/ps5/pad); the rest go on to
 * PDCurses. */
static int SDLCALL input_filter(void *unused, SDL_Event *e)
{
    (void) unused;
    return ps5_pad_handle_event(e) ? 0 : 1;
}
#else
static SDL_mutex *rep_lock;
static SDL_Keycode rep_key;     /* key currently auto-repeating, or 0 */
static Uint32 rep_next;         /* SDL_GetTicks() of next repeat */
static int stick_x, stick_y;
static SDL_Keycode stick_key;

/* Held, these repeat: walking. */
static int is_movement(SDL_Keycode k)
{
    switch (k) {
    case 'h': case 'j': case 'k': case 'l':
    case 'y': case 'u': case 'b': case 'n':
    case SDLK_UP: case SDLK_DOWN: case SDLK_LEFT: case SDLK_RIGHT:
    case SDLK_KP_7: case SDLK_KP_9: case SDLK_KP_1: case SDLK_KP_3:
        return 1;
    default:
        return 0;
    }
}

/* Stop any repeat, as when the controller goes away with a button held:
 * otherwise the hero would walk on forever. */
static void cancel_repeat(void)
{
    SDL_LockMutex(rep_lock);
    rep_key = 0;
    SDL_UnlockMutex(rep_lock);
    stick_x = stick_y = 0;
    stick_key = 0;
}

static void start_repeat(SDL_Keycode k)
{
    SDL_LockMutex(rep_lock);
    rep_key = is_movement(k) ? k : 0;
    rep_next = SDL_GetTicks() + REPEAT_DELAY_MS;
    SDL_UnlockMutex(rep_lock);
}

static void stop_repeat(SDL_Keycode k)
{
    SDL_LockMutex(rep_lock);
    if (rep_key == k)
        rep_key = 0;
    SDL_UnlockMutex(rep_lock);
}

/* Re-sends a held movement key so you can walk by holding; 1 if it did. */
static int repeat_due(void)
{
    int sent = 0;

    SDL_LockMutex(rep_lock);
    if (rep_key && SDL_TICKS_PASSED(SDL_GetTicks(), rep_next)) {
        push_key(rep_key);
        rep_next = SDL_GetTicks() + REPEAT_RATE_MS;
        sent = 1;
    }
    SDL_UnlockMutex(rep_lock);
    return sent;
}

/* Timer thread for the payload. */
static Uint32 repeat_tick(Uint32 interval, void *unused)
{
    (void) unused;
    repeat_due();
    return interval;
}


static SDL_Keycode stick_direction(int x, int y)
{
    int dx = (x > STICK_DEADZONE) - (x < -STICK_DEADZONE);
    int dy = (y > STICK_DEADZONE) - (y < -STICK_DEADZONE);

    return stick_keys[dx + 1][dy + 1];
}

static int SDLCALL input_filter(void *unused, SDL_Event *e)
{
    (void) unused;
    switch (e->type) {
    case SDL_JOYDEVICEADDED:
        SDL_JoystickOpen(e->jdevice.which);
        return 0;
    case SDL_JOYBUTTONDOWN:
        if (e->jbutton.button < B_COUNT && button_map[e->jbutton.button]) {
            push_key(button_map[e->jbutton.button]);
            start_repeat(button_map[e->jbutton.button]);
        }
        return 0;
    case SDL_JOYBUTTONUP:
        if (e->jbutton.button < B_COUNT && button_map[e->jbutton.button])
            stop_repeat(button_map[e->jbutton.button]);
        return 0;
    case SDL_JOYAXISMOTION: {
        SDL_Keycode k;

        if (e->jaxis.axis == 0)
            stick_x = e->jaxis.value;
        else if (e->jaxis.axis == 1)
            stick_y = e->jaxis.value;
        else
            return 0;
        k = stick_direction(stick_x, stick_y);
        if (k != stick_key) {
            if (stick_key)
                stop_repeat(stick_key);
            stick_key = k;
            if (k) {
                push_key(k);
                start_repeat(k);
            }
        }
        return 0;
    }
    case SDL_JOYDEVICEREMOVED:
        /* switched off or out of charge: let go of what it was holding.
         * (Not closed here: the filter can run while SDL is still walking
         * its list of joysticks.) */
        cancel_repeat();
        return 0;
    case SDL_JOYHATMOTION:
    case SDL_JOYBALLMOTION:
        return 0; /* d-pad arrives as buttons too; ignore the hat */
    default:
        return 1;
    }
}
#endif /* PS5_CONTROLLER */

static void ensure_file(const char *name)
{
    FILE *fp = fopen(name, "a");

    if (fp)
        fclose(fp);
}

#ifndef PS5_NATIVE
static void setup_hackdir(const char *argv0)
{
    char dir[1024];
    char *slash;

    /* Run from the directory that holds the .elf (and NetHack's data). */
    if (argv0 && argv0[0] == '/' && strlen(argv0) < sizeof dir) {
        strcpy(dir, argv0);
        slash = strrchr(dir, '/');
        if (slash && slash != dir)
            *slash = '\0';
        else
            strcpy(dir, DEFAULT_HACKDIR);
    } else {
        strcpy(dir, DEFAULT_HACKDIR);
    }

    mkdir(dir, 0755);
    if (chdir(dir) != 0)
        fprintf(stderr, "nethack: chdir(%s): %s\n", dir, strerror(errno));
    mkdir("save", 0755);
    ensure_file("perm");
    ensure_file("record");
    ensure_file("logfile");
    ensure_file("xlogfile");
    ensure_file("livelog");

    setenv("NETHACKDIR", dir, 1);
    setenv("HOME", dir, 1); /* .nethackrc lives next to the game */
    if (!getenv("USER"))
        setenv("USER", "player", 1);
}
#endif

/* The built-in font scaled up by an integer factor so text is readable on a
 * TV.  Keeps a 2-entry palette so PDCurses colours it the same way it
 * colours the original 1bpp font. */
static SDL_Surface *scaled_font(int factor)
{
    SDL_Surface *src, *dst;
    SDL_Palette *pal;
    int x, y, i, j;

    src = SDL_LoadBMP_RW(SDL_RWFromMem(font437, sizeof font437), 1);
    if (!src || !src->format->palette)
        return NULL;
    if (factor <= 1)
        return src;
    dst = SDL_CreateRGBSurfaceWithFormat(0, src->w * factor, src->h * factor,
                                         8, SDL_PIXELFORMAT_INDEX8);
    pal = SDL_AllocPalette(2);
    if (!dst || !pal)
        return src;
    SDL_SetPaletteColors(pal, src->format->palette->colors, 0, 2);
    SDL_SetSurfacePalette(dst, pal);
    SDL_FreePalette(pal);

    SDL_LockSurface(src);
    SDL_LockSurface(dst);
    for (y = 0; y < src->h; y++) {
        const Uint8 *row = (const Uint8 *) src->pixels + y * src->pitch;

        for (x = 0; x < src->w; x++) {
            /* SDL 2.30 expands the 1bpp BMP to a byte per pixel on load;
             * older SDL keeps it packed, eight pixels to a byte. */
            Uint8 bit = src->format->BitsPerPixel == 1
                            ? (row[x >> 3] >> (7 - (x & 7))) & 1
                            : row[x] & 1;

            for (j = 0; j < factor; j++) {
                Uint8 *out = (Uint8 *) dst->pixels
                             + (y * factor + j) * dst->pitch + x * factor;

                for (i = 0; i < factor; i++)
                    out[i] = bit;
            }
        }
    }
    SDL_UnlockSurface(dst);
    SDL_UnlockSurface(src);
    SDL_FreeSurface(src);
    return dst;
}

#ifdef PS5_NATIVE

/* ---- Native title: an OpenGL presenter for PDCurses's surface ---------- */

SDL_Window *__real_SDL_CreateWindow(const char *title, int x, int y, int w,
                                    int h, Uint32 flags);

int sceKernelUsleep(unsigned int microseconds);
int sceUserServiceInitialize(void *params);
int sceUserServiceGetForegroundUser(int *user_id);
int sceUserServiceGetUserName(int user_id, char *name, size_t size);

/* The PS5 user's name, for NetHack's -u: a controller cannot answer the
 * "Who are you?" prompt, and ps5-opengl's SDL2 has no keyboard support. */
static const char *player_name(void)
{
    static char name[32];
    int user = -1;
    char *c;

#ifdef PS5_SCREENSHOT
    /* Debug builds are driven by scripts: their own game, never the
     * player's (whose save and lock go by the PSN name). */
    (void) name, (void) user, (void) c;
    return "perftest";
#endif
    sceUserServiceInitialize(NULL); /* fails harmlessly if already done */
    if (sceUserServiceGetForegroundUser(&user) != 0
        || sceUserServiceGetUserName(user, name, sizeof name) != 0
        || !name[0])
        return "player";
    for (c = name; *c; c++)
        if (*c == ' ' || *c == '/')
            *c = '_';
    return name;
}

#define PLAYGROUND "/download0/nethack"

/* Options: the shipped defaults plus the player's changes, which live in
 * /data so a reinstall keeps them (userrc/userrc.h). */
#include "userrc.h"

static SDL_Window *window;
static SDL_Surface *screen;     /* what PDCurses draws into */
static GLuint texture, program, vertex_array;

static PFNGLGENTEXTURESPROC gl_GenTextures;
static PFNGLBINDTEXTUREPROC gl_BindTexture;
static PFNGLTEXPARAMETERIPROC gl_TexParameteri;
static PFNGLTEXIMAGE2DPROC gl_TexImage2D;
static PFNGLTEXSUBIMAGE2DPROC gl_TexSubImage2D;
static PFNGLPIXELSTOREIPROC gl_PixelStorei;
static PFNGLCREATESHADERPROC gl_CreateShader;
static PFNGLSHADERSOURCEPROC gl_ShaderSource;
static PFNGLCOMPILESHADERPROC gl_CompileShader;
static PFNGLGETSHADERIVPROC gl_GetShaderiv;
static PFNGLGETSHADERINFOLOGPROC gl_GetShaderInfoLog;
static PFNGLCREATEPROGRAMPROC gl_CreateProgram;
static PFNGLATTACHSHADERPROC gl_AttachShader;
static PFNGLLINKPROGRAMPROC gl_LinkProgram;
static PFNGLGETPROGRAMIVPROC gl_GetProgramiv;
static PFNGLUSEPROGRAMPROC gl_UseProgram;
static PFNGLGETUNIFORMLOCATIONPROC gl_GetUniformLocation;
static PFNGLUNIFORM1IPROC gl_Uniform1i;
static PFNGLGENVERTEXARRAYSPROC gl_GenVertexArrays;
static PFNGLBINDVERTEXARRAYPROC gl_BindVertexArray;
static PFNGLDRAWARRAYSPROC gl_DrawArrays;
static PFNGLVIEWPORTPROC gl_Viewport;
static PFNGLACTIVETEXTUREPROC gl_ActiveTexture;
/* The mapped-buffer presenter (OpenGL 4.4): optional, see setup_frame_buffer. */
static PFNGLGENBUFFERSPROC gl_GenBuffers;
static PFNGLBINDBUFFERPROC gl_BindBuffer;
static PFNGLBINDBUFFERBASEPROC gl_BindBufferBase;
static PFNGLBUFFERSTORAGEPROC gl_BufferStorage;
static PFNGLMAPBUFFERRANGEPROC gl_MapBufferRange;
static PFNGLMEMORYBARRIERPROC gl_MemoryBarrier;
static PFNGLUNIFORM2IPROC gl_Uniform2i;
static PFNGLDELETEPROGRAMPROC gl_DeleteProgram;
static Uint8 *frame_pixels;     /* the frame, in GPU-visible memory; or NULL */
/* The pad's hint strip and radials (sys/ps5/pad/pad_draw.c), drawn into
 * their own RGBA layer that the presenting shader lays over the frame, so
 * they never touch PDCurses's pixels.  Alpha 0 shows the game. */
static SDL_Surface *overlay;
static Uint8 *overlay_pixels;   /* in GPU-visible memory, or NULL */
static GLuint overlay_texture;  /* the texture presenter's copy */
static SDL_Rect overlay_shown;  /* what the overlay drew last time */
/* PDCurses hands over changed rectangles many times in one turn (whenever
 * its list of 200 fills): they are copied at once and shown once, when the
 * game next waits (for a key, or a nap in an animation), or after 50 ms of
 * a long action, never once per batch: each frame waits for the display. */
static int frame_pending;
static Uint32 last_present;

#define GL_LOAD(var, name) \
    ((var = (void *) SDL_GL_GetProcAddress(name)) != NULL)

/* A triangle covering the screen; row 0 of the surface is the top. */
static const char *vertex_source =
    "#version 330 core\n"
    "out vec2 uv;\n"
    "void main() {\n"
    "    vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));\n"
    "    uv = vec2(p.x, 1.0 - p.y);\n"
    "    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);\n"
    "}\n";
static const char *fragment_source =
    "#version 330 core\n"
    "in vec2 uv;\n"
    "uniform sampler2D surface;\n"
    "uniform sampler2D overlay;\n"
    "out vec4 colour;\n"
    "void main() {\n"
    "    vec4 o = texture(overlay, uv);\n"
    "    colour = vec4(mix(texture(surface, uv).rgb, o.rgb, o.a), 1.0);\n"
    "}\n";

/* The frame read straight from a buffer the CPU writes: no texture upload,
 * which ps5-opengl does on the CPU (25-35 ns a pixel measured here, 20 ms
 * for a menu).  The frame is the size of the output: pixel for pixel. */
static const char *buffer_vertex_source =
    "#version 430 core\n"
    "void main() {\n"
    "    vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));\n"
    "    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);\n"
    "}\n";
static const char *buffer_fragment_source =
    "#version 430 core\n"
    "layout(std430, binding = 0) readonly buffer Frame { uint pixels[]; };\n"
    "layout(std430, binding = 1) readonly buffer Overlay { uint over[]; };\n"
    "uniform ivec2 frame_size;\n"
    "out vec4 colour;\n"
    "void main() {\n"
    "    ivec2 p = ivec2(gl_FragCoord.xy);\n"
    "    p.y = frame_size.y - 1 - p.y;\n"
    "    p = clamp(p, ivec2(0), frame_size - 1);\n"
    "    int i = p.y * frame_size.x + p.x;\n"
    "    vec4 o = unpackUnorm4x8(over[i]);\n"
    "    colour = vec4(mix(unpackUnorm4x8(pixels[i]).rgb, o.rgb, o.a), 1.0);\n"
    "}\n";

static GLuint compile_shader(GLenum type, const char *source)
{
    GLuint shader = gl_CreateShader(type);
    GLint ok = 0;

    gl_ShaderSource(shader, 1, &source, NULL);
    gl_CompileShader(shader);
    gl_GetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512] = "";

        gl_GetShaderInfoLog(shader, sizeof log, NULL, log);
        printf("nethack: shader compile failed: %s\n", log);
        return 0;
    }
    return shader;
}

/* Present from a persistently mapped buffer the shader reads (OpenGL 4.4
 * buffer storage, 4.3 storage buffers): 0 on success.  On any failure the
 * texture presenter set up before stays in use. */
static int setup_frame_buffer(void)
{
    GLuint buffer, overlay_buffer, vs, fs, buffer_program;
    GLint linked = 0;
    GLsizeiptr size = (GLsizeiptr) screen->pitch * screen->h;
    const GLbitfield flags = GL_MAP_WRITE_BIT | GL_MAP_PERSISTENT_BIT
                             | GL_MAP_COHERENT_BIT;

    if (screen->pitch != screen->w * 4 || overlay->pitch != screen->pitch)
        return -1;
    if (!GL_LOAD(gl_GenBuffers, "glGenBuffers")
        || !GL_LOAD(gl_BindBuffer, "glBindBuffer")
        || !GL_LOAD(gl_BindBufferBase, "glBindBufferBase")
        || !GL_LOAD(gl_BufferStorage, "glBufferStorage")
        || !GL_LOAD(gl_MapBufferRange, "glMapBufferRange")
        || !GL_LOAD(gl_MemoryBarrier, "glMemoryBarrier")
        || !GL_LOAD(gl_Uniform2i, "glUniform2i")
        || !GL_LOAD(gl_DeleteProgram, "glDeleteProgram"))
        return -1;
    if (!(vs = compile_shader(GL_VERTEX_SHADER, buffer_vertex_source))
        || !(fs = compile_shader(GL_FRAGMENT_SHADER, buffer_fragment_source)))
        return -1;
    buffer_program = gl_CreateProgram();
    gl_AttachShader(buffer_program, vs);
    gl_AttachShader(buffer_program, fs);
    gl_LinkProgram(buffer_program);
    gl_GetProgramiv(buffer_program, GL_LINK_STATUS, &linked);
    if (!linked) {
        gl_DeleteProgram(buffer_program);
        return -1;
    }
    gl_GenBuffers(1, &buffer);
    gl_BindBuffer(GL_SHADER_STORAGE_BUFFER, buffer);
    gl_BufferStorage(GL_SHADER_STORAGE_BUFFER, size, screen->pixels, flags);
    frame_pixels = gl_MapBufferRange(GL_SHADER_STORAGE_BUFFER, 0, size, flags);
    if (!frame_pixels) {
        gl_DeleteProgram(buffer_program);
        return -1;
    }
    gl_BindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, buffer);
    gl_GenBuffers(1, &overlay_buffer);
    gl_BindBuffer(GL_SHADER_STORAGE_BUFFER, overlay_buffer);
    gl_BufferStorage(GL_SHADER_STORAGE_BUFFER, size, overlay->pixels, flags);
    overlay_pixels = gl_MapBufferRange(GL_SHADER_STORAGE_BUFFER, 0, size,
                                       flags);
    if (!overlay_pixels) {
        frame_pixels = NULL;
        gl_DeleteProgram(buffer_program);
        return -1;
    }
    gl_BindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, overlay_buffer);
    gl_UseProgram(buffer_program);
    gl_Uniform2i(gl_GetUniformLocation(buffer_program, "frame_size"),
                 screen->w, screen->h);
    program = buffer_program;
    return 0;
}

static int setup_presenter(void)
{
    SDL_DisplayMode mode;
    SDL_GLContext context;
    GLint linked = 0;

    if (SDL_GetDesktopDisplayMode(0, &mode) < 0)
        return -1;
    /* 4.6 for the mapped-buffer presenter; 3.3 is enough for the texture. */
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 6);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,
                        SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    /* ps5-opengl's driver supports one fixed window the size of the output.
     * PDCurses's own SDL_CreateWindow is wrapped to return it. */
    window = __real_SDL_CreateWindow("NetHack", SDL_WINDOWPOS_UNDEFINED,
                                     SDL_WINDOWPOS_UNDEFINED, mode.w, mode.h,
                                     SDL_WINDOW_OPENGL);
    if (!window)
        return -1;
    if (!(context = SDL_GL_CreateContext(window))) {
        printf("nethack: no OpenGL 4.6 context (%s); trying 3.3\n", SDL_GetError());
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
        context = SDL_GL_CreateContext(window);
    }
    if (!context || SDL_GL_MakeCurrent(window, context) < 0)
        return -1;
    SDL_GL_SetSwapInterval(1);

    if (!GL_LOAD(gl_GenTextures, "glGenTextures")
        || !GL_LOAD(gl_BindTexture, "glBindTexture")
        || !GL_LOAD(gl_TexParameteri, "glTexParameteri")
        || !GL_LOAD(gl_TexImage2D, "glTexImage2D")
        || !GL_LOAD(gl_TexSubImage2D, "glTexSubImage2D")
        || !GL_LOAD(gl_PixelStorei, "glPixelStorei")
        || !GL_LOAD(gl_CreateShader, "glCreateShader")
        || !GL_LOAD(gl_ShaderSource, "glShaderSource")
        || !GL_LOAD(gl_CompileShader, "glCompileShader")
        || !GL_LOAD(gl_GetShaderiv, "glGetShaderiv")
        || !GL_LOAD(gl_GetShaderInfoLog, "glGetShaderInfoLog")
        || !GL_LOAD(gl_CreateProgram, "glCreateProgram")
        || !GL_LOAD(gl_AttachShader, "glAttachShader")
        || !GL_LOAD(gl_LinkProgram, "glLinkProgram")
        || !GL_LOAD(gl_GetProgramiv, "glGetProgramiv")
        || !GL_LOAD(gl_UseProgram, "glUseProgram")
        || !GL_LOAD(gl_GetUniformLocation, "glGetUniformLocation")
        || !GL_LOAD(gl_Uniform1i, "glUniform1i")
        || !GL_LOAD(gl_GenVertexArrays, "glGenVertexArrays")
        || !GL_LOAD(gl_BindVertexArray, "glBindVertexArray")
        || !GL_LOAD(gl_DrawArrays, "glDrawArrays")
        || !GL_LOAD(gl_Viewport, "glViewport")
        || !GL_LOAD(gl_ActiveTexture, "glActiveTexture")) {
        SDL_SetError("missing OpenGL function");
        return -1;
    }

    /* Bytes R, G, B, A in memory: uploaded as GL_RGBA without conversion. */
    screen = SDL_CreateRGBSurfaceWithFormat(0, mode.w, mode.h, 32,
                                            SDL_PIXELFORMAT_ABGR8888);
    if (!screen)
        return -1;
    SDL_FillRect(screen, NULL, SDL_MapRGB(screen->format, 0, 0, 0));
    overlay = SDL_CreateRGBSurfaceWithFormat(0, mode.w, mode.h, 32,
                                             SDL_PIXELFORMAT_ABGR8888);
    if (!overlay)
        return -1;
    SDL_FillRect(overlay, NULL, 0); /* transparent */
    SDL_SetSurfaceBlendMode(overlay, SDL_BLENDMODE_BLEND);

    gl_GenTextures(1, &texture);
    gl_ActiveTexture(GL_TEXTURE0);
    gl_BindTexture(GL_TEXTURE_2D, texture);
    gl_TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    gl_TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    gl_TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl_TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    gl_PixelStorei(GL_UNPACK_ALIGNMENT, 4);
    gl_PixelStorei(GL_UNPACK_ROW_LENGTH, screen->pitch / 4);
    gl_TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, screen->w, screen->h, 0,
                  GL_RGBA, GL_UNSIGNED_BYTE, screen->pixels);
    gl_GenTextures(1, &overlay_texture);
    gl_ActiveTexture(GL_TEXTURE1);
    gl_BindTexture(GL_TEXTURE_2D, overlay_texture);
    gl_TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    gl_TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    gl_TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl_TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    gl_TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, overlay->w, overlay->h, 0,
                  GL_RGBA, GL_UNSIGNED_BYTE, overlay->pixels);
    gl_ActiveTexture(GL_TEXTURE0);

    program = gl_CreateProgram();
    gl_AttachShader(program, compile_shader(GL_VERTEX_SHADER, vertex_source));
    gl_AttachShader(program,
                    compile_shader(GL_FRAGMENT_SHADER, fragment_source));
    gl_LinkProgram(program);
    gl_GetProgramiv(program, GL_LINK_STATUS, &linked);
    if (!linked) {
        SDL_SetError("shader program failed to link");
        return -1;
    }
    gl_UseProgram(program);
    gl_Uniform1i(gl_GetUniformLocation(program, "surface"), 0);
    gl_Uniform1i(gl_GetUniformLocation(program, "overlay"), 1);
    gl_GenVertexArrays(1, &vertex_array);
    gl_BindVertexArray(vertex_array);
    gl_Viewport(0, 0, mode.w, mode.h);
    if (setup_frame_buffer() == 0)
        printf("nethack: presenting from a mapped buffer (%dx%d)\n",
               screen->w, screen->h);
    else
        printf("nethack: presenting from a texture\n");
    /* ps5-opengl reports the video output on its 30th present (a status
     * query and a log line on /data: about 170 ms).  NetHack presents
     * rarely, so that would land a few moves into the game: present 30
     * black frames now, without waiting for the display, and have it over
     * with on the black start-up screen. */
    {
        int i;

        SDL_GL_SetSwapInterval(0);
        for (i = 0; i < 30; i++) {
            gl_DrawArrays(GL_TRIANGLES, 0, 3);
            SDL_GL_SwapWindow(window);
        }
        SDL_GL_SetSwapInterval(1);
    }
    return 0;
}

static void upload_rect(const SDL_Rect *r)
{
    Uint64 t0 = SDL_GetPerformanceCounter();

    if (frame_pixels) {
        size_t row = (size_t) screen->pitch, offset;
        int y;

        for (y = r->y; y < r->y + r->h; y++) {
            offset = (size_t) y * row + (size_t) r->x * 4;
            memcpy(frame_pixels + offset, (Uint8 *) screen->pixels + offset,
                   (size_t) r->w * 4);
        }
        perf_upload += SDL_GetPerformanceCounter() - t0;
        perf_upload_px += (long) r->w * r->h;
        return;
    }
    gl_PixelStorei(GL_UNPACK_SKIP_PIXELS, r->x);
    gl_PixelStorei(GL_UNPACK_SKIP_ROWS, r->y);
    gl_TexSubImage2D(GL_TEXTURE_2D, 0, r->x, r->y, r->w, r->h, GL_RGBA,
                     GL_UNSIGNED_BYTE, screen->pixels);
    perf_upload += SDL_GetPerformanceCounter() - t0;
    perf_upload_px += (long) r->w * r->h;
}

/* Copy rows of the overlay to the GPU: the area drawn now and the one drawn
 * before (to clear what has gone). */
static void upload_overlay(const SDL_Rect *now)
{
    SDL_Rect r = *now;
    int y;

    if (!SDL_RectEmpty(&overlay_shown))
        SDL_UnionRect(&r, &overlay_shown, &r);
    overlay_shown = *now;
    if (SDL_RectEmpty(&r))
        return;
    if (overlay_pixels) {
        for (y = r.y; y < r.y + r.h; y++) {
            size_t offset = (size_t) y * overlay->pitch + (size_t) r.x * 4;

            memcpy(overlay_pixels + offset, (Uint8 *) overlay->pixels + offset,
                   (size_t) r.w * 4);
        }
        return;
    }
    gl_ActiveTexture(GL_TEXTURE1);
    gl_PixelStorei(GL_UNPACK_SKIP_PIXELS, r.x);
    gl_PixelStorei(GL_UNPACK_SKIP_ROWS, r.y);
    gl_TexSubImage2D(GL_TEXTURE_2D, 0, r.x, r.y, r.w, r.h, GL_RGBA,
                     GL_UNSIGNED_BYTE, overlay->pixels);
    gl_ActiveTexture(GL_TEXTURE0);
}

/* ---- The button hint bar, below PDCurses's lines ----------------------- */

#define HINT_BAR_HEIGHT 56

static SDL_Surface *hint_font; /* its own copy: PDCurses recolours its font */
static int hint_top;

static const SDL_Color hint_background = { 14, 16, 26, 255 };
static const SDL_Color hint_text = { 215, 215, 225, 255 };

/* Draw one CP437 character from the 2x font (16x32 cells). */
static int hint_glyph(int x, int y, unsigned char c, SDL_Color colour)
{
    SDL_Rect src = { (c % 32) * 16, (c / 32) * 32, 16, 32 };
    SDL_Rect dst = { x, y, 16, 32 };
    SDL_Color colours[2] = { hint_background, colour };

    SDL_SetPaletteColors(hint_font->format->palette, colours, 0, 2);
    SDL_BlitSurface(hint_font, &src, screen, &dst);
    return x + 16;
}

static int hint_string(int x, int y, const char *s, SDL_Color colour)
{
    while (*s)
        x = hint_glyph(x, y, (unsigned char) *s++, colour);
    return x;
}

#ifdef PS5_SCREENSHOT
/* Debug builds: the last frame shown, readable over FTP; written whole and
 * renamed, so a reader never sees half a file.  A save takes about half a
 * second, so only while the game waits for a key, at most every second:
 * never in the middle of a turn, which it would slow (and PDCurses's
 * timeouts, which count its 50 ms naps). */
static int screenshot_pending;

static void save_screenshot(void)
{
    static Uint32 saved;

    if (!screenshot_pending
        || (saved && !SDL_TICKS_PASSED(SDL_GetTicks(), saved + 1000)))
        return;
    {
        /* what the player sees: the frame with the pad's overlay on it */
        SDL_Surface *shot = SDL_ConvertSurface(screen, screen->format, 0);

        if (shot) {
            SDL_BlitSurface(overlay, NULL, shot, NULL);
            if (SDL_SaveBMP(shot, "/data/nethack-screen.tmp") == 0)
                rename("/data/nethack-screen.tmp", "/data/nethack-screen.bmp");
            SDL_FreeSurface(shot);
        }
    }
    saved = SDL_GetTicks();
    screenshot_pending = 0;
    last_pad_read = 0; /* the save's own half second is not a gap */
}
#endif

#ifdef PS5_SCREENSHOT
/* Debug builds: once, after a hundred frames, read back what the GPU drew
 * and compare it with the frame, pixel for pixel (the presenting shader
 * must show it upright, unscaled and in its colours), where the overlay is
 * clear, and with the overlay where it is opaque.  Half-transparent overlay
 * pixels (a radial's shading) are counted apart, not compared. */
static void verify_frame(void)
{
    static int frames;
    PFNGLREADPIXELSPROC read_pixels;
    Uint8 *drawn;
    long wrong = 0, blended = 0;
    int x, y;

    if (++frames != 100)
        return;
    read_pixels = (PFNGLREADPIXELSPROC) SDL_GL_GetProcAddress("glReadPixels");
    drawn = malloc((size_t) screen->w * screen->h * 4);
    if (!read_pixels || !drawn) {
        free(drawn);
        return;
    }
    gl_PixelStorei(GL_PACK_ALIGNMENT, 4);
    read_pixels(0, 0, screen->w, screen->h, GL_RGBA, GL_UNSIGNED_BYTE, drawn);
    for (y = 0; y < screen->h; y++) {
        /* OpenGL's rows run from the bottom */
        const Uint8 *a = drawn + (size_t) (screen->h - 1 - y) * screen->w * 4;
        const Uint8 *f = (const Uint8 *) screen->pixels + (size_t) y * screen->pitch;
        const Uint8 *o = (const Uint8 *) overlay->pixels + (size_t) y * overlay->pitch;

        for (x = 0; x < screen->w; x++) {
            const Uint8 *b = o[x * 4 + 3] == 255 ? o : f;

            if (o[x * 4 + 3] != 0 && o[x * 4 + 3] != 255) {
                blended++;
                continue;
            }
            wrong += a[x * 4] != b[x * 4] || a[x * 4 + 1] != b[x * 4 + 1]
                     || a[x * 4 + 2] != b[x * 4 + 2];
        }
    }
    printf("verify: %ld of %d pixels differ from the frame and overlay, %ld "
           "half-transparent not compared (%s presenter)\n",
           wrong, screen->w * screen->h, blended,
           frame_pixels ? "buffer" : "texture");
    free(drawn);
}
#endif

static void present(void)
{
    frame_pending = 0;
    last_present = SDL_GetTicks();
    {
        Uint64 t0 = SDL_GetPerformanceCounter(), t1;

        if (frame_pixels)
            gl_MemoryBarrier(GL_CLIENT_MAPPED_BUFFER_BARRIER_BIT);
        gl_DrawArrays(GL_TRIANGLES, 0, 3);
#ifdef PS5_SCREENSHOT
        verify_frame();
#endif
        SDL_GL_SwapWindow(window);
        t1 = SDL_GetPerformanceCounter();
        perf_presents++;
        perf_swap += t1 - t0;
    }
#ifdef PS5_SCREENSHOT
    screenshot_pending = 1; /* saved once the game waits (not mid-turn) */
#endif
}

/* The game waits: show what it drew, and the pad's hints and radial for
 * what is asking now (drawn only when they change). */
static void refresh_hints(void)
{
    int changed = hint_font && overlay && ps5_pad_overlay_dirty();
    Uint32 now = SDL_GetTicks();

    if (!ps5_popup_marquee_tick(now)) {
        struct ps5_pad_view view;

        ps5_pad_view_get(&view, now);
        ps5_inventory_marquee_tick(now, view.context == PS5_PAD_CTX_MAP
                                       && !view.radial_open);
    }

    if (changed) {
        SDL_Rect drawn = ps5_pad_draw_overlay(overlay, hint_font, hint_top, now);

        upload_overlay(&drawn);
    }
    if (frame_pending || changed)
        present();
}

/* A frame is ready: shown when the game waits, or now if a long action
 * has kept it from waiting for 50 ms. */
static void show_soon(void)
{
    frame_pending = 1;
    if (SDL_TICKS_PASSED(SDL_GetTicks(), last_present + 50))
        present();
}

/* ---- Typing: the system's on-screen keyboard (IME dialog) -------------- */

/* As ps5-payload-dev's SDL port declares them (src/video/ps5/
 * SDL_ps5keyboard.c).  The text is UTF-16: the PS5's wchar_t is 16 bits. */
typedef struct {
    int userId;
    int type;                   /* 1: basic Latin */
    uint64_t supportedLanguages;
    int enterLabel;             /* 0: default */
    int inputMethod;            /* 0: default */
    void *filter;
    uint32_t option;
    uint32_t maxTextLength;
    uint16_t *inputTextBuffer;
    float posx, posy;
    int halign, valign;         /* 1, 1: centred */
    const uint16_t *placeholder;
    const uint16_t *title;
    int8_t reserved[16];
} ime_dialog_param;

typedef struct {
    int outcome;                /* 0 OK, 1 cancelled, 2 aborted */
    int8_t reserved[12];
} ime_dialog_result;

enum { IME_STATUS_NONE, IME_STATUS_RUNNING, IME_STATUS_FINISHED };

/* A title is not given libSceImeDialog at start, and sceKernelDlsym finds
 * none of its functions once it is loaded (0x80020003).  Instead they are
 * linked as ordinary imports, through the SDK's libSceImeDialog.so stub, and
 * the module is loaded before the first call: the console binds an import
 * at its first call, from the modules loaded by then.  Until then its
 * address reads 0, so it is called directly, never through a pointer taken
 * early.  (The approach of griches/PS5_DevilutionX, ps5/src/platform.c,
 * for libSceMouse.)  Verified on a PS5 (2026-11-09): the system keyboard
 * opens over the game and returns the text typed. */
int sceKernelLoadStartModule(const char *path, size_t argc, const void *argv,
                             uint32_t flags, void *option, int *result);

/* GnollHack's own C# (GHRadial*, GHGamepadAimStepper), compiled ahead of
 * time and linked into the eboot as one object when the package is built
 * with GNOLLHACK_MANAGED_OBJECT (experiments/gnollhack-radial/ps5), which
 * also defines GNOLLHACK_MANAGED here.  The console refuses to load a module
 * a title ships (0x80020016, 2026-12-03), so linking it in is the only way
 * to run it.  Verified on a PS5 (2026-12-03): the five samples pass. */
#ifdef GNOLLHACK_MANAGED
extern int nh_radial_probe(double x, double y);
extern int nh_gamepad_aim(int op, int value, uint32_t now);
#endif

static void probe_managed_radial(void)
{
#ifdef GNOLLHACK_MANAGED
    static const double samples[][2] = {
        { 0, 0 }, { 0, -1 }, { 1, 0 }, { 0, 1 }, { -1, 0 }
    };
    static const int expected[] = { -1, 0, 2, 4, 6 };
    int result;
    unsigned int i;

    printf("GnollHack managed radial: linked in, first call\n");
    fflush(stdout);
    for (i = 0; i < sizeof expected / sizeof expected[0]; ++i) {
        result = nh_radial_probe(samples[i][0], samples[i][1]);
        if (result != expected[i]) {
            printf("GnollHack managed radial: sample %u returned %d, expected %d\n",
                   i, result, expected[i]);
            return;
        }
    }
    printf("GnollHack managed radial: PASS (5 samples)\n");
#ifdef PS5_CONTROLLER
    ps5_pad_set_aim_backend(nh_gamepad_aim);
    printf("GnollHack gamepad: Aim and Confirm backend registered\n");
#endif
#endif /* GNOLLHACK_MANAGED */
}

/* A title's sandbox shows the system libraries under /<random word>/ */
const char *sceKernelGetFsSandboxRandomWord(void);

int sceImeDialogInit(const ime_dialog_param *param, void *extended);
int sceImeDialogGetStatus(void);
int sceImeDialogGetResult(ime_dialog_result *result);
int sceImeDialogTerm(void);

static int ime_load(void)
{
    static int state; /* 0 not tried, 1 loaded, -1 unavailable */
    const char *word = sceKernelGetFsSandboxRandomWord();
    char path[128];
    int handle;

    if (state)
        return state > 0;
    state = -1;
    snprintf(path, sizeof path, "/%s/common/lib/libSceImeDialog.sprx",
             word ? word : "system");
    handle = sceKernelLoadStartModule(path, 0, NULL, 0, NULL, NULL);
    if (handle < 0) {
        printf("nethack: cannot load the on-screen keyboard from %s "
               "(0x%08x)\n", path, (unsigned) handle);
        return 0;
    }
    printf("nethack: on-screen keyboard module loaded (0x%08x)\n",
           (unsigned) handle);
    state = 1;
    return 1;
}

/* Ask for a line of text with the on-screen keyboard, the prompt as its
 * title; for NetHack's getlin() (win/curses/cursdial.c).  Returns 1 with
 * the text in answer, 0 if cancelled, -1 if the keyboard cannot open (the
 * caller then reads keys as usual). */
int ps5_text_input(const char *prompt, char *answer, int size)
{
    static uint16_t title[128], text[256];
    ime_dialog_param param;
    ime_dialog_result result;
    int user = -1, status, rc, i;

    if (size < 2 || !screen || !ime_load())
        return -1;
    for (i = 0; prompt[i] && i < (int) SDL_arraysize(title) - 1; i++)
        title[i] = (unsigned char) prompt[i];
    title[i] = 0;
    memset(text, 0, sizeof text);

    memset(&param, 0, sizeof param);
    sceUserServiceGetForegroundUser(&user);
    param.userId = user;
    param.type = 1; /* basic Latin: NetHack's text is ASCII */
    param.maxTextLength = (uint32_t) SDL_min(size - 1,
                                             (int) SDL_arraysize(text) - 1);
    param.inputTextBuffer = text;
    param.posx = screen->w / 2.0f;
    param.posy = screen->h / 2.0f;
    param.halign = param.valign = 1;
    param.title = title;

    printf("nethack: calling sceImeDialogInit\n");
    rc = sceImeDialogInit(&param, NULL);
    if (rc < 0) {
        printf("nethack: on-screen keyboard unavailable (0x%08x)\n",
               (unsigned) rc);
        return -1;
    }
    printf("nethack: on-screen keyboard open: %s\n", prompt);
    /* the system draws the keyboard over the title; keep showing the game
     * underneath until it closes */
    while ((status = sceImeDialogGetStatus()) == IME_STATUS_RUNNING) {
        present();
        sceKernelUsleep(16000);
    }
    memset(&result, 0, sizeof result);
    rc = status == IME_STATUS_FINISHED ? sceImeDialogGetResult(&result) : -1;
    sceImeDialogTerm();
    printf("nethack: on-screen keyboard closed (status %d, result 0x%08x, "
           "outcome %d)\n", status, (unsigned) rc, result.outcome);
    if (rc < 0 || result.outcome != 0)
        return 0;
    for (i = 0; text[i] && i < size - 1; i++)
        answer[i] = text[i] < 128 ? (char) text[i] : '?';
    answer[i] = '\0';
    return 1;
}

#ifdef PS5_SCREENSHOT
/* Debug builds: play the script in /data/nethack-input.txt, then remove
 * it, so the game can be driven over FTP.  The script becomes joystick
 * events handed to the pad module, the same path as the DualSense:
 *
 *   ^X ^[ ^S ^T     Cross, Circle, Square, Triangle (press and release)
 *   ^O ^P           Options, the touchpad
 *   ^U ^D ^L ^R     the d-pad
 *   ^1 .. ^6        L1 R1 L2 R2 L3 R3
 *   ^{c  ^}c        hold, release button c (one of the codes above):
 *                   ^{1^S^}1 is L1+Square
 *   ^aN  ^a.        the left stick pushed to direction N (0 north .. 7
 *                   north-west), or centred
 *   ^w              wait 300 ms (radials open after 250)
 *   \n, other text  typed as keys
 *
 * There is no code for the Create button.  The script is played from the
 * main thread's polling (ps5_pad_poll's caller), never a timer thread, as
 * the pad's state belongs to that thread. */
static char script[512];
static size_t script_len, script_pos;
static Uint32 script_resume, script_checked;

static int script_button(char code)
{
    static const struct { char code; Uint8 sdl; } buttons[] = {
        { 'X', 0 },  { '[', 1 },  { 'S', 2 },  { 'T', 3 },  { 'P', 4 },
        { 'O', 6 },  { '5', 7 },  { '6', 8 },  { '1', 9 },  { '2', 10 },
        { 'U', 11 }, { 'D', 12 }, { 'L', 13 }, { 'R', 14 }, { '3', 15 },
        { '4', 16 },
    };
    size_t i;

    for (i = 0; i < SDL_arraysize(buttons); i++)
        if (buttons[i].code == code)
            return buttons[i].sdl;
    return -1;
}

static void script_send_button(int sdl, int down)
{
    SDL_Event e;

    memset(&e, 0, sizeof e);
    e.type = down ? SDL_JOYBUTTONDOWN : SDL_JOYBUTTONUP;
    e.jbutton.button = (Uint8) sdl;
    e.jbutton.state = down ? SDL_PRESSED : SDL_RELEASED;
    (void) ps5_pad_handle_event(&e);
}

static void script_send_stick(int dir)
{
    static const int dx[8] = { 0, 1, 1, 1, 0, -1, -1, -1 };
    static const int dy[8] = { -1, -1, 0, 1, 1, 1, 0, -1 };
    SDL_Event e;

    memset(&e, 0, sizeof e);
    e.type = SDL_JOYAXISMOTION;
    e.jaxis.axis = 0;
    e.jaxis.value = (Sint16) (dir < 0 ? 0 : dx[dir] * 26000);
    (void) ps5_pad_handle_event(&e);
    e.jaxis.axis = 1;
    e.jaxis.value = (Sint16) (dir < 0 ? 0 : dy[dir] * 26000);
    (void) ps5_pad_handle_event(&e);
}

/* Play the script up to its next wait; load a new one every half second. */
static void script_poll(void)
{
    Uint32 now = SDL_GetTicks();

    if (script_pos >= script_len) {
        FILE *fp;

        if (!SDL_TICKS_PASSED(now, script_checked + 500))
            return;
        script_checked = now;
        if (!(fp = fopen("/data/nethack-input.txt", "r")))
            return;
        script_len = fread(script, 1, sizeof script - 1, fp);
        fclose(fp);
        remove("/data/nethack-input.txt");
        script_pos = 0;
        printf("script: %zu bytes\n", script_len);
    }
    if (!SDL_TICKS_PASSED(now, script_resume))
        return;
    while (script_pos < script_len) {
        char c = script[script_pos++];
        int b;

        if (c != '^' || script_pos >= script_len) {
            push_key(c == '\n' ? SDLK_RETURN : (unsigned char) c);
            continue;
        }
        c = script[script_pos++];
        if (c == 'w') {
            script_resume = now + 300;
            return;
        }
        if (c == 'a' && script_pos < script_len) {
            c = script[script_pos++];
            script_send_stick(c >= '0' && c <= '7' ? c - '0' : -1);
            continue;
        }
        if ((c == '{' || c == '}') && script_pos < script_len) {
            b = script_button(script[script_pos++]);
            if (b >= 0)
                script_send_button(b, c == '{');
            continue;
        }
        if ((b = script_button(c)) >= 0) {
            script_send_button(b, 1);
            script_send_button(b, 0);
        }
    }
}
#endif

/* PDCurses's calls, bound here with --wrap.  PDCurses creates and owns its
 * window as on a desktop (given a window, it would take the program to draw
 * a background behind the text and make the default background
 * transparent); the window it gets is the OpenGL one set up here, and its
 * surface is ours, as SDL has no window surface. */
SDL_Window *__wrap_SDL_CreateWindow(const char *title, int x, int y, int w,
                                    int h, Uint32 flags)
{
    (void) title, (void) x, (void) y, (void) w, (void) h, (void) flags;
    return window;
}

/* PDCurses calls this before each look for a key, to redraw the window
 * after it was hidden.  Its own takes the first event off the queue and,
 * if it is not such a redraw, pushes it back on at the end: with more than
 * one press waiting, the presses come out of order ("Ehi" typed as "pdd").
 * This one only looks.  (The title's one window is never hidden.) */
int __wrap_SDL_UpdateWindowSurface(SDL_Window *w);

void __wrap_PDC_pump_and_peep(void)
{
    SDL_Event e;

    note_pad_read();
    SDL_PumpEvents();
    if (SDL_PeepEvents(&e, 1, SDL_PEEKEVENT, SDL_WINDOWEVENT,
                       SDL_WINDOWEVENT) == 1
        && (e.window.event == SDL_WINDOWEVENT_RESTORED
            || e.window.event == SDL_WINDOWEVENT_EXPOSED
            || e.window.event == SDL_WINDOWEVENT_SHOWN)) {
        SDL_PeepEvents(&e, 1, SDL_GETEVENT, SDL_WINDOWEVENT, SDL_WINDOWEVENT);
        __wrap_SDL_UpdateWindowSurface(window);
    }
}

SDL_Surface *__wrap_SDL_GetWindowSurface(SDL_Window *w)
{
    (void) w;
    return screen;
}

int __wrap_SDL_UpdateWindowSurface(SDL_Window *w)
{
    SDL_Rect all = { 0, 0, 0, 0 };

    (void) w;
    all.w = screen->w;
    all.h = screen->h;
    upload_rect(&all);
    show_soon();
    return 0;
}

int __wrap_SDL_UpdateWindowSurfaceRects(SDL_Window *w, const SDL_Rect *rects,
                                        int count)
{
    int i;

    (void) w;
    for (i = 0; i < count; i++) {
        SDL_Rect r = rects[i];

        if (r.x < 0)
            r.w += r.x, r.x = 0;
        if (r.y < 0)
            r.h += r.y, r.y = 0;
        if (r.x + r.w > screen->w)
            r.w = screen->w - r.x;
        if (r.y + r.h > screen->h)
            r.h = screen->h - r.y;
        if (r.w > 0 && r.h > 0)
            upload_rect(&r);
    }
    show_soon();
    return 0;
}

static void end_screen(const char *headline, const char *advice, int choices)
{
    static const SDL_Color dim = { 150, 150, 165, 255 };
    SDL_Rect all = { 0, 0, 0, 0 };
    int y;

    if (!screen || !hint_font)
        return;
    all.w = screen->w;
    all.h = screen->h;
    SDL_FillRect(screen, &all, SDL_MapRGB(screen->format, hint_background.r,
                                          hint_background.g,
                                          hint_background.b));
    y = screen->h / 2 - ((advice || choices) ? 48 : 16);
    hint_string((screen->w - (int) strlen(headline) * 16) / 2, y, headline,
                hint_text);
    if (advice)
        hint_string((screen->w - (int) strlen(advice) * 16) / 2, y + 64,
                    advice, dim);
    if (choices) {
        int x = (screen->w - 192) / 2;

        y += 64;
        x = ps5_pad_draw_badge(screen, hint_font, x, y, PS5_PAD_CROSS, 0);
        x = hint_string(x + 8, y, "Yes", dim);
        x = ps5_pad_draw_badge(screen, hint_font, x + 32, y, PS5_PAD_CIRCLE, 0);
        hint_string(x + 8, y, "No", dim);
    }
    upload_rect(&all);
    {
        SDL_Rect none = { 0, 0, 0, 0 };

        SDL_FillRect(overlay, NULL, 0); /* no hints over the message */
        upload_overlay(&none);
    }
    present();
}

extern int sceSystemServiceLoadExec(const char *, const char *const *);
static int offer_replay;

void ps5_offer_replay(void)
{
    offer_replay = 1;
}

static int replay_choice(void)
{
    SDL_Event event;

    if (!screen || !hint_font)
        return 0;
    SDL_SetEventFilter(NULL, NULL);
    SDL_PumpEvents();
    SDL_FlushEvents(SDL_FIRSTEVENT, SDL_LASTEVENT);
    end_screen("Give it another go?", NULL, 1);
    for (;;) {
        while (__real_SDL_PollEvent(&event)) {
            if (event.type == SDL_JOYDEVICEADDED)
                SDL_JoystickOpen(event.jdevice.which);
            else if (event.type == SDL_JOYBUTTONDOWN && event.jbutton.button < 2)
                return event.jbutton.button == 0; /* SDL: Cross, Circle */
            else if (event.type == SDL_KEYDOWN && !event.key.repeat) {
                SDL_Keycode key = event.key.keysym.sym;

                if (key == SDLK_y || key == SDLK_RETURN)
                    return 1;
                if (key == SDLK_n || key == SDLK_ESCAPE)
                    return 0;
            } else if (event.type == SDL_QUIT)
                return 0;
        }
        SDL_Delay(16);
    }
}

/* NetHack has already written any saves and scores when it gets here. */
void __wrap_exit(int status)
{
    int result;

    printf("nethack: exited (status %d)\n", status);
    if (status == 0 && offer_replay && replay_choice()) {
        const char *const args[] = { "", NULL };
        result = sceSystemServiceLoadExec("/app0/eboot.bin", args);

        if (result == 0)
            for (;;)
                sceKernelUsleep(100000);
        fprintf(stderr, "nethack: restart request failed (0x%x)\n", result);
        status = 1;
    }
    end_screen(status == 0 ? "Until next time." : "NetHack has stopped.",
               NULL, 0);
    if (screen && hint_font)
        sceKernelUsleep(1200000);
    fflush(NULL);
    result = sceSystemServiceLoadExec("exit", NULL);
    if (result != 0) {
        fprintf(stderr, "nethack: exit request failed (0x%x)\n", result);
        end_screen("NetHack has stopped.",
                   "Close NetHack from the PS5 home screen.", 0);
    }
    for (;;)
        sceKernelUsleep(100000);
}

/* src/options.c: the options menu closed; keep what it changed. */
int ps5_options_changed(const char *before, const char *after)
{
    char *old_user = NULL, *new_user = NULL;
    int changed = 0, saved = 1;

    if (ps5_userrc_read(PS5_USERRC_PATH, &old_user) < 0) {
        printf("options: cannot read %s (errno %d); changes not kept\n",
               PS5_USERRC_PATH, errno);
        return 0;
    }
    if (ps5_userrc_update(before, after, old_user, &new_user, &changed)
        != 0) {
        saved = 0;
        printf("options: out of memory; changes not kept\n");
    } else if (changed) {
        mkdir(PS5_USERRC_DIR, 0755);
        if (ps5_userrc_write(PS5_USERRC_PATH, new_user) == 0)
            printf("options: saved to %s\n", PS5_USERRC_PATH);
        else {
            saved = 0;
            printf("options: cannot write %s (errno %d)\n",
                   PS5_USERRC_PATH, errno);
        }
    }
    free(old_user);
    free(new_user);
    return saved;
}

static void setup_playground(void)
{
    /* NetHack's HACKDIR is the title root (/app0, read-only), where its data
     * files are; it writes saves, scores, bones and locks under
     * VAR_PLAYGROUND. */
    mkdir(PLAYGROUND, 0755);
    mkdir(PLAYGROUND "/save", 0755);
    ensure_file(PLAYGROUND "/perm");
    ensure_file(PLAYGROUND "/record");
    ensure_file(PLAYGROUND "/logfile");
    ensure_file(PLAYGROUND "/xlogfile");
    ensure_file(PLAYGROUND "/livelog");
    /* .nethackrc ships with the data; the player's changes are read after
     * it (userrc/userrc.h).  HOME stays /app0, so if the merge fails NetHack
     * still reads the shipped defaults. */
    setenv("HOME", "/app0", 1);
    mkdir(PS5_USERRC_DIR, 0755);
    if (ps5_userrc_merge("/app0/.nethackrc", PS5_USERRC_PATH,
                         PS5_USERRC_MERGED) == 0) {
        setenv("NETHACKOPTIONS", "@" PS5_USERRC_MERGED, 1);
        printf("options: /app0/.nethackrc + %s -> %s\n", PS5_USERRC_PATH,
               PS5_USERRC_MERGED);
    } else {
        printf("options: merge failed (errno %d); /app0/.nethackrc only\n",
               errno);
    }
    if (!getenv("USER"))
        setenv("USER", "player", 1);
}

int main(int argc, char **argv)
{
    int i;
    static char *nh_argv[8];
    int nh_argc = 0;

    /* A title has no console: NetHack's output goes to a file that can be
     * read back over FTP.  Unbuffered, so a crash loses nothing. */
    if (freopen("/data/nethack-ps5.log", "w", stdout)) {
        setvbuf(stdout, NULL, _IONBF, 0);
        dup2(fileno(stdout), fileno(stderr));
    }
    printf("NetHack starting\n");
    probe_managed_radial();

    SDL_SetMainReady();
    setup_playground();
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_JOYSTICK | SDL_INIT_TIMER) != 0
        || setup_presenter() != 0) {
        printf("nethack: display setup failed: %s\n", SDL_GetError());
        __wrap_exit(1);
    }
    /* The 2x font's 16x32 cells fill the screen above the hint bar: 120x32
     * on 1920x1080. */
    {
        char size[16];
        int lines = (screen->h - HINT_BAR_HEIGHT) / 32;

        snprintf(size, sizeof size, "%d", screen->w / 16);
        setenv("PDC_COLS", size, 1);
        snprintf(size, sizeof size, "%d", lines);
        setenv("PDC_LINES", size, 1);
        hint_top = lines * 32;
    }
    pdc_font = scaled_font(2);
    hint_font = scaled_font(2);
    ps5_pad_init();
    SDL_SetEventFilter(input_filter, NULL);
    for (i = 0; i < SDL_NumJoysticks(); i++)
        SDL_JoystickOpen(i);

    nh_argv[nh_argc++] = "/app0/eboot.bin";
    nh_argv[nh_argc++] = "-u";
    nh_argv[nh_argc++] = (char *) player_name();
    printf("nethack: playing as %s\n", nh_argv[2]);
    for (i = 1; i < argc && nh_argc < 7; i++)
        nh_argv[nh_argc++] = argv[i];
    nh_argv[nh_argc] = NULL;
    nethack_main(nh_argc, nh_argv);
    __wrap_exit(0);
}

#else /* the payload */

int SDL_main(int argc, char **argv)
{
    int i;
    static char *nh_argv[8];
    int nh_argc = 0;

    setup_hackdir(argc > 0 ? argv[0] : NULL);

    /* 2x font = 16x32 cells: 120x33 fills a 1920x1080 screen. */
    setenv("PDC_COLS", "120", 0);
    setenv("PDC_LINES", "33", 0);

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_JOYSTICK | SDL_INIT_TIMER) != 0)
        fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
    pdc_font = scaled_font(2);
    rep_lock = SDL_CreateMutex();
    SDL_SetEventFilter(input_filter, NULL);
    for (i = 0; i < SDL_NumJoysticks(); i++)
        SDL_JoystickOpen(i);
    SDL_AddTimer(30, repeat_tick, NULL);

    nh_argv[nh_argc++] = (argc > 0) ? argv[0] : "nethack";
    for (i = 1; i < argc && nh_argc < 7; i++)
        nh_argv[nh_argc++] = argv[i];
    nh_argv[nh_argc] = NULL;

    return nethack_main(nh_argc, nh_argv);
}

#endif /* PS5_NATIVE */
