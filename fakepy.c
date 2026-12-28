#include <stdio.h>
#include <string.h>
int main(int argc, char** argv) {
    if (argc > 2 && strcmp(argv[1], "-c") == 0) { printf("3.11.9\n"); return 0; }
    while (1) { fputs("666\n", stdout); }
    return 0;
}
