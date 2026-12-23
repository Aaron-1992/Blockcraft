/* Reads the .ogg files in assets/sounds and assets/music, always from memory. */
#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
#include "stb/stb_vorbis.c"
