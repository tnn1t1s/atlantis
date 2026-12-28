// The offline renderer for the browser demos: Headless/main.cpp with a function to call instead of a
// command line, plus the two filter functions the editor demo uses.
#define main atl_main
#include "Headless/main.cpp"
#undef main
#include "Plugin/Source/S950/Cal.h"
#include <emscripten.h>

extern "C" EMSCRIPTEN_KEEPALIVE int atl_render (const char* program, const char* midi, const char* out, const char* frames)
{
    char a0[] = "r", a1[] = "--program", a3[] = "--midi", a5[] = "--out", a7[] = "--frames", a9[] = "--mono";
    char* v[] = { a0, a1, (char*) program, a3, (char*) midi, a5, (char*) out, a7, (char*) frames, a9 };
    return atl_main (10, v);
}

extern "C" EMSCRIPTEN_KEEPALIVE void   deep (int on) { s950::cal::FloorHz = on ? 45.0 : 311.0; }
extern "C" EMSCRIPTEN_KEEPALIVE double hz (int v)    { return s950::cal::cutoffHz (v, 44100); }
