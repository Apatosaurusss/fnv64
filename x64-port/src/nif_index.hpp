#pragma once

#include "ni_pointer.hpp"
#include "ni_ref_object.hpp"
#include "ni_runtime_type.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

struct NifBlock
{
    std::uint16_t typeIndex;
    std::uint32_t size;
    std::size_t offset;
};

struct NifIndex
{
    std::uint32_t bethesdaVersion = 0;
    std::uint32_t stringCount = 0;
    std::vector<std::string> types;
    std::vector<NifBlock> blocks;
    std::vector<std::uint32_t> roots;
    std::string error;
};

NifIndex index_nif(const std::vector<std::uint8_t>& bytes);

struct NifLocalTransform
{
    std::array<float, 3> translation;
    std::array<float, 9> rotation;
    float scale;
};

struct NifSceneNode : public fnv64::NiRefObject
{
    virtual const fnv64::NiRuntimeType& runtime_type() const noexcept { return fnv64::niNodeType; }

    std::uint32_t node;
    std::uint32_t nameIndex;
    std::uint32_t flags;
    NifLocalTransform local;
    std::uint32_t controller;
    std::uint32_t collision;
    std::vector<std::uint32_t> children;
};

struct NifFadeNode final : NifSceneNode
{
    const fnv64::NiRuntimeType& runtime_type() const noexcept override { return fnv64::bsFadeNodeType; }
};

struct NifSwitchNode final : NifSceneNode
{
    std::uint16_t switchFlags = 0;
    std::int32_t activeChild = -1;
    const fnv64::NiRuntimeType& runtime_type() const noexcept override { return fnv64::niSwitchNodeType; }
};

struct NifSceneLinks
{
    std::vector<NiPointer<NifSceneNode>> nodes;
    std::string error;
    std::vector<std::uint32_t> roots;
};

struct NifWorldTransform
{
    NifLocalTransform transform{};
    std::string error;
    bool rooted = true;
};

// Inspect supported NiNode subclasses in Bethesda stream versions 28 through 34.
NifSceneLinks read_nif_node_links(const std::vector<std::uint8_t>& bytes, const NifIndex& index);
NifWorldTransform nif_node_world_transform(const NifSceneLinks& scene, std::uint32_t node);

struct NifAnimationTrack
{
    std::uint32_t interpolator;
    std::uint32_t controller;
    std::uint8_t priority;
    std::array<std::uint32_t, 5> targetStrings;
};

struct NifSequenceLinks
{
    std::uint32_t block;
    std::uint32_t textKeys;
    std::uint32_t manager;
    std::vector<NifAnimationTrack> tracks;
};

struct NifAnimationLinks
{
    std::vector<NifSequenceLinks> sequences;
    std::string error;
};

NifAnimationLinks read_nif_animation_links(const std::vector<std::uint8_t>& bytes, const NifIndex& index);
