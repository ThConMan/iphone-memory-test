#include "probe.h"
#include <stdio.h>

int main(void) {
    static char text[32768];
    int ok = run_probe("/tmp", text, sizeof text);
    fputs(text, stdout);
    return !ok;
}
