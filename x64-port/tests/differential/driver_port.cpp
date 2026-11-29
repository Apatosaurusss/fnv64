#define _CRT_SECURE_NO_WARNINGS
// Same corpus, same output format, against the x64 port.
#include "path_util.hpp"

#include <cstdio>
#include <cstring>

static void emit(char* out, std::size_t produced)
{
    if (produced == 0)
        std::printf("0\t<empty>\n");
    else
        std::printf("%u\t%s\n", static_cast<unsigned>(produced), out);
}

// One line per primitive, so a mismatch names the step that differs.
static void emit_steps(const char* input)
{
    char standardize[512];
    std::snprintf(standardize, sizeof standardize, "%s", input);
    const unsigned int changed = path_standardize(standardize) ? 1u : 0u;
    std::printf("S%u\t%s\n", changed, standardize);

    char dot[512];
    std::snprintf(dot, sizeof dot, "%s", input);
    path_remove_dot_slash(dot);
    std::printf("D\t%s\n", dot);

    char relative[512];
    std::snprintf(relative, sizeof relative, "%s", input);
    std::printf("R%u\n", path_is_relative(relative) ? 1u : 0u);

    char skip[512];
    std::snprintf(skip, sizeof skip, "%s", input);
    std::printf("P\t%s\n", path_skip_prefix(skip));
}

static int run_steps(const char* corpus)
{
    std::FILE* input = std::fopen(corpus, "rb");
    if (!input)
        return 3;
    char line[4096];
    while (std::fgets(line, sizeof line, input))
    {
        const std::size_t length = std::strcspn(line, "\r\n");
        line[length] = '\0';
        char* tab = std::strchr(line, '\t');
        if (!tab)
            continue;
        *tab = '\0';
        std::printf("base:%s\n", line);
        emit_steps(line);
        std::printf("relative:%s\n", tab + 1);
        emit_steps(tab + 1);
    }
    std::fclose(input);
    return 0;
}

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::fprintf(stderr, "usage: driver64 <corpus> | --steps <corpus>\n");
        return 2;
    }
    if (std::strcmp(argv[1], "--steps") == 0 && argc > 2)
        return run_steps(argv[2]);
    std::FILE* input = std::fopen(argv[1], "rb");
    if (!input)
        return 3;

    char line[4096];
    char out[4096];
    while (std::fgets(line, sizeof line, input))
    {
        const std::size_t length = std::strcspn(line, "\r\n");
        line[length] = '\0';
        char* tab = std::strchr(line, '\t');
        if (!tab)
            continue;
        *tab = '\0';
        const char* base = line;
        const char* relative = tab + 1;

        out[0] = '\0';
        emit(out, path_build_absolute(out, sizeof out, relative, base));

        char small[8];
        std::memset(small, 'x', sizeof small);
        emit(small, path_build_absolute(small, sizeof small, relative, base));
    }
    std::fclose(input);
    return 0;
}
