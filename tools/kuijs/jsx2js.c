// jsx2js: kuijs's JSX transform on a file (kuijs.h's kuijs_jsx): what a .jsx
// becomes as kuijs loads it, to look at or to ship pre-built.
//     jsx2js app.jsx [-o app.js]
#define KUIJS_JSX_ONLY
#define KUIJS_IMPLEMENTATION
#include "../../kuijs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char ** argv)
{
    const char * in = NULL, * out = NULL;
    for (int i = 1; i < argc; i++)
    {
        if (strcmp(argv[i], "-o") == 0 && i + 1 < argc) out = argv[++i];
        else if (in == NULL) in = argv[i];
        else
        {
            fprintf(stderr, "usage: jsx2js file.jsx [-o file.js]\n");
            return 2;
        }
    }
    if (in == NULL)
    {
        fprintf(stderr, "usage: jsx2js file.jsx [-o file.js]\n");
        return 2;
    }
    FILE * f = fopen(in, "rb");
    if (f == NULL)
    {
        fprintf(stderr, "jsx2js: can't read %s\n", in);
        return 1;
    }
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char * const src = malloc((size_t)n + 1);
    if (src == NULL || fread(src, 1, (size_t)n, f) != (size_t)n) return 1;
    src[n] = '\0';
    fclose(f);
    char * error;
    char * const js = kuijs_jsx(src, (size_t)n, in, &error);
    if (js == NULL)
    {
        fprintf(stderr, "%s\n", error != NULL ? error : "jsx2js: failed");
        return 1;
    }
    FILE * const o = out != NULL ? fopen(out, "wb") : stdout;
    if (o == NULL || fputs(js, o) < 0) return 1;
    if (out != NULL) fclose(o);
    return 0;
}
