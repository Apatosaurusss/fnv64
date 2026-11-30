#pragma once

#include "ni_pointer.hpp"
#include "ni_ref_object.hpp"
#include "ni_runtime_type.hpp"
#include "point3.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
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
    std::vector<std::string> strings;
    std::vector<std::string> types;
    std::vector<NifBlock> blocks;
    std::vector<std::uint32_t> roots;
    std::string error;
    std::string_view string_at(std::uint32_t id) const noexcept;
};

NifIndex index_nif(const std::vector<std::uint8_t>& bytes);

struct NifLocalTransform
{
    std::array<float, 3> translation;
    std::array<float, 9> rotation;
    float scale;
};

struct NifSceneObject : public fnv64::NiRefObject
{
    virtual const fnv64::NiRuntimeType& runtime_type() const noexcept = 0;

    std::uint32_t node;
    std::uint32_t nameIndex;
    std::uint32_t flags;
    NifLocalTransform local;
    std::uint32_t controller;
    std::uint32_t collision;
};

struct NifSceneNode : NifSceneObject
{
    std::vector<std::uint32_t> children;
    const fnv64::NiRuntimeType& runtime_type() const noexcept override { return fnv64::niNodeType; }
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

struct NifBillboardNode final : NifSceneNode
{
    std::uint16_t billboardFlags = 0;
    const fnv64::NiRuntimeType& runtime_type() const noexcept override { return fnv64::niBillboardNodeType; }
};

struct NifSortAdjustNode final : NifSceneNode
{
    std::int32_t sortingMode = 0;
    const fnv64::NiRuntimeType& runtime_type() const noexcept override { return fnv64::niSortAdjustNodeType; }
};

struct NifTriShape final : NifSceneObject
{
    std::uint32_t dataBlock = 0xffffffffu;
    std::uint32_t skinBlock = 0xffffffffu;
    const fnv64::NiRuntimeType& runtime_type() const noexcept override { return fnv64::niTriShapeType; }
};

struct NifSceneLinks
{
    const NifSceneObject* find(std::uint32_t block) const noexcept;

    std::vector<NiPointer<NifSceneNode>> nodes;
    std::string error;
    std::vector<std::uint32_t> roots;
    std::vector<NiPointer<NifTriShape>> shapes;
};

struct NifWorldTransform
{
    NifLocalTransform transform{};
    std::string error;
    bool rooted = true;
};

// Inspect supported nodes and geometry in Bethesda stream versions 28 through 34.
NifSceneLinks read_nif_node_links(const std::vector<std::uint8_t>& bytes, const NifIndex& index);
NifWorldTransform nif_node_world_transform(const NifSceneLinks& scene, std::uint32_t node);

struct NifTriShapeData
{
    std::string error;
    std::uint32_t vertexCount = 0;
    std::vector<Point3> vertices;
    std::vector<Point3> normals;
    std::vector<Point3> tangents;
    std::vector<Point3> bitangents;
    std::vector<std::array<float, 4>> colors;
    std::vector<std::array<float, 2>> uv;
    std::vector<std::array<std::uint16_t, 3>> triangles;
    std::vector<std::vector<std::uint16_t>> sharedNormals;
    Point3 boundCenter;
    float boundRadius = 0;
};

NifTriShapeData read_nif_tri_shape_data(const std::vector<std::uint8_t>& bytes,
    const NifIndex& index, std::uint32_t blockId);

struct NifSkinWeight
{
    std::uint16_t vertex;
    float weight;
};

struct NifSkinBone
{
    std::uint32_t nodeBlock;
    NifLocalTransform bindTransform;
    Point3 boundCenter;
    float boundRadius;
    std::vector<NifSkinWeight> weights;
};

struct NifSkinBodyPart
{
    std::uint16_t flags;
    std::uint16_t bodyPart;
};

struct NifSkinPartition
{
    std::uint32_t vertexCount = 0;
    std::uint32_t triangleCount = 0;
    std::uint32_t weightsPerVertex = 0;
    std::vector<std::uint16_t> bones;
    std::vector<std::uint16_t> vertexMap;
    std::vector<float> weights;
    std::vector<std::uint16_t> stripLengths;
    // Flat index list. A nonempty strip table gives the range of each strip.
    std::vector<std::uint16_t> faces;
    std::vector<std::uint8_t> boneIndices;
};

struct NifSkin
{
    std::string error;
    std::uint32_t dataBlock;
    std::uint32_t partitionBlock;
    std::uint32_t skeletonRoot;
    NifLocalTransform bindTransform;
    std::vector<NifSkinBone> bones;
    std::vector<NifSkinBodyPart> bodyParts;
    std::vector<NifSkinPartition> partitions;
};

NifSkin read_nif_skin(const std::vector<std::uint8_t>& bytes, const NifIndex& index,
    std::uint32_t blockId, std::uint32_t vertexCount);

struct NifDeformedMesh
{
    std::string error;
    std::vector<Point3> vertices;
    std::vector<Point3> normals;
    std::size_t weightedVertexCount = 0;
    // Partition output keeps a separate vertex for each partition occurrence.
    std::vector<std::uint16_t> sourceVertices;
};

// Deform to skin-local coordinates using the current scene transforms and NiSkinData weights.
NifDeformedMesh deform_nif_skin(const NifSceneLinks& scene, const NifTriShapeData& geometry, const NifSkin& skin);
NifDeformedMesh deform_nif_skin_partitions(const NifSceneLinks& scene, const NifTriShapeData& geometry,
    const NifSkin& skin);

struct NifAnimationTrack
{
    std::uint32_t interpolator;
    std::uint32_t controller;
    std::uint8_t priority;
    std::uint32_t nodeName;
    std::uint32_t propertyType;
    std::uint32_t controllerType;
    std::uint32_t controllerId;
    std::uint32_t interpolatorId;
};

struct NifSequenceLinks
{
    std::uint32_t block;
    std::uint32_t textKeys;
    std::uint32_t manager;
    std::uint32_t name;
    float weight;
    std::uint32_t cycle;
    float frequency;
    float start;
    float stop;
    std::uint32_t accumulationRoot;
    std::vector<NifAnimationTrack> tracks;
};

struct NifAnimationLinks
{
    std::vector<NifSequenceLinks> sequences;
    std::string error;
};

NifAnimationLinks read_nif_animation_links(const std::vector<std::uint8_t>& bytes, const NifIndex& index);

enum class NifTargetStatus { missing, matched, ambiguous };
struct NifTrackTarget
{
    NifTargetStatus status = NifTargetStatus::missing;
    std::uint32_t block = 0xffffffffu;
};

std::vector<NifTrackTarget> resolve_nif_track_targets(const NifSequenceLinks& sequence, const NifIndex& animation,
    const NifSceneLinks& scene, const NifIndex& mesh);

struct NifSplineSample
{
    std::string error;
    std::array<float, 3> translation{};
    std::array<float, 4> rotation{};
    float scale = 0;
    bool hasTranslation = false;
    bool hasRotation = false;
    bool hasScale = false;
};

NifSplineSample sample_nif_comp_transform(const std::vector<std::uint8_t>& bytes, const NifIndex& index,
    std::uint32_t block, float time);
