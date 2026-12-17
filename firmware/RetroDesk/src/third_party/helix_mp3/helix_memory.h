/* RetroDesk: plain heap allocation for the Helix decoder (replaces arduino-libhelix's allocator). */
#pragma once
#include <stdlib.h>
#define helix_malloc(n) malloc(n)
#define helix_free(p) free(p)
