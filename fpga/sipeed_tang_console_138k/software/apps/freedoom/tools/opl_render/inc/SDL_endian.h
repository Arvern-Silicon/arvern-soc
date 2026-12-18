/* render_music: the byte-order part of SDL that Chocolate Doom's i_swap.h uses (a little-endian host) */
#include <stdint.h>
#define SDL_LIL_ENDIAN 1234
#define SDL_BIG_ENDIAN 4321
#define SDL_BYTEORDER  SDL_LIL_ENDIAN
#define SDL_SwapLE16(x) ((uint16_t) (x))
#define SDL_SwapLE32(x) ((uint32_t) (x))
#define SDL_SwapBE16(x) __builtin_bswap16((uint16_t) (x))
#define SDL_SwapBE32(x) __builtin_bswap32((uint32_t) (x))
