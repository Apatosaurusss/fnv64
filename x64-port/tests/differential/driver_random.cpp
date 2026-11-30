#include <cstdio>
#include <cstring>

#ifdef FNV_RANDOM_REFERENCE
#include "../../../src/bscore/bsrandom.h"
#include "../../../src/bscore/bsrandom_decls.h"
extern "C" { unsigned int DAT_011ac3b0[2] = {0, 0x9908b0dfu}; }
#include "random_reference_slice.hpp"
// Retail 0x00476be0 pushes -1 and calls the bounded overload at 0x00aa5230.
unsigned int MersenneTwister::GetRandomUInt() { return GetRandomUInt(0xffffffffu); }
float MersenneTwister::Float(float lowerBound, float upperBound)
    {
        // Instruction sequence from retail 0x00476b90, with the same double divisor.
        const __int64 randomValue = GetRandomUInt();
        const double divisor = 4294967296.0;
        float result;
        __asm
        {
            fild randomValue
            fld upperBound
            fsub lowerBound
            fmulp st(1), st(0)
            fdiv divisor
            fadd lowerBound
            fstp result
        }
        return result;
}
class Random
{
    MersenneTwister engine;
    float scaled(double multiplier, double subtractValue)
    {
        const __int64 randomValue = engine.GetRandomUInt();
        float result;
        __asm
        {
            fild randomValue
            fmul multiplier
            fsub subtractValue
            fstp result
        }
        return result;
    }
public:
    void seed(unsigned value) { engine.BSRandom_Seed(value); }
    unsigned next(unsigned bound) { return engine.GetRandomUInt(bound); }
    unsigned next() { return engine.GetRandomUInt(); }
    float unit_float() { return engine.Float0To1(); }
    float range_float(float low, float high) { return engine.Float(low, high); }
    bool chance(float probability) { return engine.Bool(probability); }
    float signed_unit_float() { return scaled(1.0 / 2147483648.0, 1.0); }
    float angle_two_pi() { return scaled(3.1415927410125732421875 / 2147483648.0, 0.0); }
    float signed_angle_pi()
    {
        return scaled(3.1415927410125732421875 / 2147483648.0, 3.1415927410125732421875);
    }
};
static void seed_shared(unsigned value) { MersenneTwister::GetRandomGenerator()->BSRandom_Seed(value); }
#define random_float RandomFloat
#define random_unit_float RandomFloat0To1
#define random_boolean RandomBoolean
#else
#include <Windows.h>
#include "bs_random.hpp"
typedef BsRandom Random;
static void seed_shared(unsigned value) { seed_shared_bs_random(value); }
#endif

int main()
{
    Random lazy;
    if (lazy.next(0) != 0)
        return 1;
    const unsigned firstTick = GetTickCount();
    const unsigned first = lazy.next();
    const unsigned second = lazy.next();
    const unsigned lastTick = GetTickCount();
    const unsigned elapsed = lastTick - firstTick;
    if (elapsed > 5000)
        return 1;
    bool tickMatch = false;
    Random seeded;
    for (unsigned delta = 0; delta <= elapsed; ++delta)
    {
        seeded.seed(firstTick + delta);
        if (seeded.next() == first && seeded.next() == second)
        {
            tickMatch = true;
            break;
        }
    }
    if (!tickMatch)
        return 1;

    const unsigned seeds[] = {0, 1, 42, 0x80000000u, 0xffffffffu};
    const unsigned bounds[] = {0, 1, 3, 17, 0x7fffu, 0x80000000u, 0xffffffffu};
    const float ranges[][2] = {{0.0f, 1.0f}, {-1.0f, 1.0f}, {8.0f, -1.0f},
                               {0.1f, 0.1f}, {-1.0e30f, 1.0e30f}, {1.0e-38f, 2.0e-38f},
                               {1.0e20f, 1.0f}};
    Random engine;
    for (unsigned s = 0; s < sizeof(seeds) / sizeof(seeds[0]); ++s)
    {
        engine.seed(seeds[s]);
        for (unsigned i = 0; i < 2500; ++i)
            std::printf("%08x\n", engine.next(bounds[i % (sizeof(bounds) / sizeof(bounds[0]))]));
        for (unsigned i = 0; i < 1000; ++i)
        {
            const unsigned word = engine.next();
            const float value = engine.unit_float();
            unsigned bits = 0;
            std::memcpy(&bits, &value, sizeof(bits));
            const bool result = engine.chance((i % 3) * 0.5f);
            const unsigned range = i % (sizeof(ranges) / sizeof(ranges[0]));
            const float ranged = engine.range_float(ranges[range][0], ranges[range][1]);
            unsigned rangeBits = 0;
            std::memcpy(&rangeBits, &ranged, sizeof(rangeBits));
            std::printf("%08x %08x %d %08x\n", word, bits, result, rangeBits);
        }
        for (unsigned i = 0; i < 625; ++i)
        {
            float values[3];
            values[0] = engine.signed_unit_float();
            values[1] = engine.angle_two_pi();
            values[2] = engine.signed_angle_pi();
            unsigned bits[3];
            std::memcpy(bits, values, sizeof(bits));
            std::printf("%08x %08x %08x\n", bits[0], bits[1], bits[2]);
        }
    }
    seed_shared(123);
    for (unsigned i = 0; i < 512; ++i)
    {
        const float ranged = random_float(-4.0f, 3.0f);
        const float unit = random_unit_float();
        const bool result = random_boolean(0.25f);
        unsigned rangeBits = 0;
        unsigned unitBits = 0;
        std::memcpy(&rangeBits, &ranged, sizeof(rangeBits));
        std::memcpy(&unitBits, &unit, sizeof(unitBits));
        std::printf("%08x %08x %d\n", rangeBits, unitBits, result);
    }
    return 0;
}
