#include "nif_index.hpp"
#include "scrap_array.hpp"
#include <optional>

#include <cstring>
#include <algorithm>
#include <limits>
#include <string_view>
#include <type_traits>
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

    bool sized_string(std::string& out, std::uint32_t maximum = std::numeric_limits<std::uint32_t>::max())
    {
        std::uint32_t size{};
        if (!number(4, size) || size > maximum)
            return false;
        const auto start = position_;
        if (!skip(size))
            return false;
        out.assign(reinterpret_cast<const char*>(bytes_.data() + start), size);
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

std::string_view NifIndex::string_at(std::uint32_t id) const noexcept
{
    return id < strings.size() ? std::string_view(strings[id]) : std::string_view{};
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
        if (!cursor.sized_string(name) || name.empty())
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

    std::uint32_t stringCount{}, maxStringSize{}, groupCount{};
    if (!cursor.number(4, stringCount) || !cursor.number(4, maxStringSize) ||
        stringCount > maximumEntries || stringCount > cursor.remaining() / 4)
        return fail("Invalid string table length");
    result.strings.resize(stringCount);
    for (auto& value : result.strings)
        if (!cursor.sized_string(value, maxStringSize))
            return fail("Invalid string size");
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
        const bool billboardNode = type == fnv64::niBillboardNodeType.name;
        const bool sortNode = type == fnv64::niSortAdjustNodeType.name;
        const bool triShape = type == fnv64::niTriShapeType.name;
        if (!triShape && !fadeNode && !switchNode && !billboardNode && !sortNode && type != fnv64::niNodeType.name)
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
        NiPointer<NifSceneObject> owner;
        if (triShape)
            owner = new NifTriShape{};
        else if (switchNode)
            owner = new NifSwitchNode{};
        else if (billboardNode)
            owner = new NifBillboardNode{};
        else if (sortNode)
            owner = new NifSortAdjustNode{};
        else if (fadeNode)
            owner = new NifFadeNode{};
        else
            owner = new NifSceneNode{};
        auto& node = *owner;
        node.node = static_cast<std::uint32_t>(i);
        if (!cursor.number(4, node.nameIndex) ||
            (node.nameIndex != nullLink && node.nameIndex >= index.strings.size()) ||
            !read_links(nullptr) || !read_link(node.controller) || !cursor.number(4, node.flags))
            return {{}, "Invalid scene object name, flags or controller in block " + std::to_string(i)};

        for (auto& component : node.local.translation)
            if (!cursor.float32(component))
                return {{}, "Truncated scene object translation in block " + std::to_string(i)};
        for (auto& component : node.local.rotation)
            if (!cursor.float32(component))
                return {{}, "Truncated scene object rotation in block " + std::to_string(i)};
        if (!cursor.float32(node.local.scale) || !read_links(nullptr) || !read_link(node.collision))
            return {{}, "Invalid NiAVObject fields in block " + std::to_string(i)};
        if (triShape)
        {
            auto& shape = static_cast<NifTriShape&>(node);
            std::uint32_t materialCount{}, material{};
            if (!read_link(shape.dataBlock) || !read_link(shape.skinBlock) ||
                !cursor.number(4, materialCount) || materialCount > cursor.remaining() / 8)
                return {{}, "Invalid NiTriShape links or material count in block " + std::to_string(i)};
            for (std::uint32_t j = 0; j < materialCount; ++j)
                if (!cursor.number(4, material) || (material != nullLink && material >= index.strings.size()))
                    return {{}, "Invalid NiTriShape material name in block " + std::to_string(i)};
            // 20.2.0.7 stores material names and auxiliary values as parallel tables.
            if (!cursor.skip(std::size_t{materialCount} * 4 + 5) || cursor.remaining() != 0)
                return {{}, "Invalid NiTriShape trailer in block " + std::to_string(i)};
            result.shapes.emplace_back(&shape);
            continue;
        }
        auto& sceneNode = static_cast<NifSceneNode&>(node);
        if (!read_links(&sceneNode.children) || !read_links(nullptr))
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
        if (billboardNode)
        {
            // NiBillboardNode::LoadBinary (0x00a7e7b0) sets bit 3 for modern streams.
            std::uint32_t flags{};
            if (!cursor.number(2, flags))
                return {{}, "Truncated NiBillboardNode flags in block " + std::to_string(i)};
            static_cast<NifBillboardNode&>(node).billboardFlags = static_cast<std::uint16_t>(flags | 8u);
        }
        if (sortNode)
        {
            // LoadSortAdjustNode (0x00a95440) reads a signed mode. The older link is absent in 20.2.0.7.
            std::uint32_t bits{};
            if (!cursor.number(4, bits))
                return {{}, "Truncated NiSortAdjustNode mode in block " + std::to_string(i)};
            auto& mode = static_cast<NifSortAdjustNode&>(node).sortingMode;
            std::memcpy(&mode, &bits, sizeof(mode));
            if (mode >= 2)
                mode = 0;
        }
        if (cursor.remaining() != 0)
            return {{}, "Unexpected node fields in block " + std::to_string(i)};
        result.nodes.emplace_back(&sceneNode);
    }
    return result;
}

const NifSceneObject* NifSceneLinks::find(std::uint32_t block) const noexcept
{
    for (const auto& node : nodes)
        if (node->node == block)
            return &*node;
    for (const auto& shape : shapes)
        if (shape->node == block)
            return &*shape;
    return nullptr;
}

namespace
{
std::array<float, 3> rotate(const std::array<float, 9>& rotation, const std::array<float, 3>& point)
{
    std::array<float, 3> result{};
    for (std::size_t row = 0; row < 3; ++row)
        for (std::size_t col = 0; col < 3; ++col)
            result[row] += rotation[row * 3 + col] * point[col];
    return result;
}

NifLocalTransform compose(const NifLocalTransform& parent, const NifLocalTransform& child)
{
    NifLocalTransform result{};
    result.scale = parent.scale * child.scale;
    for (std::size_t row = 0; row < 3; ++row)
        for (std::size_t col = 0; col < 3; ++col)
            for (std::size_t k = 0; k < 3; ++k)
                result.rotation[row * 3 + col] += parent.rotation[row * 3 + k] * child.rotation[k * 3 + col];
    const auto rotated = rotate(parent.rotation, child.translation);
    for (std::size_t row = 0; row < 3; ++row)
        result.translation[row] = parent.translation[row] + parent.scale * rotated[row];
    return result;
}
}

NifWorldTransform nif_node_world_transform(const NifSceneLinks& scene, std::uint32_t wanted)
{
    if (!scene.error.empty())
        return {{}, scene.error};
    const auto* current = scene.find(wanted);
    if (!current)
        return {{}, "World transform requires a supported scene object"};
    const auto maxDepth = scene.nodes.size() + (current->runtime_type().is_kind_of(&fnv64::niNodeType) ? 0u : 1u);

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
    if (maxDepth > 256 * 1024)
        largeChainHeap.emplace(32 * 1024 * 1024);
    ScrapPointerArray<const NifSceneObject*> chain(largeChainHeap ? *largeChainHeap : thread_scrap_heap());
    while (current)
    {
        if (chain.size() == maxDepth)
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
        const auto& childNode = *chain[depth];
        if ((childNode.flags & (1u << 9)) == 0)
            world = compose(world, childNode.local);
    }
    return {world, {}};
}

NifTriShapeData read_nif_tri_shape_data(const std::vector<std::uint8_t>& bytes,
    const NifIndex& index, std::uint32_t blockId)
{
    const auto fail_data = [blockId](const std::string& reason) {
        NifTriShapeData failed;
        failed.error = reason + " in NiTriShapeData block " + std::to_string(blockId);
        return failed;
    };
    if (!index.error.empty())
        return fail_data(index.error);
    if (index.bethesdaVersion < 28 || index.bethesdaVersion > 34 || blockId >= index.blocks.size())
        return fail_data("Unsupported geometry data layout or block ID");
    const auto& block = index.blocks[blockId];
    if (block.typeIndex >= index.types.size() || index.types[block.typeIndex] != "NiTriShapeData" ||
        block.offset > bytes.size() || block.size > bytes.size() - block.offset)
        return fail_data("Invalid geometry block type or range");

    Cursor cursor(bytes, block.offset, block.offset + block.size);
    const auto read_point = [&](Point3& point) {
        return cursor.float32(point.x) && cursor.float32(point.y) && cursor.float32(point.z);
    };
    std::uint32_t vertexCount{}, present{}, flags{};
    const auto read_points = [&](std::vector<Point3>& points) {
        if (vertexCount > cursor.remaining() / 12)
            return false;
        points.resize(vertexCount);
        return std::all_of(points.begin(), points.end(), read_point);
    };
    const auto read_components = [&](auto& values) {
        constexpr auto count = std::tuple_size_v<typename std::decay_t<decltype(values)>::value_type>;
        if (vertexCount > cursor.remaining() / (count * 4))
            return false;
        values.resize(vertexCount);
        for (auto& value : values)
            for (auto& component : value)
                if (!cursor.float32(component))
                    return false;
        return true;
    };

    NifTriShapeData data;
    // The file group ID and flags precede the arrays. Read each field at its disk width.
    if (!cursor.skip(4) || !cursor.number(2, vertexCount) || !cursor.skip(2) ||
        !cursor.number(1, present) || (present && !read_points(data.vertices)) ||
        !cursor.number(2, flags) || !cursor.number(1, present))
        return fail_data("Invalid vertex array or flags");
    if (present && (!read_points(data.normals) ||
        ((flags & 0x1000) && (!read_points(data.tangents) || !read_points(data.bitangents)))))
        return fail_data("Truncated normal or tangent array");
    if (!read_point(data.boundCenter) || !cursor.float32(data.boundRadius) ||
        !cursor.number(1, present) || (present && !read_components(data.colors)) ||
        ((flags & 1) && !read_components(data.uv)))
        return fail_data("Truncated bounds, colors or UV array");

    std::uint32_t additional{}, triangleCount{}, indexCount{};
    if (!cursor.skip(2) || !cursor.number(4, additional) ||
        (additional != nullLink && additional >= index.blocks.size()) ||
        !cursor.number(2, triangleCount) || !cursor.number(4, indexCount) ||
        indexCount != triangleCount * 3 || !cursor.number(1, present))
        return fail_data("Invalid additional-data link or triangle count");
    const auto read_indices = [&](auto& indices) {
        for (auto& indexValue : indices)
        {
            std::uint32_t value{};
            if (!cursor.number(2, value) || value >= vertexCount)
                return false;
            indexValue = static_cast<std::uint16_t>(value);
        }
        return true;
    };
    if (present)
    {
        if (indexCount > cursor.remaining() / 2)
            return fail_data("Truncated triangle list");
        data.triangles.resize(triangleCount);
        if (!std::all_of(data.triangles.begin(), data.triangles.end(), read_indices))
            return fail_data("Invalid triangle index");
    }

    std::uint32_t groupCount{};
    if (!cursor.number(2, groupCount) || groupCount > cursor.remaining() / 2)
        return fail_data("Invalid shared-normal group count");
    data.sharedNormals.resize(groupCount);
    for (auto& group : data.sharedNormals)
    {
        std::uint32_t count{};
        if (!cursor.number(2, count) || count > cursor.remaining() / 2)
            return fail_data("Invalid shared-normal group length");
        group.resize(count);
        if (!read_indices(group))
            return fail_data("Invalid shared-normal index");
    }
    if (cursor.remaining() != 0)
        return fail_data("Unexpected trailing geometry data");
    data.vertexCount = vertexCount;
    return data;
}

namespace
{
bool read_skin_partitions(Cursor& cursor, NifSkin& skin, std::uint32_t meshVertexCount)
{
    const auto read_indices = [&](std::vector<std::uint16_t>& indices, std::size_t count,
                                  std::uint32_t limit) {
        if (count > cursor.remaining() / 2)
            return false;
        indices.resize(count);
        for (auto& index : indices)
        {
            std::uint32_t value{};
            if (!cursor.number(2, value) || value >= limit)
                return false;
            index = static_cast<std::uint16_t>(value);
        }
        return true;
    };
    constexpr std::size_t minimumPartitionBytes = 14; // Five counts and four presence bytes.
    std::uint32_t partitionCount{};
    if (!cursor.number(4, partitionCount) || partitionCount > cursor.remaining() / minimumPartitionBytes)
        return false;
    skin.partitions.resize(partitionCount);
    for (auto& part : skin.partitions)
    {
        std::uint32_t boneCount{}, stripCount{}, present{};
        if (!cursor.number(2, part.vertexCount) || !cursor.number(2, part.triangleCount) ||
            !cursor.number(2, boneCount) || !cursor.number(2, stripCount) ||
            !cursor.number(2, part.weightsPerVertex) ||
            !read_indices(part.bones, boneCount, static_cast<std::uint32_t>(skin.bones.size())) ||
            !cursor.number(1, present) ||
            (present && !read_indices(part.vertexMap, part.vertexCount, meshVertexCount)))
            return false;

        const auto weightCount = std::size_t{part.vertexCount} * part.weightsPerVertex;
        if (!cursor.number(1, present))
            return false;
        if (present)
        {
            if (weightCount > cursor.remaining() / 4)
                return false;
            part.weights.resize(weightCount);
            for (auto& weight : part.weights)
                if (!cursor.float32(weight))
                    return false;
        }
        if (!read_indices(part.stripLengths, stripCount, 0x10000u))
            return false;
        std::size_t faceIndexCount = std::size_t{part.triangleCount} * 3;
        if (stripCount)
        {
            faceIndexCount = 0;
            for (const auto length : part.stripLengths)
                faceIndexCount += length;
        }
        if (!cursor.number(1, present) ||
            (present && !read_indices(part.faces, faceIndexCount, part.vertexCount)) ||
            !cursor.number(1, present))
            return false;

        if (present)
        {
            if (weightCount > cursor.remaining())
                return false;
            part.boneIndices.resize(weightCount);
            for (std::size_t i = 0; i < weightCount; ++i)
            {
                std::uint32_t value{};
                // An unused zero-weight slot does not reference a bone.
                if (!cursor.number(1, value) ||
                    (value >= boneCount && (part.weights.empty() || part.weights[i] != 0.0f)))
                    return false;
                part.boneIndices[i] = static_cast<std::uint8_t>(value);
            }
        }
    }
    return cursor.remaining() == 0;
}
}

NifSkin read_nif_skin(const std::vector<std::uint8_t>& bytes, const NifIndex& index,
    std::uint32_t blockId, std::uint32_t vertexCount)
{
    const auto fail_skin = [blockId](const std::string& reason) {
        NifSkin failed{};
        failed.error = reason + " in skin instance block " + std::to_string(blockId);
        return failed;
    };
    if (!index.error.empty())
        return fail_skin(index.error);
    if (index.bethesdaVersion < 28 || index.bethesdaVersion > 34)
        return fail_skin("Unsupported Bethesda skin layout");

    const auto find_block = [&](std::uint32_t id) -> const NifBlock* {
        if (id >= index.blocks.size())
            return nullptr;
        const auto& block = index.blocks[id];
        if (block.typeIndex >= index.types.size() || block.offset > bytes.size() ||
            block.size > bytes.size() - block.offset)
            return nullptr;
        return &block;
    };
    const auto* instance = find_block(blockId);
    if (!instance)
        return fail_skin("Invalid block range");
    const auto& type = index.types[instance->typeIndex];
    const bool dismember = type == "BSDismemberSkinInstance";
    if (!dismember && type != "NiSkinInstance")
        return fail_skin("Unsupported skin instance type");

    Cursor links(bytes, instance->offset, instance->offset + instance->size);
    const auto read_link = [&](std::uint32_t& link) {
        return links.number(4, link) && (link == nullLink || find_block(link));
    };
    NifSkin skin{};
    std::uint32_t boneCount{};
    if (!read_link(skin.dataBlock) || !read_link(skin.partitionBlock) || !read_link(skin.skeletonRoot) ||
        !links.number(4, boneCount) || boneCount > links.remaining() / 4)
        return fail_skin("Invalid skin links or bone count");
    const auto* data = find_block(skin.dataBlock);
    const auto* partition = find_block(skin.partitionBlock);
    if (!data || index.types[data->typeIndex] != "NiSkinData" ||
        (partition && index.types[partition->typeIndex] != "NiSkinPartition"))
        return fail_skin("Invalid skin data or partition type");

    Cursor payload(bytes, data->offset, data->offset + data->size);
    const auto read_transform = [&](NifLocalTransform& transform) {
        // Skin transforms serialize rotation before translation.
        for (auto& component : transform.rotation)
            if (!payload.float32(component))
                return false;
        for (auto& component : transform.translation)
            if (!payload.float32(component))
                return false;
        return payload.float32(transform.scale);
    };
    std::uint32_t dataBoneCount{}, hasWeights{};
    if (!read_transform(skin.bindTransform) || !payload.number(4, dataBoneCount) ||
        dataBoneCount != boneCount || !payload.number(1, hasWeights) || boneCount > payload.remaining() / 70)
        return fail_skin("Invalid bind transform or mismatched bone count");
    skin.bones.resize(boneCount);
    for (auto& bone : skin.bones)
    {
        std::uint32_t count{};
        if (!read_link(bone.nodeBlock) || !read_transform(bone.bindTransform) ||
            !payload.float32(bone.boundCenter.x) || !payload.float32(bone.boundCenter.y) ||
            !payload.float32(bone.boundCenter.z) || !payload.float32(bone.boundRadius) ||
            !payload.number(2, count))
            return fail_skin("Invalid bone link, transform or bounds");
        if (!hasWeights)
            continue;
        if (count > payload.remaining() / 6)
            return fail_skin("Truncated vertex weights");
        bone.weights.resize(count);
        for (auto& weight : bone.weights)
        {
            std::uint32_t vertex{};
            if (!payload.number(2, vertex) || vertex >= vertexCount || !payload.float32(weight.weight))
                return fail_skin("Invalid vertex weight");
            weight.vertex = static_cast<std::uint16_t>(vertex);
        }
    }
    if (dismember)
    {
        std::uint32_t count{};
        if (!links.number(4, count) || count > links.remaining() / 4)
            return fail_skin("Invalid body part count");
        skin.bodyParts.resize(count);
        for (auto& part : skin.bodyParts)
        {
            std::uint32_t flags{}, id{};
            if (!links.number(2, flags) || !links.number(2, id))
                return fail_skin("Truncated body part");
            part = {static_cast<std::uint16_t>(flags), static_cast<std::uint16_t>(id)};
        }
    }
    if (links.remaining() || payload.remaining())
        return fail_skin("Unexpected trailing skin data");
    if (partition)
    {
        Cursor partitions(bytes, partition->offset, partition->offset + partition->size);
        if (!read_skin_partitions(partitions, skin, vertexCount))
            return fail_skin("Invalid skin partition block " + std::to_string(skin.partitionBlock));
    }
    return skin;
}

namespace
{
NifDeformedMesh deform_skin(const NifSceneLinks& scene, const NifTriShapeData& geometry,
    const NifSkin& skin, bool usePartitions)
{
    if (!geometry.error.empty())
        return {geometry.error};
    if (!skin.error.empty())
        return {skin.error};
    if (geometry.vertices.empty() ||
        (!geometry.normals.empty() && geometry.normals.size() != geometry.vertices.size()))
        return {"Skinning requires positions and a matching normal array when normals are present"};

    const auto root = nif_node_world_transform(scene, skin.skeletonRoot);
    if (!root.error.empty())
        return {root.error};
    if (!root.rooted || !std::isfinite(root.transform.scale) || root.transform.scale == 0.0f)
        return {"Skinning requires an invertible rooted skeleton transform"};

    NifLocalTransform inverse{};
    inverse.scale = 1.0f / root.transform.scale;
    for (std::size_t row = 0; row < 3; ++row)
        for (std::size_t col = 0; col < 3; ++col)
            inverse.rotation[row * 3 + col] = root.transform.rotation[col * 3 + row];
    const auto offset = rotate(inverse.rotation, root.transform.translation);
    for (std::size_t i = 0; i < 3; ++i)
        inverse.translation[i] = -inverse.scale * offset[i];

    const auto worldToSkin = compose(skin.bindTransform, inverse);
    NifDeformedMesh result;
    if (usePartitions)
    {
        for (const auto& part : skin.partitions)
        {
            if (part.vertexMap.size() != part.vertexCount)
                return {"Partition skinning requires explicit vertex maps"};
            result.sourceVertices.insert(result.sourceVertices.end(), part.vertexMap.begin(), part.vertexMap.end());
        }
    }
    result.vertices.resize(usePartitions ? result.sourceVertices.size() : geometry.vertices.size());
    if (!geometry.normals.empty())
        result.normals.resize(result.vertices.size());
    std::vector<bool> influenced(result.vertices.size());
    std::vector<std::optional<NifLocalTransform>> boneTransforms(skin.bones.size());

    const auto blend = [&](std::size_t target, std::size_t source, std::size_t boneIndex, float weight) {
        if (source >= geometry.vertices.size() || !std::isfinite(weight))
            return "Invalid skinning vertex or weight";
        if (weight == 0.0f)
            return static_cast<const char*>(nullptr);
        if (boneIndex >= skin.bones.size())
            return "Invalid skinning bone index";
        auto& cached = boneTransforms[boneIndex];
        if (!cached)
        {
            const auto& bone = skin.bones[boneIndex];
            const auto world = nif_node_world_transform(scene, bone.nodeBlock);
            if (!world.error.empty() || !world.rooted)
                return "Skinning requires rooted bone transforms";
            // Skin to bone, current bone to world, world to skeleton root, then root to skin.
            cached = compose(compose(worldToSkin, world.transform), bone.bindTransform);
        }
        const auto& transform = *cached;
        influenced[target] = true;
        const auto& vertex = geometry.vertices[source];
        const auto position = rotate(transform.rotation, {vertex.x, vertex.y, vertex.z});
        const Point3 moved{transform.translation[0] + transform.scale * position[0],
                           transform.translation[1] + transform.scale * position[1],
                           transform.translation[2] + transform.scale * position[2]};
        result.vertices[target] = result.vertices[target] + moved * weight;
        if (!result.normals.empty())
        {
            const auto& normal = geometry.normals[source];
            const auto direction = rotate(transform.rotation, {normal.x, normal.y, normal.z});
            result.normals[target] = result.normals[target] + Point3{direction[0], direction[1], direction[2]} * weight;
        }
        return static_cast<const char*>(nullptr);
    };

    if (usePartitions)
    {
        std::size_t target = 0;
        for (const auto& part : skin.partitions)
        {
            const auto stride = part.weightsPerVertex;
            const auto weightCount = std::size_t{part.vertexCount} * stride;
            if (part.weights.size() != weightCount ||
                (part.boneIndices.empty() ? stride != part.bones.size() : part.boneIndices.size() != weightCount))
                return {"Invalid partition weight or bone palette layout"};
            for (std::size_t vertex = 0; vertex < part.vertexMap.size(); ++vertex, ++target)
            {
                if (part.vertexMap[vertex] >= geometry.vertices.size())
                    return {"Invalid partition vertex map index"};
                for (std::size_t slot = 0; slot < stride; ++slot)
                {
                    const auto index = vertex * stride + slot;
                    const auto weight = part.weights[index];
                    if (weight == 0.0f)
                        continue;
                    const auto local = part.boneIndices.empty() ? slot : part.boneIndices[index];
                    if (local >= part.bones.size())
                        return {"Invalid partition bone palette index"};
                    if (const auto* error = blend(target, part.vertexMap[vertex], part.bones[local], weight))
                        return {error};
                }
            }
        }
    }
    else
    {
        for (std::size_t i = 0; i < skin.bones.size(); ++i)
            for (const auto& weight : skin.bones[i].weights)
                if (const auto* error = blend(weight.vertex, weight.vertex, i, weight.weight))
                    return {error};
    }
    for (std::size_t i = 0; i < result.vertices.size(); ++i)
    {
        const auto source = usePartitions ? result.sourceVertices[i] : i;
        if (!influenced[i])
            result.vertices[i] = geometry.vertices[source];
        else
            ++result.weightedVertexCount;
        if (!result.normals.empty())
        {
            auto& normal = result.normals[i];
            if (!influenced[i])
                normal = geometry.normals[source];
            else if (const auto magnitude = length(normal); magnitude > 0.0f)
                normal = normal / magnitude;
        }
    }
    if (result.weightedVertexCount == 0)
        return {"Skinning requires nonzero vertex weights"};
    return result;
}
}

NifDeformedMesh deform_nif_skin(const NifSceneLinks& scene, const NifTriShapeData& geometry, const NifSkin& skin)
{
    return deform_skin(scene, geometry, skin, false);
}

NifDeformedMesh deform_nif_skin_partitions(const NifSceneLinks& scene, const NifTriShapeData& geometry,
    const NifSkin& skin)
{
    return deform_skin(scene, geometry, skin, true);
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
        NifSequenceLinks sequence{};
        sequence.block = static_cast<std::uint32_t>(i);
        std::uint32_t trackCount{};
        const auto read_string_id = [&](std::uint32_t& id) { return read_link(id, index.strings.size()); };
        if (!read_string_id(sequence.name) || !cursor.number(4, trackCount) ||
            !cursor.skip(4) || trackCount > maximumTracks || trackCount > cursor.remaining() / trackBytes)
            return fail_sequence("Invalid track table");

        sequence.tracks.resize(trackCount);
        for (auto& track : sequence.tracks)
        {
            std::uint32_t priority{};
            if (!read_link(track.interpolator, index.blocks.size()) ||
                !read_link(track.controller, index.blocks.size()) || !cursor.number(1, priority))
                return fail_sequence("Invalid controller or interpolator link");
            track.priority = static_cast<std::uint8_t>(priority);
            if (!read_string_id(track.nodeName) || !read_string_id(track.propertyType) ||
                !read_string_id(track.controllerType) || !read_string_id(track.controllerId) ||
                !read_string_id(track.interpolatorId))
                return fail_sequence("Invalid track string index");
        }

        // Weight, text keys, cycle/frequency/start/stop, manager, accumulation root.
        if (!cursor.float32(sequence.weight) || !read_link(sequence.textKeys, index.blocks.size()) ||
            !cursor.number(4, sequence.cycle) || !cursor.float32(sequence.frequency) ||
            !cursor.float32(sequence.start) || !cursor.float32(sequence.stop) ||
            !read_link(sequence.manager, index.blocks.size()) || !read_string_id(sequence.accumulationRoot))
            return fail_sequence("Invalid sequence trailer");
        std::uint32_t noteCount = 1;
        if (index.bethesdaVersion > 28 && !cursor.number(2, noteCount))
            return fail_sequence("Missing animation note count");
        if (noteCount != cursor.remaining() / 4 || cursor.remaining() % 4 != 0)
            return fail_sequence("Invalid animation note table size");
        for (std::uint32_t note = 0; note < noteCount; ++note)
        {
            std::uint32_t link{};
            if (!read_link(link, index.blocks.size()))
                return fail_sequence("Invalid animation note link");
        }
        result.sequences.push_back(std::move(sequence));
    }
    return result;
}

std::vector<NifTrackTarget> resolve_nif_track_targets(const NifSequenceLinks& sequence, const NifIndex& animation,
    const NifSceneLinks& scene, const NifIndex& mesh)
{
    std::unordered_map<std::string_view, NifTrackTarget> byName;
    const auto index_object = [&](const NifSceneObject& object) {
        const auto name = mesh.string_at(object.nameIndex);
        if (name.empty())
            return;
        const auto inserted = byName.try_emplace(name, NifTrackTarget{NifTargetStatus::matched, object.node});
        if (!inserted.second)
            inserted.first->second = {NifTargetStatus::ambiguous, nullLink};
    };
    for (const auto& node : scene.nodes)
        index_object(*node);
    for (const auto& shape : scene.shapes)
        index_object(*shape);

    std::vector<NifTrackTarget> result;
    result.reserve(sequence.tracks.size());
    for (const auto& track : sequence.tracks)
    {
        const auto found = byName.find(animation.string_at(track.nodeName));
        result.push_back(found == byName.end() ? NifTrackTarget{} : found->second);
    }
    return result;
}

NifSplineSample sample_nif_comp_transform(const std::vector<std::uint8_t>& bytes, const NifIndex& index,
    std::uint32_t blockId, float time)
{
    const auto lookup = [&](std::uint32_t id, std::string_view type) -> const NifBlock* {
        if (id >= index.blocks.size())
            return nullptr;
        const auto& block = index.blocks[id];
        if (block.typeIndex >= index.types.size() || index.types[block.typeIndex] != type ||
            block.offset > bytes.size() || block.size > bytes.size() - block.offset)
            return nullptr;
        return &block;
    };
    if (!index.error.empty())
        return {index.error};
    const auto* interp = lookup(blockId, "NiBSplineCompTransformInterpolator");
    if (!interp || index.bethesdaVersion < 28 || index.bethesdaVersion > 34 || !std::isfinite(time))
        return {"Invalid compressed transform interpolator or sample time"};
    Cursor fields(bytes, interp->offset, interp->offset + interp->size);
    float start{}, stop{};
    std::uint32_t dataId{}, basisId{};
    const auto read_floats = [&](auto& values) {
        for (auto& value : values)
            if (!fields.float32(value))
                return false;
        return true;
    };
    NifSplineSample sample;
    std::array<std::uint32_t, 3> handles{};
    std::array<float, 6> compression{};
    if (!fields.float32(start) || !fields.float32(stop) || !fields.number(4, dataId) ||
        !fields.number(4, basisId) || !read_floats(sample.translation) || !read_floats(sample.rotation) ||
        !fields.float32(sample.scale))
        return {"Truncated compressed transform"};
    for (auto& handle : handles)
        if (!fields.number(4, handle))
            return {"Truncated compressed transform handles"};
    if (!read_floats(compression) || fields.remaining())
        return {"Invalid compressed transform scalar table"};

    constexpr std::uint32_t noHandle = 0xffffu;
    constexpr float invalid = -std::numeric_limits<float>::max();
    sample.hasTranslation = sample.translation[0] != invalid;
    sample.hasRotation = sample.rotation[1] != invalid;
    sample.hasScale = sample.scale != invalid;
    if (std::all_of(handles.begin(), handles.end(), [](auto handle) { return handle == noHandle; }))
        return sample;

    const auto* dataBlock = lookup(dataId, "NiBSplineData");
    const auto* basisBlock = lookup(basisId, "NiBSplineBasisData");
    if (!dataBlock || !basisBlock || !std::isfinite(start) || !std::isfinite(stop) || stop < start)
        return {"Invalid spline links or interval"};
    Cursor data(bytes, dataBlock->offset, dataBlock->offset + dataBlock->size);
    Cursor basis(bytes, basisBlock->offset, basisBlock->offset + basisBlock->size);
    std::uint32_t floatCount{}, shortCount{}, controlCount{};
    if (!data.number(4, floatCount) || !data.skip(std::size_t{floatCount} * 4) ||
        !data.number(4, shortCount) || std::size_t{shortCount} * 2 != data.remaining() ||
        !basis.number(4, controlCount) || basis.remaining() || controlCount < 4 || controlCount > shortCount)
        return {"Invalid spline control tables"};

    // Cubic clamped uniform knots in span units. Only four control points affect a sample.
    const auto spans = controlCount - 3;
    const double normalized = stop == start ? 0.0 :
        std::clamp((static_cast<double>(time) - start) / (static_cast<double>(stop) - start), 0.0, 1.0);
    const double parameter = normalized * spans;
    const auto first = std::min(static_cast<std::uint32_t>(parameter), spans - 1);
    const auto span = first + 3;
    const auto knot = [spans](std::uint64_t i) {
        return static_cast<double>(i <= 3 ? 0 : std::min<std::uint64_t>(i - 3, spans));
    };
    std::array<double, 4> weights{1, 0, 0, 0};
    for (std::uint32_t degree = 1; degree <= 3; ++degree)
    {
        double carry = 0;
        for (std::uint32_t i = 0; i < degree; ++i)
        {
            const auto left = knot(span + i + 1 - degree);
            const auto right = knot(std::uint64_t{span} + i + 1);
            const auto factor = weights[i] / (right - left);
            weights[i] = carry + (right - parameter) * factor;
            carry = (parameter - left) * factor;
        }
        weights[degree] = carry;
    }

    const auto read_channel = [&](unsigned channel, float* values, std::size_t dimension, bool& present) {
        const auto handle = handles[channel];
        if (handle == noHandle)
            return true;
        if (handle > shortCount || controlCount > (shortCount - handle) / dimension)
            return false;
        Cursor points = data;
        points.skip((handle + std::size_t{first} * dimension) * 2);
        std::fill_n(values, dimension, 0.0f);
        for (const auto weight : weights)
            for (std::size_t component = 0; component < dimension; ++component)
            {
                std::uint32_t bits{};
                if (!points.number(2, bits))
                    return false;
                const auto signedValue = bits < 0x8000 ? static_cast<int>(bits) : static_cast<int>(bits) - 0x10000;
                const auto value = static_cast<float>(signedValue / 32767.0 * compression[channel * 2 + 1] +
                    compression[channel * 2]);
                if (!std::isfinite(value))
                    return false;
                values[component] += value * static_cast<float>(weight);
            }
        present = true;
        return true;
    };
    if (!read_channel(0, sample.translation.data(), sample.translation.size(), sample.hasTranslation) ||
        !read_channel(1, sample.rotation.data(), sample.rotation.size(), sample.hasRotation) ||
        !read_channel(2, &sample.scale, 1, sample.hasScale))
        return {"Invalid compact spline channel"};
    if (handles[1] != noHandle)
    {
        double lengthSquared = 0;
        for (const auto value : sample.rotation)
            lengthSquared += static_cast<double>(value) * value;
        if (!(lengthSquared > 0) || !std::isfinite(lengthSquared))
            return {"Invalid spline quaternion"};
        const auto magnitude = std::sqrt(lengthSquared);
        for (auto& value : sample.rotation)
            value = static_cast<float>(value / magnitude);
    }
    return sample;
}
