#define _CRT_SECURE_NO_WARNINGS
// Port side: same corpus, same output format.
#include "collision.hpp"

#include <cstdio>
#include <cstring>

int main(int argc, char** argv)
{
    if (argc < 2)
        return 2;
    std::FILE* input = std::fopen(argv[1], "rb");
    if (!input)
        return 3;

    char line[1024];
    while (std::fgets(line, sizeof line, input))
    {
        float f[15];
        int cull = 0;
        const int fields = std::sscanf(line,
                                       "%f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %d",
                                       &f[0], &f[1], &f[2], &f[3], &f[4], &f[5], &f[6], &f[7], &f[8],
                                       &f[9], &f[10], &f[11], &f[12], &f[13], &f[14], &cull);
        if (fields != 16)
            return 4;

        const auto result = intersect_ray_triangle(make_point3(f[0], f[1], f[2]), make_point3(f[3], f[4], f[5]),
                                                   make_point3(f[6], f[7], f[8]), make_point3(f[9], f[10], f[11]),
                                                   make_point3(f[12], f[13], f[14]), cull != 0);
        std::printf("%d %.9g %.9g %.9g %.9g %.9g %.9g\n", result.hit ? 1 : 0, result.u, result.v, result.t,
                    result.point.x, result.point.y, result.point.z);
    }
    std::fclose(input);
    return 0;
}
