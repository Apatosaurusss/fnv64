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

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::fprintf(stderr, "usage: driver64 <corpus>\n");
        return 2;
    }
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
