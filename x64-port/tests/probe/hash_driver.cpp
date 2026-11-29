// Prints the port's archive hash for each "stem<TAB>extension" line, for comparison with hash_corpus.py.
#include "bsa_hash.hpp"

#include <cstdio>
#include <cstring>

int main(int argc, char** argv)
{
    if (argc < 2)
        return 2;
    std::FILE* input = std::fopen(argv[1], "rb");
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
        std::printf("%016llx\n", static_cast<unsigned long long>(bsa_name_hash(line, tab + 1)));
    }
    std::fclose(input);
    return 0;
}