#include "nif_index.hpp"
#include "scrap_array.hpp"
#include <optional>

#include <cstring>
#include <algorithm>
#include <limits>
#include <string_view>
#include <unordered_map>
#include <utility>

namespace
{
constexpr std::uint32_t nullLink = 0xffffffff;

class Cursor
{
public:
    explicit Cursor(const std::vector<std::uint8_t>& bytes) : Cursor(bytes, 0, bytes.size()) {}
    Cursor(const std::vector<std::uint8_t>& bytes, std::size_t begin, std::size_t end)
        : bytes_(bytes), position_(begin), end_(end) {}

    std::size_t position() const { return position_; }
    std::size_t remaining() const { return end_ - position_; }

    bool skip(std::size_t count)
    {
        if (count > remaining())
            return false;
        position_ += count;
        return true;
    }

    bool number(unsigned width, std::uint32_t& value)
    {
        const auto start = position_;
        if (!skip(width))
            return false;
        value = 0;
        for (unsigned i = 0; i < width; ++i)
            value |= static_cast<std::uint32_t>(bytes_[start + i]) << (8 * i);
        return true;
    }

    bool float32(float& value)
    {
        static_assert(sizeof(float) == sizeof(std::uint32_t) && std::numeric_limits<float>::is_iec559);
        std::uint32_t bits{};
        if (!number(4, bits))
            return false;
        std::memcpy(&value, &bits, sizeof(value));
        return true;
    }

    bool sized_string(std::string* out)
    {
        std::uint32_t size{};
        if (!number(4, size))
            return false;
        const auto start = position_;
        if (!skip(size))
            return false;
        if (out)
            out->assign(reinterpret_cast<const char*>(bytes_.data() + start), size);
        return true;
    }

private:
    const std::vector<std::uint8_t>& bytes_;
    std::size_t position_;
    std::size_t end_;
};

NifIndex fail(const char* error)
{
    NifIndex result;
    result.error = error;
    return result;
}
}

NifIndex index_nif(const std::vector<std::uint8_t>& bytes)
{
    constexpr std::string_view signature = "Gamebryo File Format, Version 20.2.0.7\n";
    constexpr std::uint32_t maximumEntries = 1u << 20;
    if (bytes.size() < signature.size() ||
        std::string_view(reinterpret_cast<const char*>(bytes.data()), signature.size()) != signature)
        return fail("Unsupported or truncated Gamebryo signature");

    Cursor cursor(bytes);
    cursor.skip(signature.size());
    std::uint32_t version{}, endian{}, userVersion{}, blockCount{};
    NifIndex result;
    if (!cursor.number(4, version) || !cursor.number(1, endian) ||
        !cursor.number(4, userVersion) || !cursor.number(4, blockCount) ||
        !cursor.number(4, result.bethesdaVersion))
        return fail("Truncated Gamebryo header");
    if (version != 0x14020007 || endian != 1 || userVersion != 11 ||
        result.bethesdaVersion < 21 || result.bethesdaVersion >= 103)
        return fail("Unsupported Gamebryo header layout");
    for (unsigned i = 0; i < 3; ++i)
    {
        std::uint32_t size{};
        if (!cursor.number(1, size) || !cursor.skip(size))
            return fail("Truncated export metadata");
    }

    std::uint32_t typeCount{};
    if (!cursor.number(2, typeCount) || typeCount > cursor.remaining() / 4)
        return fail("Invalid block type table length");
    result.types.resize(typeCount);
    for (auto& name : result.types)
        if (!cursor.sized_string(&name) || name.empty())
            return fail("Invalid block type name");

    if (blockCount > maximumEntries || blockCount > cursor.remaining() / 6)
        return fail("Invalid block table length");
    result.blocks.resize(blockCount);
    for (auto& block : result.blocks)
    {
        std::uint32_t type{};
        if (!cursor.number(2, type) || type >= typeCount)
            return fail("Invalid block type index");
        block.typeIndex = static_cast<std::uint16_t>(type);
    }
    for (auto& block : result.blocks)
        if (!cursor.number(4, block.size))
            return fail("Truncated block size table");

    std::uint32_t maxStringSize{}, groupCount{};
    if (!cursor.number(4, result.stringCount) || !cursor.number(4, maxStringSize) ||
        result.stringCount > maximumEntries || result.stringCount > cursor.remaining() / 4)
        return fail("Invalid string table length");
    for (std::uint32_t i = 0; i < result.stringCount; ++i)
    {
        std::uint32_t size{};
        if (!cursor.number(4, size) || size > maxStringSize || !cursor.skip(size))
            return fail("Invalid string size");
    }
    if (!cursor.number(4, groupCount) || groupCount > cursor.remaining() / 4 ||
        !cursor.skip(static_cast<std::size_t>(groupCount) * 4))
        return fail("Invalid group table length");

    for (auto& block : result.blocks)
    {
        block.offset = cursor.position();
        if (!cursor.skip(block.size))
            return fail("Block data extends beyond the asset");
    }

    std::uint32_t rootCount{};
    if (!cursor.number(4, rootCount) || rootCount > maximumEntries || rootCount > cursor.remaining() / 4)
        return fail("Invalid root table length");
    result.roots.resize(rootCount);
    for (auto& root : result.roots)
        if (!cursor.number(4, root) || (root != 0xffffffff && root >= blockCount))
            return fail("Invalid root block index");
    return result;
}

NifSceneLinks read_nif_node_links(const std::vector<std::uint8_t>& bytes, const NifIndex& index)
{
    if (!index.error.empty())
        return {{}, index.error};
    if (index.bethesdaVersion < 28 || index.bethesdaVersion > 34)
        return {{}, "Unsupported NiNode layout"};

    NifSceneLinks result;
    result.roots = index.roots;
    for (std::size_t i = 0; i < index.blocks.size(); ++i)
    {
        const auto& block = index.blocks[i];
        if (block.typeIndex >= index.types.size())
            return {{}, "Invalid node block type"};
        const auto& type = index.types[block.typeIndex];
        const bool fadeNode = type == fnv64::bsFadeNodeType.name;
        const bool switchNode = type == fnv64::niSwitchNodeType.name;
        if (!fadeNode && !switchNode && type != fnv64::niNodeType.name)
            continue;
        if (block.offset > bytes.size() || block.size > bytes.size() - block.offset)
            return {{}, "Node block lies outside the asset"};

        Cursor cursor(bytes, block.offset, block.offset + block.size);
        const auto read_link = [&](std::uint32_t& link) {
            return cursor.number(4, link) && (link == nullLink || link < index.blocks.size());
        };
        const auto read_links = [&](std::vector<std::uint32_t>* links) {
            std::uint32_t count{};
            if (!cursor.number(4, count) || count > cursor.remaining() / 4)
                return false;
            for (std::uint32_t n = 0; n < count; ++n)
            {
                std::uint32_t link{};
                if (!read_link(link))
                    return false;
                if (links)
                    links->push_back(link);
            }
            return true;
        };

        // BSFadeNode::LoadBinary (0x00b4dee0) delegates to NiNode with no additional fields.
        NiPointer<NifSceneNode> owner;
        if (switchNode)
            owner = new NifSwitchNode{};
        else if (fadeNode)
            owner = new NifFadeNode{};
        else
            owner = new NifSceneNode{};
        auto& node = *owner;
        node.node = static_cast<std::uint32_t>(i);
        if (!cursor.number(4, node.nameIndex) ||
            (node.nameIndex != nullLink && node.nameIndex >= index.stringCount) ||
            !read_links(nullptr) || !read_link(node.controller) || !cursor.number(4, node.flags))
            return {{}, "Invalid NiNode name, flags or controller in block " + std::to_string(i)};

        for (auto& component : node.local.translation)
            if (!cursor.float32(component))
                return {{}, "Truncated NiNode translation in block " + std::to_string(i)};
        for (auto& component : node.local.rotation)
            if (!cursor.float32(component))
                return {{}, "Truncated NiNode rotation in block " + std::to_string(i)};
        if (!cursor.float32(node.local.scale) || !read_links(nullptr) || !read_link(node.collision) ||
            !read_links(&node.children) || !read_links(nullptr))
            return {{}, "Invalid NiNode links or field lengths in block " + std::to_string(i)};
        if (switchNode)
        {
            // NiSwitchNode::LoadBinary (0x00a94570), for modern stream versions.
            std::uint32_t flags{}, active{};
            if (!cursor.number(2, flags) || !cursor.number(4, active))
                return {{}, "Truncated NiSwitchNode fields in block " + std::to_string(i)};
            auto& derived = static_cast<NifSwitchNode&>(node);
            derived.switchFlags = static_cast<std::uint16_t>(flags | 2u);
            std::memcpy(&derived.activeChild, &active, sizeof(active));
        }
        if (cursor.remaining() != 0)
            return {{}, "Unexpected node fields in block " + std::to_string(i)};
        result.nodes.push_back(owner);
    }
    return result;
}

NifWorldTransform nif_node_world_transform(const NifSceneLinks& scene, std::uint32_t wanted)
{
    if (!scene.error.empty())
        return {{}, scene.error};
    const auto find_node = [&scene](std::uint32_t id) -> const NifSceneNode* {
        for (const auto& node : scene.nodes)
            if (node->node == id)
                return &*node;
        return nullptr;
    };
    const auto* current = find_node(wanted);
    if (!current)
        return {{}, "World transform requires a supported node block"};

    struct Parent
    {
        const NifSceneNode* node = nullptr;
        bool ambiguous = false;
    };
    std::unordered_map<std::uint32_t, Parent> parents;
    for (const auto& owner : scene.nodes)
    {
        const auto& candidate = *owner;
        for (const auto child : candidate.children)
        {
            if (child == nullLink)
                continue;
            auto& parent = parents[child];
            if (!parent.node)
                parent.node = &candidate;
            else if (parent.node != &candidate)
                parent.ambiguous = true;
        }
    }

    std::optional<PageScratch> largeChainHeap;
    if (scene.nodes.size() > 256 * 1024)
        largeChainHeap.emplace(32 * 1024 * 1024);
    ScrapPointerArray<const NifSceneNode*> chain(largeChainHeap ? *largeChainHeap : thread_scrap_heap());
    while (current)
    {
        if (chain.size() == scene.nodes.size())
            return {{}, "Cycle in node child links"};
        if (!chain.push_back(current))
            return {{}, "NiNode parent chain exceeds available scratch storage"};
        const auto parent = parents.find(current->node);
        if (parent == parents.end())
            break;
        if (parent->second.ambiguous)
            return {{}, "Node has multiple supported parents"};
        current = parent->second.node;
    }
    if (std::find(scene.roots.begin(), scene.roots.end(), chain.back()->node) == scene.roots.end())
        return {{}, {}, false};

    // Mirrors NiTransform::operator* and NiAVObject::UpdateWorldLoc in the x86 reference.
    // NiMatrix3 storage is row-major; points use the engine's R * v order.
    auto world = chain.back()->local;
    for (std::size_t depth = chain.size() - 1; depth-- > 0;)
    {
        const auto& parent = world;
        const auto& childNode = *chain[depth];
        const auto& child = childNode.local;
        if ((childNode.flags & (1u << 9)) != 0)
            continue;
        NifLocalTransform composed{};
        composed.scale = parent.scale * child.scale;
        for (std::size_t row = 0; row < 3; ++row)
            for (std::size_t col = 0; col < 3; ++col)
                for (std::size_t k = 0; k < 3; ++k)
                    composed.rotation[row * 3 + col] +=
                        parent.rotation[row * 3 + k] * child.rotation[k * 3 + col];
        for (std::size_t row = 0; row < 3; ++row)
        {
            float rotated = 0.0f;
            for (std::size_t col = 0; col < 3; ++col)
                rotated += parent.rotation[row * 3 + col] * child.translation[col];
            composed.translation[row] = parent.translation[row] + parent.scale * rotated;
        }
        world = composed;
    }
    return {world, {}};
}

NifAnimationLinks read_nif_animation_links(const std::vector<std::uint8_t>& bytes, const NifIndex& index)
{
    if (!index.error.empty())
        return {{}, index.error};
    if (index.bethesdaVersion < 28 || index.bethesdaVersion > 34)
        return {{}, "Unsupported NiControllerSequence layout"};

    constexpr std::size_t trackBytes = 2 * 4 + 1 + 5 * 4;
    constexpr std::uint32_t maximumTracks = 1u << 20;
    NifAnimationLinks result;
    for (std::size_t i = 0; i < index.blocks.size(); ++i)
    {
        const auto& block = index.blocks[i];
        if (block.typeIndex >= index.types.size())
            return {{}, "Invalid sequence block type"};
        if (index.types[block.typeIndex] != "NiControllerSequence")
            continue;
        if (block.offset > bytes.size() || block.size > bytes.size() - block.offset)
            return {{}, "Sequence block lies outside the asset"};
        const auto fail_sequence = [i](const char* reason) -> NifAnimationLinks {
            return {{}, std::string(reason) + " in sequence block " + std::to_string(i)};
        };

        Cursor cursor(bytes, block.offset, block.offset + block.size);
        const auto read_link = [&](std::uint32_t& link, std::size_t tableSize) {
            return cursor.number(4, link) && (link == nullLink || link < tableSize);
        };
        std::uint32_t name{}, trackCount{};
        if (!read_link(name, index.stringCount) || !cursor.number(4, trackCount) ||
            !cursor.skip(4) || trackCount > maximumTracks || trackCount > cursor.remaining() / trackBytes)
            return fail_sequence("Invalid track table");

        NifSequenceLinks sequence{static_cast<std::uint32_t>(i), nullLink, nullLink, {}};
        sequence.tracks.resize(trackCount);
        for (auto& track : sequence.tracks)
        {
            std::uint32_t priority{};
            if (!read_link(track.interpolator, index.blocks.size()) ||
                !read_link(track.controller, index.blocks.size()) || !cursor.number(1, priority))
                return fail_sequence("Invalid controller or interpolator link");
            track.priority = static_cast<std::uint8_t>(priority);
            for (auto& stringIndex : track.targetStrings)
                if (!read_link(stringIndex, index.stringCount))
                    return fail_sequence("Invalid track string index");
        }

        // Weight, text keys, cycle/frequency/start/stop, manager, accumulation root.
        if (!cursor.skip(4) || !read_link(sequence.textKeys, index.blocks.size()) ||
            !cursor.skip(16) || !read_link(sequence.manager, index.blocks.size()) ||
            !read_link(name, index.stringCount))
            return fail_sequence("Invalid sequence trailer");
        std::uint32_t noteCount = 1;
        if (index.bethesdaVersion > 28 && !cursor.number(2, noteCount))
            return fail_sequence("Missing animation note count");
        if (noteCount != cursor.remaining() / 4 || cursor.remaining() % 4 != 0)
            return fail_sequence("Invalid animation note table size");
        for (std::uint32_t note = 0; note < noteCount; ++note)
            if (!read_link(name, index.blocks.size()))
                return fail_sequence("Invalid animation note link");
        result.sequences.push_back(std::move(sequence));
    }
    return result;
}
