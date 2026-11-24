/* MSVC's CRT splits malloc into corecrt_malloc.h; mingw keeps it in <stdlib.h>. */
#pragma once
#include <stdlib.h>
#include <malloc.h>
