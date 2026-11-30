#include "nif_index.hpp"
#include "test_support.hpp"

#include <cstring>

TEST_CASE(nif_comp_spline_samples_signed_control_points_across_knot_spans)
{
    std::vector<std::uint8_t> bytes;
    const auto append = [&](std::uint32_t value, unsigned width = 4) {
        for (unsigned i = 0; i < width; ++i)
            bytes.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
    };
    const auto append_float = [&](float value) {
        std::uint32_t bits{};
        std::memcpy(&bits, &value, sizeof(bits));
        append(bits);
    };
    append_float(1);
    append_float(3);
    append(1); // Spline data
    append(2); // Basis
    for (const auto value : {0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 2.0f})
        append_float(value);
    const auto handleOffset = bytes.size();
    append(1); // Translation starts after the first compact scalar
    append(0xffff);
    append(0xffff);
    for (const auto value : {0.0f, 32767.0f, 0.0f, 0.0f, 0.0f, 0.0f})
        append_float(value);
    const auto dataOffset = bytes.size();
    append(1); // One unrelated float control point
    append_float(12);
    append(16);
    append(100, 2);
    for (const int x : {0, 4096, 12288, 20480, 24576})
    {
        append(static_cast<std::uint16_t>(x), 2);
        append(static_cast<std::uint16_t>(-x), 2);
        append(0, 2);
    }
    const auto basisOffset = bytes.size();
    append(5);
    NifIndex index;
    index.bethesdaVersion = 34;
    index.types = {"NiBSplineCompTransformInterpolator", "NiBSplineData", "NiBSplineBasisData"};
    index.blocks = {{0, static_cast<std::uint32_t>(dataOffset), 0},
                    {1, static_cast<std::uint32_t>(basisOffset - dataOffset), dataOffset},
                    {2, 4, basisOffset}};
    for (const auto time : {0.0f, 1.25f, 2.0f, 2.75f, 4.0f})
    {
        const auto sample = sample_nif_comp_transform(bytes, index, 0, time);
        CHECK(sample.error.empty());
        CHECK(sample.hasTranslation && sample.hasRotation && sample.hasScale);
        const auto expected = std::max(0.0f, std::min(2.0f, time - 1)) * 12288.0f;
        CHECK(std::abs(sample.translation[0] - expected) < 0.002f);
        CHECK(std::abs(sample.translation[1] + expected) < 0.002f);
        CHECK_EQ(sample.rotation[0], 1.0f);
        CHECK_EQ(sample.scale, 2.0f);
    }
    bytes[handleOffset] = 2;
    CHECK(!sample_nif_comp_transform(bytes, index, 0, 2).error.empty());
}

TEST_CASE(nif_sequence_resolves_target_names_across_independent_string_tables)
{
    constexpr std::uint32_t none = 0xffffffffu;
    std::vector<std::uint8_t> bytes;
    const auto append = [&](std::uint32_t value, unsigned width = 4) {
        for (unsigned i = 0; i < width; ++i)
            bytes.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
    };
    append(0); // Sequence name
    append(3); // Tracks
    append(0); // Growth
    for (const auto name : {1u, 2u, none})
    {
        append(none); // Interpolator
        append(none); // Controller
        append(12, 1); // Priority
        for (const auto id : {name, none, 3u, none, none})
            append(id);
    }
    append(0x3f800000u); // Weight
    append(none); // Text keys
    append(0); // Cycle type
    append(0x3f800000u); // Frequency
    append(0); // Start
    append(0x40000000u); // Stop
    append(none); // Manager
    append(1); // Accumulation root
    append(0, 2); // No notes

    NifIndex animation;
    animation.bethesdaVersion = 34;
    animation.types = {"NiControllerSequence"};
    animation.strings = {"Forward", "Bip01", "Duplicated", "NiTransformController"};
    animation.blocks = {{0, static_cast<std::uint32_t>(bytes.size()), 0}};
    const auto links = read_nif_animation_links(bytes, animation);
    CHECK(links.error.empty());
    CHECK_EQ(links.sequences.size(), 1u);
    const auto& sequence = links.sequences.front();
    CHECK_EQ(animation.string_at(sequence.name), std::string_view("Forward"));
    CHECK_EQ(sequence.stop, 2.0f);
    CHECK_EQ(sequence.frequency, 1.0f);
    CHECK_EQ(sequence.tracks.front().priority, 12u);
    CHECK_EQ(sequence.tracks.front().controllerType, 3u);

    NifIndex mesh;
    mesh.strings = {"Duplicated", "Bip01", "Duplicated"};
    NifSceneLinks scene;
    for (std::uint32_t i = 0; i < mesh.strings.size(); ++i)
    {
        scene.nodes.emplace_back(new NifSceneNode{});
        scene.nodes.back()->node = 10 + i;
        scene.nodes.back()->nameIndex = i;
    }
    const auto targets = resolve_nif_track_targets(sequence, animation, scene, mesh);
    CHECK_EQ(targets.size(), 3u);
    CHECK(targets[0].status == NifTargetStatus::matched);
    CHECK_EQ(targets[0].block, 11u);
    CHECK(targets[1].status == NifTargetStatus::ambiguous);
    CHECK(targets[2].status == NifTargetStatus::missing);
}

TEST_CASE(nif_cpu_skinning_blends_in_skin_space_and_normalizes_normals)
{
    const std::array<float, 9> identity{1, 0, 0, 0, 1, 0, 0, 0, 1};
    const std::array<float, 9> turn{0, -1, 0, 1, 0, 0, 0, 0, 1};
    NifSceneLinks scene;
    scene.roots.push_back(0);
    for (std::uint32_t id = 0; id < 3; ++id)
    {
        scene.nodes.emplace_back(new NifSceneNode{});
        scene.nodes.back()->node = id;
    }
    scene.nodes[0]->children = {1, 2};
    scene.nodes[0]->local = {{10, 5, 0}, turn, 2};
    scene.nodes[1]->local = {{3, 0, 0}, turn, 2};
    scene.nodes[2]->local = {{1, 0, 0}, identity, 1};
    NifSkin skin{};
    skin.skeletonRoot = 0;
    skin.bindTransform = {{-1, 0, 0}, identity, 1};
    skin.bones.resize(2);
    skin.bones[0].nodeBlock = 1;
    skin.bones[0].bindTransform = {{-1, 0, 0}, identity, 1};
    skin.bones[1].nodeBlock = 2;
    skin.bones[1].bindTransform = {{0, 0, 0}, identity, 1};
    for (auto& bone : skin.bones)
        bone.weights = {{0, 0.5f}};

    NifTriShapeData geometry;
    geometry.vertices = {{2, 0, 0}, {0, 3, 0}};
    geometry.normals = {{1, 0, 0}, {0, 0, 1}};
    const auto mesh = deform_nif_skin(scene, geometry, skin);
    CHECK(mesh.error.empty());
    CHECK_EQ(mesh.vertices.size(), 2u);
    CHECK_EQ(mesh.weightedVertexCount, 1u);
    CHECK_EQ(mesh.vertices[0].x, 2.0f);
    CHECK_EQ(mesh.vertices[0].y, 1.0f);
    CHECK_EQ(mesh.vertices[1].y, 3.0f);
    CHECK_EQ(mesh.normals[1].z, 1.0f);
    CHECK_EQ(mesh.normals[0].x, mesh.normals[0].y);
    CHECK(std::abs(mesh.normals[0].x - 0.70710678f) < 1e-6f);

    skin.bones[1].weights[0].vertex = 2;
    CHECK(!deform_nif_skin(scene, geometry, skin).error.empty());

    for (auto& bone : skin.bones)
        bone.weights.clear();
    skin.partitions.resize(2);
    auto& palette = skin.partitions[0];
    palette.vertexCount = 1;
    palette.weightsPerVertex = 2;
    palette.vertexMap = {0};
    palette.bones = {1, 0};
    palette.weights = {0.5f, 0.5f};
    palette.boneIndices = {1, 0};
    auto& implicit = skin.partitions[1];
    implicit.vertexCount = 1;
    implicit.weightsPerVertex = 1;
    implicit.vertexMap = {0};
    implicit.bones = {1};
    implicit.weights = {1.0f};
    const auto partitioned = deform_nif_skin_partitions(scene, geometry, skin);
    CHECK(partitioned.error.empty());
    CHECK_EQ(partitioned.weightedVertexCount, 2u);
    CHECK_EQ(partitioned.sourceVertices[0], 0u);
    CHECK_EQ(partitioned.sourceVertices[1], 0u);
    CHECK_EQ(partitioned.vertices[0].y, 1.0f);
    CHECK_EQ(partitioned.vertices[1].y, 0.0f);
    CHECK_EQ(partitioned.normals[0].x, mesh.normals[0].x);
    CHECK_EQ(partitioned.normals[0].y, mesh.normals[0].y);
    CHECK_EQ(partitioned.normals[1].x, 1.0f);
    palette.boneIndices[0] = 2;
    CHECK(!deform_nif_skin_partitions(scene, geometry, skin).error.empty());
}

TEST_CASE(nif_skin_links_bones_to_bind_data_and_validates_vertex_weights)
{
    std::vector<std::uint8_t> bytes;
    const auto append = [&](std::uint32_t value, unsigned width) {
        for (unsigned i = 0; i < width; ++i)
            bytes.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
    };
    append(1, 4); // Skin data
    append(0xffffffffu, 4); // No skin partition
    append(2, 4); // Skeleton root
    append(1, 4); // One bone
    append(2, 4); // Bone node
    const auto partOffset = bytes.size();
    append(1, 4);
    append(0x0101, 2);
    append(3, 2);
    const auto skinOffset = bytes.size();
    bytes.resize(bytes.size() + 48, 0);
    append(0x3f800000u, 4); // Skin bind scale
    const auto boneCountOffset = bytes.size();
    append(1, 4);
    append(1, 1); // Weights stored in skin data
    bytes.resize(bytes.size() + 36, 0);
    append(0x40000000u, 4); // Bone bind X translation
    bytes.resize(bytes.size() + 28, 0); // Remaining transform and bone bounds
    append(1, 2);
    const auto weightOffset = bytes.size();
    append(2, 2);
    append(0x3f000000u, 4); // Weight 0.5

    NifIndex index;
    index.bethesdaVersion = 34;
    index.types = {"BSDismemberSkinInstance", "NiSkinData", "NiNode"};
    index.blocks = {{0, static_cast<std::uint32_t>(skinOffset), 0},
                    {1, static_cast<std::uint32_t>(bytes.size() - skinOffset), skinOffset},
                    {2, 0, bytes.size()}};
    const auto skin = read_nif_skin(bytes, index, 0, 3);
    CHECK(skin.error.empty());
    CHECK_EQ(skin.skeletonRoot, 2u);
    CHECK_EQ(skin.bindTransform.scale, 1.0f);
    CHECK_EQ(skin.bones.size(), 1u);
    CHECK_EQ(skin.bones[0].nodeBlock, 2u);
    CHECK_EQ(skin.bones[0].bindTransform.translation[0], 2.0f);
    CHECK_EQ(skin.bones[0].weights.size(), 1u);
    CHECK_EQ(skin.bones[0].weights[0].vertex, 2u);
    CHECK_EQ(skin.bones[0].weights[0].weight, 0.5f);
    CHECK_EQ(skin.bodyParts.size(), 1u);
    CHECK_EQ(skin.bodyParts[0].flags, 0x0101u);
    CHECK_EQ(skin.bodyParts[0].bodyPart, 3u);

    bytes[weightOffset] = 3;
    CHECK(!read_nif_skin(bytes, index, 0, 3).error.empty());
    bytes[weightOffset] = 2;
    bytes[boneCountOffset] = 2;
    CHECK(!read_nif_skin(bytes, index, 0, 3).error.empty());
    bytes[boneCountOffset] = 1;
    index.types[0] = "NiSkinInstance";
    index.blocks[0].size = static_cast<std::uint32_t>(partOffset);
    const auto plain = read_nif_skin(bytes, index, 0, 3);
    CHECK(plain.error.empty());
    CHECK(plain.bodyParts.empty());

    // Add a partition containing one strip and one influence per vertex.
    bytes[4] = 3;
    bytes[5] = bytes[6] = bytes[7] = 0;
    const auto partitionOffset = bytes.size();
    append(1, 4);
    for (const auto count : {3, 1, 1, 1, 1})
        append(count, 2); // Vertices, triangles, bones, strips, influences
    append(0, 2); // Bone 0 in the skin instance
    append(1, 1); // Vertex map present
    for (const auto vertex : {2, 0, 1})
        append(vertex, 2);
    append(1, 1); // Weights present
    for (int i = 0; i < 3; ++i)
        append(0x3f800000u, 4);
    append(3, 2); // Strip length
    append(1, 1); // Faces present
    for (const auto vertex : {0, 1, 2})
        append(vertex, 2);
    append(1, 1); // Bone palette indices present
    append(0, 3);
    index.types.emplace_back("NiSkinPartition");
    index.blocks.push_back({3, static_cast<std::uint32_t>(bytes.size() - partitionOffset), partitionOffset});
    const auto partitioned = read_nif_skin(bytes, index, 0, 3);
    CHECK(partitioned.error.empty());
    CHECK_EQ(partitioned.partitions.size(), 1u);
    const auto& part = partitioned.partitions.front();
    CHECK_EQ(part.vertexMap.front(), 2u);
    CHECK_EQ(part.weights.back(), 1.0f);
    CHECK_EQ(part.stripLengths.front(), 3u);
    CHECK_EQ(part.faces.back(), 2u);
    CHECK_EQ(part.boneIndices.size(), 3u);

    bytes.back() = 1;
    CHECK(!read_nif_skin(bytes, index, 0, 3).error.empty());
    bytes.back() = 0;
    --index.blocks.back().size;
    CHECK(!read_nif_skin(bytes, index, 0, 3).error.empty());
}

TEST_CASE(nif_tri_shape_data_reads_fixed_width_geometry_and_checks_indices)
{
    std::vector<std::uint8_t> bytes;
    const auto append = [&](std::uint32_t value, unsigned width) {
        for (unsigned i = 0; i < width; ++i)
            bytes.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
    };
    append(0, 4); // Group ID
    append(3, 2); // Vertex count
    append(0, 2); // Keep and compress flags
    append(1, 1); // Vertex array present
    for (const auto bits : {0x3f800000u, 0u, 0u, 0u, 0x40000000u, 0u, 0u, 0u, 0x40400000u})
        append(bits, 4);
    append(0, 2); // No UV set or tangent space
    append(0, 1); // No normals
    for (unsigned i = 0; i < 3; ++i)
        append(0, 4);
    append(0x40800000, 4); // Radius 4
    append(0, 1); // No vertex colors
    append(0, 2); // Consistency
    append(0xffffffffu, 4); // No additional geometry block
    append(1, 2); // One triangle
    append(3, 4); // Three indices
    append(1, 1); // Indices present
    const auto faceOffset = bytes.size();
    append(0, 2);
    append(2, 2);
    append(1, 2);
    append(1, 2); // One shared-normal group
    append(2, 2);
    append(0, 2);
    append(2, 2);

    NifIndex index;
    index.bethesdaVersion = 34;
    index.types = {"NiTriShapeData"};
    index.blocks = {{0, static_cast<std::uint32_t>(bytes.size()), 0}};
    const auto geometry = read_nif_tri_shape_data(bytes, index, 0);
    CHECK(geometry.error.empty());
    CHECK_EQ(geometry.vertices.size(), 3u);
    CHECK_EQ(geometry.vertices[0].x, 1.0f);
    CHECK_EQ(geometry.vertices[1].y, 2.0f);
    CHECK_EQ(geometry.vertices[2].z, 3.0f);
    CHECK_EQ(geometry.boundRadius, 4.0f);
    CHECK_EQ(geometry.triangles.size(), 1u);
    CHECK_EQ(geometry.triangles[0][1], 2u);
    CHECK_EQ(geometry.sharedNormals.size(), 1u);
    CHECK_EQ(geometry.sharedNormals[0][1], 2u);

    bytes[faceOffset] = 3;
    CHECK(!read_nif_tri_shape_data(bytes, index, 0).error.empty());
    bytes[faceOffset] = 0;
    --index.blocks.front().size;
    CHECK(!read_nif_tri_shape_data(bytes, index, 0).error.empty());
}

TEST_CASE(nif_tri_shape_reads_disk_links_and_inherits_parent_transform)
{
    std::vector<std::uint8_t> bytes(93, 0);
    for (const auto offset : {0, 8, 72, 80})
        for (int i = 0; i < 4; ++i)
            bytes[offset + i] = 0xff;
    // Block 1 is the model link, followed by null skin and an empty material table.
    bytes[76] = 1;
    NifIndex index;
    index.bethesdaVersion = 34;
    index.types = {"NiTriShape", "NiTriShapeData", "NiNode"};
    index.blocks = {{0, 93, 0}, {1, 0, 93}};
    auto scene = read_nif_node_links(bytes, index);
    CHECK(scene.error.empty());
    CHECK_EQ(scene.shapes.size(), 1u);
    auto& shape = *scene.shapes.front();
    CHECK(shape.runtime_type().is_kind_of(&fnv64::niAvObjectType));
    CHECK(!shape.runtime_type().is_kind_of(&fnv64::niNodeType));
    CHECK_EQ(shape.dataBlock, 1u);
    CHECK_EQ(shape.skinBlock, 0xffffffffu);

    shape.local = {{2, 0, 0}, {1, 0, 0, 0, 1, 0, 0, 0, 1}, 1};
    scene.nodes.emplace_back(new NifSceneNode{});
    auto& parent = *scene.nodes.back();
    parent.node = 2;
    parent.local = {{10, 0, 0}, {1, 0, 0, 0, 1, 0, 0, 0, 1}, 3};
    parent.children.push_back(0);
    scene.roots.push_back(2);
    const auto world = nif_node_world_transform(scene, 0);
    CHECK(world.error.empty());
    CHECK(world.rooted);
    CHECK_EQ(world.transform.translation[0], 16.0f);

    bytes[76] = 2;
    CHECK(!read_nif_node_links(bytes, index).error.empty());
    bytes[76] = 1;
    --index.blocks.front().size;
    CHECK(!read_nif_node_links(bytes, index).error.empty());
}

TEST_CASE(nif_sort_node_normalizes_mode_like_reference)
{
    std::vector<std::uint8_t> bytes(88, 0);
    for (const auto offset : {0, 8, 72})
        for (int i = 0; i < 4; ++i)
            bytes[offset + i] = 0xff;
    NifIndex index;
    index.bethesdaVersion = 34;
    index.types = {"NiSortAdjustNode"};
    index.blocks = {{0, 88, 0}};
    for (const auto mode : {0, 1, 2, 255})
    {
        bytes[84] = static_cast<std::uint8_t>(mode);
        const auto scene = read_nif_node_links(bytes, index);
        CHECK(scene.error.empty());
        CHECK_EQ(scene.nodes.size(), 1u);
        const auto* node = dynamic_cast<const NifSortAdjustNode*>(&*scene.nodes.front());
        CHECK(node != nullptr);
        CHECK_EQ(node->sortingMode, mode < 2 ? mode : 0);
    }
}

TEST_CASE(nif_switch_node_loads_typed_flags_and_signed_child)
{
    std::vector<std::uint8_t> bytes(90, 0);
    for (const auto offset : {0, 8, 72, 86})
        for (int i = 0; i < 4; ++i)
            bytes[offset + i] = 0xff;
    bytes[84] = 0x04;
    NifIndex index;
    index.bethesdaVersion = 34;
    index.types = {"NiSwitchNode"};
    index.blocks = {{0, 90, 0}};
    index.roots = {0};
    const auto scene = read_nif_node_links(bytes, index);
    CHECK(scene.error.empty());
    CHECK_EQ(scene.nodes.size(), 1u);
    const auto* node = dynamic_cast<const NifSwitchNode*>(&*scene.nodes.front());
    CHECK(node != nullptr);
    CHECK(node->runtime_type().is_kind_of(&fnv64::niNodeType));
    CHECK_EQ(node->switchFlags, 6u);
    CHECK_EQ(node->activeChild, -1);
    bytes.pop_back();
    index.blocks.front().size = static_cast<std::uint32_t>(bytes.size());
    CHECK(!read_nif_node_links(bytes, index).error.empty());
}

TEST_CASE(native_nif_runtime_types_compare_descriptor_identity)
{
    const NifSceneNode node{};
    const auto& type = node.runtime_type();
    const fnv64::NiRuntimeType duplicate{"NiNode", nullptr};
    CHECK(type.is_kind_of(&fnv64::niNodeType));
    CHECK(type.is_kind_of(&fnv64::niAvObjectType));
    CHECK(type.is_kind_of(&fnv64::niObjectNetType));
    CHECK(type.is_kind_of(&fnv64::niObjectType));
    CHECK(!type.is_kind_of(&duplicate));
    CHECK(!type.is_kind_of(nullptr));
}

TEST_CASE(nif_world_transform_survives_scratch_growth)
{
    constexpr std::uint32_t nodeCount = 65;
    NifSceneLinks scene;
    scene.nodes.reserve(nodeCount);
    scene.roots.push_back(0);
    for (std::uint32_t i = 0; i < nodeCount; ++i)
    {
        scene.nodes.emplace_back(i == 0 ? new NifFadeNode{} : new NifSceneNode{});
        auto& node = *scene.nodes.back();
        node.node = i;
        node.local = {{1, 0, 0}, {1, 0, 0, 0, 1, 0, 0, 0, 1}, 1};
        if (i + 1 < nodeCount)
            node.children.push_back(i + 1);
    }
    scene.nodes[0]->local = {{10, 0, 0}, {0, -1, 0, 1, 0, 0, 0, 0, 1}, 2};
    scene.nodes[1]->flags = 1u << 9;
    const auto world = nif_node_world_transform(scene, nodeCount - 1);
    CHECK(world.error.empty());
    CHECK(world.rooted);
    CHECK_EQ(world.transform.translation[0], 10.0f);
    CHECK_EQ(world.transform.translation[1], 126.0f);
    CHECK_EQ(world.transform.translation[2], 0.0f);
    CHECK_EQ(world.transform.scale, 2.0f);
    CHECK(world.transform.rotation == scene.nodes[0]->local.rotation);

    scene.nodes.back()->children.push_back(0);
    const auto cycle = nif_node_world_transform(scene, nodeCount - 1);
    CHECK_EQ(cycle.error, std::string("Cycle in node child links"));

    const auto retained = scene.nodes.back();
    scene.nodes.clear();
    CHECK_EQ(retained->node, nodeCount - 1);
    CHECK_EQ(retained->GetRefCount(), 1u);
}
