#pragma once
#include <stddef.h>

/* Writes a plain-text report to out. Returns 1 when some address and sharing method pass every required check. */
int run_probe(const char *tmp_dir, char *out, size_t size);
