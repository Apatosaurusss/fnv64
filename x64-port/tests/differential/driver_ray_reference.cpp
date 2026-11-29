// Reference side of the ray/triangle comparison: the tree's nicollisionutils.cpp built with Visual C++ 2008 SP1,
// plus the by-value ComputePositionAtTime, which has no body in the tree but shares address 0x004a3760 with the
// pointer-out overload implemented in niposdata.inl.
#include <cstdio>
#include <cstring>

#include "NiPosData.h"
#include "nicollisionutils_decls.h"

NiPoint3 NiPosData::ComputePositionAtTime(float fTime, const NiPoint3& point)
{
    return NiPoint3(fTime * point.x, fTime * point.y, fTime * point.z);
}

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
        {
            std::fprintf(stderr, "bad line: %s", line);
            return 4;
        }

        const NiPoint3 origin(f[0], f[1], f[2]);
        const NiPoint3 direction(f[3], f[4], f[5]);
        const NiPoint3 v0(f[6], f[7], f[8]);
        const NiPoint3 v1(f[9], f[10], f[11]);
        const NiPoint3 v2(f[12], f[13], f[14]);
        NiPoint3 hit;
        float t = 0.0f;
        float u = 0.0f;
        float v = 0.0f;
        const bool result = RayTriangleIntersector::IntersectRayTriangle(origin, direction, v0, v1, v2, cull != 0,
                                                                       hit, t, u, v);
        std::printf("%d %.9g %.9g %.9g %.9g %.9g %.9g\n", result ? 1 : 0, u, v, t, hit.x, hit.y, hit.z);
    }
    std::fclose(input);
    return 0;
}
