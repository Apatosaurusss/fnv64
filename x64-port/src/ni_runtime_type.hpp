#pragma once

namespace fnv64
{
struct NiRuntimeType
{
    const char* name;
    const NiRuntimeType* base;

    // NiObject::IsKindOf compares descriptor identity while walking the base chain.
    constexpr bool is_kind_of(const NiRuntimeType* expected) const noexcept
    {
        for (auto* type = this; type; type = type->base)
            if (type == expected)
                return true;
        return false;
    }
};

inline constexpr NiRuntimeType niObjectType{"NiObject", nullptr};
inline constexpr NiRuntimeType niObjectNetType{"NiObjectNET", &niObjectType};
inline constexpr NiRuntimeType niAvObjectType{"NiAVObject", &niObjectNetType};
inline constexpr NiRuntimeType niNodeType{"NiNode", &niAvObjectType};
inline constexpr NiRuntimeType bsFadeNodeType{"BSFadeNode", &niNodeType};
inline constexpr NiRuntimeType niSwitchNodeType{"NiSwitchNode", &niNodeType};
inline constexpr NiRuntimeType niBillboardNodeType{"NiBillboardNode", &niNodeType};
inline constexpr NiRuntimeType niSortAdjustNodeType{"NiSortAdjustNode", &niNodeType};
inline constexpr NiRuntimeType niGeometryType{"NiGeometry", &niAvObjectType};
inline constexpr NiRuntimeType niTriBasedGeomType{"NiTriBasedGeom", &niGeometryType};
inline constexpr NiRuntimeType niTriShapeType{"NiTriShape", &niTriBasedGeomType};
}
