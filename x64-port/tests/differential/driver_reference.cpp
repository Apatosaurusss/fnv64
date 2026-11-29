// Differential driver for the reference (32-bit) BuildAbsolutePath, compiled with Visual C++ 2008 SP1 and linked with
// nipath.cpp built by the same compiler.
//
// Path_IsRelative and SkipPathPrefix live in nipath_console.cpp in the tree; their bodies are copied here verbatim so
// the driver links without that unit's other dependencies. FUN_00ec7750 / _strcpy_s / FUN_00ec7690 / FUN_00eca7f4 /
// NiStrnicmp are the CRT aliases the reference uses.
#include <cctype>
#include <cstdio>
#include <cstring>
#include <string>

char* __cdecl FUN_00ec7750(char* haystack, const char* needle)
{
    return std::strstr(haystack, needle);
}

int __cdecl _strcpy_s(char* destination, unsigned int size, const char* source)
{
    return strcpy_s(destination, size, source) == 0 ? 0 : 1;
}

int __cdecl NiStrnicmp(const char* a, const char* b, unsigned int n)
{
    return _strnicmp(a, b, n);
}

char* __cdecl FUN_00ec7690(const char* s, int c)
{
    return const_cast<char*>(std::strchr(s, c));
}

int __cdecl FUN_00eca7f4(int c)
{
    return std::toupper(c);
}

static char str_010a2564[] = "\\\\";
static char DAT_01013444[] = "\\";

// From nipath_console.cpp, unchanged apart from the CRT aliases above.
char __cdecl Path_IsRelative(char* pcPath)
{
    char c1stChar;
    char c2ndChar;
    unsigned int uiLen;
    uiLen = (unsigned int)std::strlen(pcPath);
    if (uiLen < 2)
        return true;
    c1stChar = pcPath[0];
    if (c1stChar == '\\' || c1stChar == '/')
        return false;
    c1stChar = (char)FUN_00eca7f4(c1stChar);
    c2ndChar = pcPath[1];
    if (c2ndChar != ':' || (unsigned char)(c1stChar - 'A') > 25)
        return true;
    return false;
}

char* __cdecl SkipPathPrefix(char* szPath)
{
    if (NiStrnicmp(szPath, str_010a2564, 2) == 0)
        return FUN_00ec7690(szPath + 2, 0x5c) + 1;
    if (NiStrnicmp(szPath, DAT_01013444, 1) == 0)
        goto skip;
    {
        char c = (char)FUN_00eca7f4(szPath[0]);
        if (szPath[1] != ':' || (unsigned char)(c - 0x41) > 0x19)
            goto done;
    }
    szPath += 2;
    if (*szPath != 0x5c)
        goto done;
skip:
    szPath++;
done:
    return szPath;
}

// From nipath.cpp.
bool NiPath_Standardize(char* path);
void RemoveDotSlash(char* path);
unsigned int __cdecl BuildAbsolutePath(char* out, unsigned int size, const char* relative, const char* base);
void __cdecl RemoveParentDirSegments(char* path);

// The namespace copies RemoveParentDirSegments calls.
namespace fnv_00aa2ac0
{
void __cdecl RemoveParentDirSegments(char* path);
void __cdecl NiPath_Standardize(char* path)
{
    ::NiPath_Standardize(path);
}
void __cdecl RemoveDotSlash(char* path)
{
    ::RemoveDotSlash(path);
}
char __cdecl Path_IsRelative(char* path)
{
    return ::Path_IsRelative(path);
}
char* __cdecl SkipPathPrefix(char* path)
{
    return ::SkipPathPrefix(path);
}
} // namespace fnv_00aa2ac0

void __cdecl RemoveParentDirSegments(char* path)
{
    fnv_00aa2ac0::RemoveParentDirSegments(path);
}

static void emit(char* out, unsigned int produced)
{
    if (produced == 0)
        std::printf("0\t<empty>\n");
    else
        std::printf("%u\t%s\n", produced, out);
}

static int debug_path(const char* input)
{
    char buffer[256];
    strcpy_s(buffer, sizeof buffer, input);
    std::printf("input: %s\n", buffer);
    NiPath_Standardize(buffer);
    std::printf("standardize: %s\n", buffer);
    RemoveDotSlash(buffer);
    std::printf("dot: %s\n", buffer);
    std::printf("relative: %d\n", Path_IsRelative(buffer));
    std::printf("skip: %s\n", SkipPathPrefix(buffer));
    RemoveParentDirSegments(buffer);
    std::printf("parent: %s\n", buffer);
    return 0;
}

// One line per primitive, so a mismatch names the step that differs.
static void emit_steps(const char* input)
{
    char standardize[512];
    strcpy_s(standardize, sizeof standardize, input);
    const unsigned int changed = NiPath_Standardize(standardize) ? 1 : 0;
    std::printf("S%u\t%s\n", changed, standardize);

    char dot[512];
    strcpy_s(dot, sizeof dot, input);
    RemoveDotSlash(dot);
    std::printf("D\t%s\n", dot);

    char relative[512];
    strcpy_s(relative, sizeof relative, input);
    std::printf("R%u\n", Path_IsRelative(relative) ? 1 : 0);

    char skip[512];
    strcpy_s(skip, sizeof skip, input);
    std::printf("P\t%s\n", SkipPathPrefix(skip));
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
        std::fprintf(stderr, "usage: driver32 <corpus> | --debug <path>\n");
        return 2;
    }
    if (std::strcmp(argv[1], "--debug") == 0 && argc > 2)
        return debug_path(argv[2]);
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
        emit(out, BuildAbsolutePath(out, sizeof out, relative, base));

        char small[8];
        std::memset(small, 'x', sizeof small);
        emit(small, BuildAbsolutePath(small, sizeof small, relative, base));
    }
    std::fclose(input);
    return 0;
}
