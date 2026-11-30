#include "nif_index.hpp"
#include "test_support.hpp"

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
