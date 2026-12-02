#include "tes_package.hpp"

#include <cstring>
#include <new>
#include <string_view>
#include <utility>

#include "form_factory.hpp"
#include "plugin_header.hpp"

namespace
{
std::uint16_t read_u16(const std::uint8_t* data) noexcept
{
    return static_cast<std::uint16_t>(data[0]) | (static_cast<std::uint16_t>(data[1]) << 8);
}

std::uint32_t read_u32(const std::uint8_t* data) noexcept
{
    return static_cast<std::uint32_t>(data[0]) | (static_cast<std::uint32_t>(data[1]) << 8) |
           (static_cast<std::uint32_t>(data[2]) << 16) | (static_cast<std::uint32_t>(data[3]) << 24);
}

// The engine hands the chunk to a C-string consumer, so the terminator is optional and a missing one means "the whole
// chunk". An embedded NUL ends the string.
std::string read_c_string(const std::uint8_t* data, std::size_t size)
{
    const auto* text = reinterpret_cast<const char*>(data);
    const auto* nul = static_cast<const char*>(std::memchr(text, 0, size));
    return nul ? std::string(text, static_cast<std::size_t>(nul - text)) : std::string(text, size);
}

// Load reaches every fixed-size chunk through GetChunkData, which copies the available bytes into a zeroed block. A
// short chunk therefore keeps its leading bytes and zero-fills the rest; a longer chunk contributes its leading bytes.
template <std::size_t N>
std::array<std::uint8_t, N> read_zero_filled(const std::uint8_t* data, std::size_t size) noexcept
{
    std::array<std::uint8_t, N> block{};
    std::memcpy(block.data(), data, size < N ? size : N);
    return block;
}

PackageLocation read_location(const std::uint8_t* data, std::size_t size) noexcept
{
    const auto block = read_zero_filled<PackageLocation::kSerializedBytes>(data, size);
    PackageLocation location;
    location.type = static_cast<std::int32_t>(read_u32(block.data()));
    location.object = read_u32(block.data() + 4);
    location.radius = static_cast<std::int32_t>(read_u32(block.data() + 8));
    return location;
}

PackageTarget read_target(const std::uint8_t* data, std::size_t size) noexcept
{
    const auto block = read_zero_filled<PackageTarget::kSerializedBytes>(data, size);
    PackageTarget target;
    target.type = static_cast<std::int32_t>(read_u32(block.data()));
    target.object = read_u32(block.data() + 4);
    target.count = static_cast<std::int32_t>(read_u32(block.data() + 8));
    target.unknown = read_u32(block.data() + 12);
    return target;
}

float read_f32(const std::uint8_t* data) noexcept
{
    const auto bits = read_u32(data);
    float value = 0.0f;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

// A fixed-width block of 32-bit words. GetChunkData zero-fills a short chunk and truncates a long one.
template <std::size_t N>
std::array<std::uint32_t, N> read_words(const std::uint8_t* data, std::size_t size) noexcept
{
    const auto block = read_zero_filled<N * 4>(data, size);
    std::array<std::uint32_t, N> words{};
    for (std::size_t index = 0; index < N; ++index)
        words[index] = read_u32(block.data() + index * 4);
    return words;
}

// SCHR inside POBA/POEA/POCA is the same 20-byte result-script header that Script::Load reads. PackageEventAction::
// Load passes it to GetChunkData, so a short chunk keeps its leading bytes and zero-fills the rest.
ScriptHeader read_script_header(const std::uint8_t* data, std::size_t size) noexcept
{
    const auto block = read_zero_filled<sizeof(ScriptHeader)>(data, size);
    ScriptHeader header;
    header.unused = read_u32(block.data() + 0x00);
    header.referenceCount = read_u32(block.data() + 0x04);
    header.compiledSize = read_u32(block.data() + 0x08);
    header.variableCount = read_u32(block.data() + 0x0C);
    header.type = read_u16(block.data() + 0x10);
    header.flags = read_u16(block.data() + 0x12);
    return header;
}

// PackageEventAction::Load (0x0067dd20) walks the nested chunks until TNAM and then stops. INAM, SCHR and SCDA are
// the values it keeps; SCTX is captured as text for the audit even though the reference switch has no case for it.
bool read_event_action(const std::uint8_t* payload, std::size_t size, PackageEventAction& action,
                       std::string& error)
{
    action = PackageEventAction{};
    action.present = true;
    const auto index = index_plugin_subrecords(payload, size);
    if (!index.error.empty())
    {
        error = index.error;
        return false;
    }

    for (const auto& field : index.fields)
    {
        const std::string_view tag(field.type.data(), field.type.size());
        const auto* data = payload + field.payloadOffset;
        const std::size_t chunk = field.payloadSize;

        if (tag == "INAM")
        {
            const auto block = read_zero_filled<4>(data, chunk);
            action.idle = read_u32(block.data());
        }
        else if (tag == "SCHR")
        {
            action.scriptHeader = read_script_header(data, chunk);
        }
        else if (tag == "SCDA")
        {
            // SetCompileData copies the compiled chunk verbatim; a repeated SCDA replaces the previous one.
            action.scriptData.assign(data, data + chunk);
        }
        else if (tag == "SCTX")
        {
            action.scriptSource = read_c_string(data, chunk);
        }
        else if (tag == "TNAM")
        {
            const auto block = read_zero_filled<4>(data, chunk);
            action.topic = read_u32(block.data());
            break;
        }
        // SLSD/SCVR script variables and SCRO/SCRV references belong to the runtime Script object built by
        // PackageEventAction; that tree is not modelled here, and the reference switch has no default case.
    }
    return true;
}
} // namespace

TESPackage::TESPackage(PackageFields fields)
    : editorId_(std::move(fields.editorId)), data_(fields.data), locations_(std::move(fields.locations)),
      secondLocations_(std::move(fields.secondLocations)), targets_(std::move(fields.targets)),
      secondTargets_(std::move(fields.secondTargets)), conditions_(std::move(fields.conditions)),
      boundData_(fields.boundData), hasBoundData_(fields.hasBoundData), dialogueData_(fields.dialogueData),
      hasDialogueData_(fields.hasDialogueData), findData_(fields.findData), hasFindData_(fields.hasFindData),
      escortData_(fields.escortData), hasEscortData_(fields.hasEscortData), wanderData2_(fields.wanderData2),
      hasWanderData2_(fields.hasWanderData2), wanderData3_(fields.wanderData3),
      hasWanderData3_(fields.hasWanderData3), patrolData_(fields.patrolData),
      hasPatrolData_(fields.hasPatrolData), schedule_(fields.schedule), hasSchedule_(fields.hasSchedule),
      combatStyle_(fields.combatStyle), hasCombatStyle_(fields.hasCombatStyle),
      idleCollection_(std::move(fields.idleCollection)), onBegin_(std::move(fields.onBegin)),
      onEnd_(std::move(fields.onEnd)), onChange_(std::move(fields.onChange))
{
    set_form_type(kFormType);
}

PackageFields decode_package(const std::uint8_t* payload, std::size_t size)
{
    PackageFields result;
    const auto index = index_plugin_subrecords(payload, size);
    if (!index.error.empty())
    {
        result.error = index.error;
        return result;
    }

    for (const auto& field : index.fields)
    {
        const std::string_view tag(field.type.data(), field.type.size());
        const auto* data = payload + field.payloadOffset;
        const std::size_t chunk = field.payloadSize;

        if (tag == "EDID")
        {
            result.editorId = read_c_string(data, chunk);
        }
        else if (tag == "OBND")
        {
            // TESForm::LoadBounds reads 12 bytes; TESPackage has no bound-data member, so the bytes stay raw here.
            const auto copied = chunk < kPackageBoundDataBytes ? chunk : kPackageBoundDataBytes;
            std::memcpy(result.boundData.data(), data, copied);
            result.hasBoundData = true;
        }
        else if (tag == "PKDT")
        {
            // PACKAGE_DATA: package flags, type, behavior flags and specific flags. Retail records carry both 12 and
            // 8 bytes; the short form leaves the trailing specific-flag word zero.
            const auto block = read_zero_filled<PackageData::kSerializedBytes>(data, chunk);
            result.data.packageFlags = read_u32(block.data());
            result.data.type = block[4];
            result.data.unused = block[5];
            result.data.behaviorFlags = read_u16(block.data() + 6);
            result.data.specificFlags = read_u32(block.data() + 8);
        }
        else if (tag == "PLDT")
        {
            result.locations.push_back(read_location(data, chunk));
        }
        else if (tag == "PKDD")
        {
            result.dialogueData.words = read_words<6>(data, chunk);
            result.hasDialogueData = true;
        }
        else if (tag == "PKFD")
        {
            const auto block = read_zero_filled<PackageFindData::kSerializedBytes>(data, chunk);
            result.findData.value = read_u32(block.data());
            result.hasFindData = true;
        }
        else if (tag == "PKE2")
        {
            const auto block = read_zero_filled<PackageEscortData::kSerializedBytes>(data, chunk);
            result.escortData.value = read_u32(block.data());
            result.hasEscortData = true;
        }
        else if (tag == "PKW2")
        {
            result.wanderData2.words = read_words<5>(data, chunk);
            result.hasWanderData2 = true;
        }
        else if (tag == "PKW3")
        {
            result.wanderData3.words = read_words<6>(data, chunk);
            result.hasWanderData3 = true;
        }
        else if (tag == "PKPT")
        {
            const auto block = read_zero_filled<PackagePatrolData::kSerializedBytes>(data, chunk);
            result.patrolData.value = read_u16(block.data());
            result.hasPatrolData = true;
        }
        else if (tag == "PSDT")
        {
            const auto block = read_zero_filled<PackageSchedule::kSerializedBytes>(data, chunk);
            result.schedule.time = static_cast<std::int32_t>(read_u32(block.data()));
            result.schedule.duration = static_cast<std::int32_t>(read_u32(block.data() + 4));
            result.hasSchedule = true;
        }
        else if (tag == "PLD2")
        {
            // Type-specific location record; sandbox and similar packages repeat it, so the list keeps record order.
            result.secondLocations.push_back(read_location(data, chunk));
        }
        else if (tag == "PTDT")
        {
            result.targets.push_back(read_target(data, chunk));
        }
        else if (tag == "PTD2")
        {
            result.secondTargets.push_back(read_target(data, chunk));
        }
        else if (tag == "CNAM")
        {
            const auto block = read_zero_filled<4>(data, chunk);
            result.combatStyle = read_u32(block.data());
            result.hasCombatStyle = true;
        }
        else if (tag == "CTDA")
        {
            // TESConditionItem is 0x1c bytes and TESConditionItem::Load copies that much through GetChunkData. The
            // condition itself is not decoded; the raw image is kept in record order and short chunks zero-fill.
            result.conditions.push_back(read_zero_filled<sizeof(ConditionBlob)>(data, chunk));
        }
        else if (tag == "IDLF")
        {
            const auto block = read_zero_filled<1>(data, chunk);
            result.idleCollection.present = true;
            result.idleCollection.flags = block[0];
        }
        else if (tag == "IDLC")
        {
            // A one-byte chunk is copied into the byte; every other width copies up to four bytes into a zeroed word
            // and keeps its low byte. The count sizes (and zeroes) the FormID array.
            std::uint8_t count = 0;
            if (chunk == 1)
                count = data[0];
            else
            {
                const auto block = read_zero_filled<4>(data, chunk);
                count = static_cast<std::uint8_t>(read_u32(block.data()));
            }
            result.idleCollection.present = true;
            result.idleCollection.count = count;
            result.idleCollection.idles.assign(count, 0);
        }
        else if (tag == "IDLA")
        {
            // BGSIdleCollection::Load copies the array only when the chunk length is exactly count * 4. Any other
            // size is ignored, so this tag deliberately does not follow the zero-fill rule.
            result.idleCollection.present = true;
            const std::size_t expected = static_cast<std::size_t>(result.idleCollection.count) * 4;
            if (expected != 0 && chunk == expected)
            {
                for (std::size_t slot = 0; slot < result.idleCollection.count; ++slot)
                    result.idleCollection.idles[slot] = read_u32(data + slot * 4);
            }
        }
        else if (tag == "IDLT")
        {
            const auto block = read_zero_filled<4>(data, chunk);
            result.idleCollection.present = true;
            result.idleCollection.timer = read_f32(block.data());
        }
        else if (tag == "IDLB" || tag == "IDLN")
        {
            // Both tags pass BGSIdleCollection::Load's chunk test but have no case in its switch: the collection is
            // created if needed and no value changes.
            result.idleCollection.present = true;
        }
        else if (tag == "POBA" || tag == "POEA" || tag == "POCA")
        {
            PackageEventAction action;
            std::string eventError;
            if (!read_event_action(data, chunk, action, eventError))
            {
                result.error = "PACK " + std::string(tag.data(), tag.size()) + ": " + eventError;
                return result;
            }
            if (tag == "POBA")
                result.onBegin = std::move(action);
            else if (tag == "POEA")
                result.onEnd = std::move(action);
            else
                result.onChange = std::move(action);
        }
        // Every other tag is skipped: the reference switch has no default case.
    }
    return result;
}

FormBase* construct_package_record(void* memory, const void* record, std::size_t recordBytes)
{
    auto fields = decode_package(static_cast<const std::uint8_t*>(record), recordBytes);
    if (!fields.error.empty())
        return nullptr;
    return new (memory) TESPackage(std::move(fields));
}

void register_package_form()
{
    register_form_constructor(TESPackage::kFormType, sizeof(TESPackage), &construct_package_record);
}
