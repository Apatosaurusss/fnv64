#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>
#include <thread>
#include <exception>
#include <iomanip>
#include <sstream>
#include <vector>

#define NOMINMAX
#include <Windows.h>
#include <DbgHelp.h>

#include "bsa_header.hpp"
#include "bsa_hash.hpp"
#include "form_factory.hpp"
#include "form_load.hpp"
#include "form_load_order.hpp"
#include "form_registry.hpp"
#include "form_type.hpp"
#include "load_order.hpp"
#include "monitor_ticks.hpp"
#include "tes_object_stat.hpp"
#include "nif_index.hpp"
#include "path_util.hpp"
#include "plugin_header.hpp"
#include "save_index.hpp"
#include "virtual_pages.hpp"
#include "vfs.hpp"

namespace fs = std::filesystem;

namespace
{
constexpr DWORD crashCheckCode = 0xe0424e56;
fs::path g_crashPath;
std::ofstream g_log;

void log_monitor_ticks(const char* operation, std::uint32_t start, std::uint32_t end)
{
    if (g_log)
        g_log << operation << " monitor ticks (mod 2^32): "
              << monitor_tick_delta(start, end) << std::endl;
}

bool parse_form_id(std::string_view argument, FormId& id)
{
    if (argument.substr(0, 2) == "0x" || argument.substr(0, 2) == "0X")
        argument.remove_prefix(2);
    const auto end = argument.data() + argument.size();
    const auto parsed = std::from_chars(argument.data(), end, id, 16);
    return parsed.ec == std::errc{} && parsed.ptr == end;
}

std::wstring timestamp()
{
    SYSTEMTIME time{};
    GetLocalTime(&time);
    wchar_t value[32]{};
    swprintf_s(value, L"%04u%02u%02u-%02u%02u%02u-%03u", time.wYear, time.wMonth, time.wDay,
               time.wHour, time.wMinute, time.wSecond, time.wMilliseconds);
    return value;
}

LONG WINAPI write_crash_dump(EXCEPTION_POINTERS* exception)
{
    HANDLE file = CreateFileW(g_crashPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    bool written = false;
    if (file != INVALID_HANDLE_VALUE)
    {
        MINIDUMP_EXCEPTION_INFORMATION info{GetCurrentThreadId(), exception, FALSE};
        written = MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), file,
                                    MiniDumpWithThreadInfo, &info, nullptr, nullptr) != FALSE;
        CloseHandle(file);
        if (!written)
            DeleteFileW(g_crashPath.c_str());
    }
    constexpr char success[] = "Unhandled Windows exception. Minidump written.\r\n";
    constexpr char failure[] = "Unhandled Windows exception. Minidump failed.\r\n";
    DWORD bytesWritten{};
    WriteFile(GetStdHandle(STD_ERROR_HANDLE), written ? success : failure,
              written ? sizeof(success) - 1 : sizeof(failure) - 1, &bytesWritten, nullptr);
    return EXCEPTION_EXECUTE_HANDLER;
}

void initialize_diagnostics()
{
    const fs::path logDirectory = "logs";
    const auto crashDirectory = fs::absolute(logDirectory / "crashes");
    std::error_code error;
    fs::create_directories(crashDirectory, error);
    g_crashPath = crashDirectory /
        (L"fnv64-" + timestamp() + L"-" + std::to_wstring(GetCurrentProcessId()) + L".dmp");
    g_log.open(logDirectory / "fnv64.log", std::ios::app);
    SetUnhandledExceptionFilter(write_crash_dump);
    std::set_terminate([] {
        if (g_log)
            g_log << "std::terminate called" << std::endl;
        std::abort();
    });
    if (g_log)
        g_log << "--- FNV64 x64 launch " << fs::current_path().string() << " ---" << std::endl;
}

std::string read_text_file(const fs::path& path)
{
    std::ifstream stream(path, std::ios::binary);
    if (!stream)
        return {};
    return std::string(std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>());
}

// The install names the directory "Data" under the game root; accepting either saves the caller a guess.
fs::path data_directory(const fs::path& gameOrData)
{
    std::error_code code;
    const auto nested = gameOrData / "Data";
    return fs::is_directory(nested, code) ? nested : gameOrData;
}

// The engine opens Plugins.txt from the user config directory; a copy beside the executable is what a fresh install has.
fs::path find_plugin_list(const fs::path& gameDirectory)
{
    std::error_code code;
    const auto local = gameDirectory / "plugins.txt";
    if (fs::is_regular_file(local, code))
        return local;
    char* appData = nullptr;
    std::size_t appDataLength = 0;
    if (_dupenv_s(&appData, &appDataLength, "LOCALAPPDATA") == 0 && appData)
    {
        const auto user = fs::path(appData) / "FalloutNV" / "plugins.txt";
        std::free(appData);
        if (fs::is_regular_file(user, code))
            return user;
    }
    return {};
}

// Archives in the engine's own order: the INI list, then each active plugin's `Data\<stem>*.bsa`.
bool configure_vfs(VirtualFileSystem& vfs, const fs::path& gameOrData, std::vector<std::string>& archives,
                   std::string& error, const fs::path& pluginList = {})
{
    const auto data = data_directory(gameOrData);
    std::vector<std::string> archivesInData;
    std::error_code code;
    for (const auto& entry : fs::directory_iterator(data, code))
    {
        if (!entry.is_regular_file())
            continue;
        const auto name = entry.path().filename().string();
        if (name.size() >= 4 && _stricmp(name.c_str() + name.size() - 4, ".bsa") == 0)
            archivesInData.push_back(name);
    }
    if (code)
    {
        error = "cannot enumerate " + data.string() + ": " + code.message();
        return false;
    }

    std::vector<std::string> iniArchives;
    for (const auto& ini : {data.parent_path() / "Fallout.ini", data.parent_path() / "Fallout_default.ini"})
        if (const auto text = read_text_file(ini); !text.empty())
        {
            iniArchives = parse_archive_list(text);
            break;
        }

    std::vector<LoadOrderPlugin> plugins;
    const auto file = pluginList.empty() ? find_plugin_list(data.parent_path()) : pluginList;
    if (!file.empty())
    {
        for (const auto& name : parse_plugin_list(read_text_file(file)).plugins)
        {
            const auto header = read_plugin_header((data / name).string());
            // A plugin whose header cannot be read still counts as active; the engine would report the error instead.
            plugins.push_back({name, !header.valid || !header.header.masters.empty()});
        }
    }

    const auto order = resolve_load_order(iniArchives, plugins, archivesInData);
    if (order.archives.empty() && plugins.empty() && iniArchives.empty())
    {
        // No INI and no plugin list: an unknown layout, so fall back to every archive in name order.
        archives = archivesInData;
        std::sort(archives.begin(), archives.end());
    }
    else
        archives = order.archives;
    if (!vfs.add_loose_root(data.string(), error))
        return false;
    for (const auto& archive : archives)
        if (!vfs.add_archive((data / archive).string(), error))
            return false;
    return true;
}
}

int main(int argc, char** argv)
{
#if !defined(_M_X64) && !defined(__x86_64__)
#error fnv64_x64 requires an x86-64 compiler target
#endif
    static_assert(sizeof(void*) == 8, "fnv64_x64 must be built as a 64-bit executable");
    initialize_diagnostics();


    if (argc == 3 && std::string(argv[1]) == "--inspect-bsa")
    {
        const fs::path archivePath = fs::u8path(argv[2]);
        std::error_code sizeError;
        const auto archiveSize = fs::file_size(archivePath, sizeError);
        if (sizeError)
        {
            std::cerr << "Cannot read archive size: " << sizeError.message() << '\n';
            if (g_log) g_log << "Cannot read archive size: " << sizeError.message() << std::endl;
            return 2;
        }

        std::ifstream archive(archivePath, std::ios::binary);
        std::vector<std::uint8_t> header(0x24);
        archive.read(reinterpret_cast<char*>(header.data()), static_cast<std::streamsize>(header.size()));
        const auto result = parse_bsa_header(header.data(), static_cast<std::size_t>(archive.gcount()), archiveSize);
        if (!result.valid)
        {
            std::cerr << result.error << '\n';
            if (g_log) g_log << result.error << std::endl;
            return 1;
        }

        std::cout << "BSA header valid\n"
                  << "Version: 0x" << std::hex << result.info.version << std::dec << '\n'
                  << "Directories: " << result.info.directoryCount << '\n'
                  << "Files: " << result.info.fileCount << '\n'
                  << "Archive flags: 0x" << std::hex << result.info.archiveFlags << '\n'
                  << "Content flags: 0x" << result.info.contentFlags << std::dec << '\n';
        return 0;
    }

    if (argc == 3 && (std::string(argv[1]) == "--list-bsa" || std::string(argv[1]) == "--check-bsa"))
    {
        const auto result = index_bsa_archive(argv[2]);
        if (!result.valid)
        {
            std::cerr << result.error << '\n';
            if (g_log) g_log << result.error << std::endl;
            return 1;
        }
        std::cout << "Indexed " << result.files.size() << " files from BSA v0x"
                  << std::hex << result.info.version << std::dec << '\n';
        if (g_log) g_log << "Indexed " << result.files.size() << " entries from " << argv[2] << std::endl;
        if (std::string(argv[1]) == "--list-bsa")
            for (const auto& file : result.files)
                std::cout << file.path << "\t" << file.storedSize << "\t0x"
                          << std::hex << file.dataOffset << std::dec << '\n';
        else
        {
            if ((result.info.archiveFlags & 0x02u) != 0)
            {
                const auto mismatches = std::count_if(result.files.begin(), result.files.end(), [](const auto& file) {
                    return bsa_file_hash(file.path) != file.nameHash;
                });
                std::cout << "BSA filename hash mismatches: " << mismatches << '\n';
            }
            if ((result.info.archiveFlags & 0x01u) != 0)
            {
                const auto mismatches = std::count_if(result.directories.begin(), result.directories.end(),
                    [](const auto& directory) { return bsa_folder_hash(directory.name) != directory.nameHash; });
                std::cout << "BSA folder hashes checked: " << result.directories.size()
                          << ", mismatches: " << mismatches << '\n';
            }
        }
        return 0;
    }

    const std::string_view command = argc > 1 ? argv[1] : "";
    if ((argc == 4 || argc == 5) && command == "--vfs-read")
    {
        // Resolve one path through the engine's precedence: loose files shadow archives, later archives shadow earlier.
        VirtualFileSystem vfs;
        std::string error;
        std::vector<std::string> archives;
        const fs::path pluginList = argc == 5 ? fs::u8path(argv[4]) : fs::path();
        if (!configure_vfs(vfs, fs::u8path(argv[2]), archives, error, pluginList))
        {
            std::cerr << error << '\n';
            return 1;
        }
        const auto bytes = vfs.read(argv[3], error);
        if (!bytes)
        {
            std::cerr << error << '\n';
            return 1;
        }
        std::cout << "VFS resolved " << argv[3] << ": " << bytes->size() << " bytes from "
                  << vfs.loose_roots() << " loose root(s) and " << archives.size() << " archive(s)\n";
        return 0;
    }
    if ((argc == 3 || argc == 4) && command == "--load-order")
    {
        VirtualFileSystem vfs;
        std::string error;
        std::vector<std::string> archives;
        const fs::path pluginList = argc == 4 ? fs::u8path(argv[3]) : fs::path();
        if (!configure_vfs(vfs, fs::u8path(argv[2]), archives, error, pluginList))
        {
            std::cerr << error << '\n';
            return 1;
        }
        std::cout << "Archive load order (" << archives.size() << "):\n";
        for (std::size_t i = 0; i < archives.size(); ++i)
            std::cout << (i + 1) << ". " << archives[i] << '\n';
        return 0;
    }
    if (argc == 2 && command == "--check-crash-dump")
    {
        SetErrorMode(GetErrorMode() | SEM_NOGPFAULTERRORBOX);
        std::cout << "Crash check dump path: " << g_crashPath.u8string() << std::endl;
        RaiseException(crashCheckCode, EXCEPTION_NONCONTINUABLE, 0, nullptr);
        return 1;
    }
    if (argc >= 5 && command == "--restore-save-faction")
    {
        FormId id{};
        if (!parse_form_id(argv[3], id))
        {
            std::cerr << "Expected a 32-bit hexadecimal FormID\n";
            return 2;
        }
        const auto faction = restore_saved_faction(argv[2], id, {argv + 4, argv + argc});
        if (!faction.error.empty())
        {
            std::cerr << faction.error << '\n';
            return 1;
        }
        std::cout << "Applied " << faction.changesApplied << " faction changes in memory\n"
                  << "Form flags: 0x" << std::hex << faction.state.formFlags << std::dec << '\n'
                  << "Faction reactions: " << faction.state.faction.reactions.size() << '\n';
        if (faction.state.faction.factionFlags)
            std::cout << "Faction flags: 0x" << std::hex << *faction.state.faction.factionFlags << std::dec << '\n';
        if (faction.crimeCounts)
            std::cout << "Faction crime counts: " << (*faction.crimeCounts)[0] << ", "
                      << (*faction.crimeCounts)[1] << '\n';
        return 0;
    }
    if (argc >= 5 && command == "--restore-save-reference")
    {
        FormId id{};
        if (!parse_form_id(argv[3], id))
        {
            std::cerr << "Expected a 32-bit hexadecimal FormID\n";
            return 2;
        }
        const auto reference = restore_saved_reference(argv[2], id, {argv + 4, argv + argc});
        if (!reference.error.empty())
        {
            std::cerr << reference.error << '\n';
            return 1;
        }
        std::cout << "Decoded " << reference.changesApplied << " reference changes in memory\n"
                  << "Active FormID: 0x" << std::hex << reference.formId << std::dec << '\n';
        if (reference.state.formFlags)
            std::cout << "Form flags: 0x" << std::hex << *reference.state.formFlags << std::dec << '\n';
        if (reference.state.scale)
            std::cout << "Scale: " << *reference.state.scale << '\n';
        return 0;
    }

    if (argc == 3 && command == "--verify-save-factions")
    {
        const auto result = verify_saved_faction_changes(argv[2]);
        if (!result.error.empty())
        {
            std::cerr << result.error << '\n';
            return 1;
        }
        std::cout << "Verified " << result.count << " faction payloads byte for byte (" << result.payloadBytes
                  << " bytes)\n";
        return 0;
    }

    if (argc >= 4 && command == "--read-save-changes")
    {
        FormId id{};
        if (!parse_form_id(argv[3], id))
        {
            std::cerr << "Expected a 32-bit hexadecimal FormID\n";
            return 2;
        }
        const auto result = read_save_change_payloads(argv[2], id);
        if (!result.error.empty())
        {
            std::cerr << result.error << '\n';
            return 1;
        }
        std::cout << "Read " << result.changes.size() << " change-form payloads\n";
        for (const auto& change : result.changes)
        {
            std::cout << "Type " << static_cast<unsigned>(change.header.type)
                      << ", payload at 0x" << std::hex << change.header.payloadOffset << std::dec
                      << ", read " << change.bytes.size() << " bytes\n";
            if (change.header.type != kFactionChangeType)
                continue;
            const auto decoded = decode_saved_faction_change(change);
            if (!decoded.error.empty())
            {
                std::cerr << decoded.error << '\n';
                return 1;
            }
            if (decoded.baseFlagBits)
                std::cout << "Saved base flag bits: 0x" << std::hex << *decoded.baseFlagBits << std::dec << '\n';
            if (decoded.factionFlags)
                std::cout << "Faction flags: 0x" << std::hex << *decoded.factionFlags << std::dec << '\n';
            if (decoded.crimeCounts)
                std::cout << "Faction crime counts: " << (*decoded.crimeCounts)[0] << ", "
                          << (*decoded.crimeCounts)[1] << '\n';
            const auto encoded = reencode_saved_faction_change(decoded);
            if (!encoded || *encoded != change.bytes)
            {
                std::cerr << "Faction change payload differs after re-encoding\n";
                return 1;
            }
            std::cout << "Faction change payload round-tripped byte for byte\n";
            if (!decoded.reactions)
                continue;
            std::vector<PackedSaveRef> targets;
            targets.reserve(decoded.reactions->size());
            for (const auto& reaction : *decoded.reactions)
                targets.push_back(reaction.target);
            const auto resolved = resolve_saved_references(argv[2], targets);
            if (!resolved.error.empty())
            {
                std::cerr << resolved.error << '\n';
                return 1;
            }
            std::cout << "Resolved " << resolved.formIds.size() << " faction reaction targets in save order"
                      << ", decoded all " << change.bytes.size() << " payload bytes\n";
            if (argc > 4)
            {
                const auto active = remap_save_forms(resolved.index, {argv + 4, argv + argc}, resolved.formIds);
                if (!active.error.empty())
                {
                    std::cerr << active.error << '\n';
                    return 1;
                }
                std::size_t changed = 0;
                for (std::size_t i = 0; i < active.formIds.size(); ++i)
                    if (active.formIds[i] != resolved.formIds[i])
                        ++changed;
                std::cout << "Mapped " << active.formIds.size() << " faction reaction targets to the active order"
                          << " (" << changed << " IDs changed)\n";
            }
        }
        return 0;
    }

    if (argc == 4 && command == "--find-save-changes")
    {
        FormId id{};
        if (!parse_form_id(argv[3], id))
        {
            std::cerr << "Expected a 32-bit hexadecimal FormID\n";
            return 2;
        }
        const auto found = find_save_changes(argv[2], id);
        if (!found.error.empty())
        {
            std::cerr << found.error << '\n';
            return 1;
        }
        std::cout << "Found " << found.forms.size() << " change forms\n";
        for (const auto& form : found.forms)
            std::cout << "Type " << static_cast<unsigned>(form.type)
                      << ", version " << static_cast<unsigned>(form.version)
                      << ", flags 0x" << std::hex << form.changeFlags
                      << ", payload at 0x" << form.payloadOffset << std::dec
                      << ", " << form.payloadSize << " bytes\n";
        return 0;
    }
    if (argc == 3 && (command == "--index-save-changes" || command == "--verify-save-change-headers"))
    {
        const bool verifyHeaders = command == "--verify-save-change-headers";
        const auto index = index_save_changes(argv[2], verifyHeaders);
        if (!index.error.empty())
        {
            std::cerr << index.error << '\n';
            return 1;
        }
        std::uint64_t payloadBytes = 0;
        for (const auto& form : index.forms)
            payloadBytes += form.payloadSize;
        std::cout << "Indexed " << index.forms.size() << " change forms with "
                  << payloadBytes << " payload bytes\n";
        if (verifyHeaders)
        {
            std::array<std::size_t, 5> lengthWidths{};
            for (const auto& form : index.forms)
                ++lengthWidths[form.lengthWidth];
            std::cout << "All change-form headers round-tripped byte for byte\n";
            std::cout << "Length fields by width: " << lengthWidths[1] << " one-byte, "
                      << lengthWidths[2] << " two-byte, " << lengthWidths[4] << " four-byte\n";
        }
        return 0;
    }
    if (argc == 2 && command == "--check-virtual-pages")
    {
        constexpr std::size_t highOffset = std::size_t{1} << 32;
        VirtualPages pages(highOffset + 1024 * 1024);
        const auto page = pages.page_size();
        auto* low = pages.commit(0, page);
        auto* high = pages.commit(highOffset, page);
        if (!low || !high || !page || pages.commit(1, page) ||
            pages.commit(highOffset + 1024 * 1024, page))
        {
            std::cerr << "Virtual page reservation or bounds check failed\n";
            return 1;
        }
        *low = std::byte{0x5a};
        *high = std::byte{0xa5};
        if (!pages.decommit(highOffset, page))
        {
            std::cerr << "Virtual page decommit failed\n";
            return 1;
        }
        auto* recommitted = pages.commit(highOffset, page);
        if (!recommitted || *recommitted != std::byte{0} || *low != std::byte{0x5a})
        {
            std::cerr << "Virtual page isolation or recommit failed\n";
            return 1;
        }
        constexpr std::size_t alignment = 1024 * 1024;
        PageScratch scratch(2 * alignment);
        auto* first = static_cast<std::byte*>(scratch.allocate(1, 1));
        auto* aligned = static_cast<std::byte*>(scratch.allocate(1, alignment));
        void* next = nullptr;
        if (!first || !aligned || aligned == first ||
            reinterpret_cast<std::uintptr_t>(aligned) % alignment != 0 ||
            scratch.allocate(2 * alignment, 1) ||
            scratch.allocate(1, 3) ||
            (next = scratch.allocate(1, 1)) != aligned + 1)
        {
            std::cerr << "Scratch alignment or allocation bounds check failed\n";
            return 1;
        }
        *first = std::byte{0x5a};
        *aligned = std::byte{0xa5};
        auto* tail = scratch.allocate(1, 1);
        scratch.deallocate(first);
        scratch.deallocate(aligned);
        scratch.deallocate(next);
        auto* extra = scratch.allocate(1, 1);
        if (tail != aligned + 2 || extra != aligned + 3)
            return 1;
        scratch.deallocate(extra);
        scratch.deallocate(tail);
        if (scratch.allocate(1, 1) != first)
            return 1;
        constexpr std::size_t blockSize = 192 * 1024;
        PageScratch growth(256 * 1024);
        auto* live = static_cast<std::byte*>(growth.allocate(1, 1));
        auto* block = static_cast<std::byte*>(growth.allocate(blockSize, 1));
        if (!live || !block)
            return 1;
        *live = std::byte{0x5a};
        auto* lastByte = block + blockSize - 1;
        *lastByte = std::byte{0xa5};
        growth.deallocate(block);
        MEMORY_BASIC_INFORMATION region{};
        if (!VirtualQuery(lastByte, &region, sizeof(region)) || region.State != MEM_RESERVE ||
            growth.allocate(blockSize, 1) != block || *lastByte != std::byte{0} ||
            *live != std::byte{0x5a})
        {
            std::cerr << "Scratch tail decommit or recommit failed\n";
            return 1;
        }
        auto& localHeap = thread_scrap_heap();
        auto* localAllocation = localHeap.allocate(1, 1);
        void* workerAllocation = nullptr;
        bool separateHeap = false;
        std::thread worker([&] {
            auto& heap = thread_scrap_heap();
            separateHeap = &heap != &localHeap && &heap == &thread_scrap_heap();
            workerAllocation = heap.allocate(1, 1);
        });
        worker.join();
        if (!localAllocation || !workerAllocation || !separateHeap ||
            !VirtualQuery(workerAllocation, &region, sizeof(region)) || region.State != MEM_FREE)
        {
            std::cerr << "Thread scratch heap isolation or cleanup failed\n";
            return 1;
        }
        localHeap.deallocate(localAllocation);
        std::cout << "Verified thread scratch heap isolation and cleanup\n";
        std::cout << "Verified scratch tail decommit and zeroed recommit\n";
        std::cout << "Verified 1 MiB scratch alignment at virtual address 0x"
                  << std::hex << reinterpret_cast<std::uintptr_t>(aligned) << std::dec
                  << " and rejected invalid requests\n";
        std::cout << "Committed, decommitted, and recommitted a page at offset "
                  << highOffset << " bytes\n";
        return 0;
    }
    if (argc == 3 && command == "--pack-save-ref")
    {
        std::uint32_t value{};
        if (!parse_form_id(argv[2], value))
        {
            std::cerr << "Expected a hexadecimal map value\n";
            return 2;
        }
        const auto packed = pack_save_ref(value);
        if (!packed)
        {
            std::cerr << "Map value exceeds the 23-bit reference payload\n";
            return 1;
        }
        const auto token = (static_cast<std::uint32_t>((*packed)[0]) << 16) |
                           (static_cast<std::uint32_t>((*packed)[1]) << 8) | (*packed)[2];
        std::cout << "Packed reference 0x" << std::hex << std::setw(6) << std::setfill('0')
                  << token << '\n';
        return 0;
    }
    if (argc > 4 && command == "--resolve-save-ref")
    {
        std::vector<PackedSaveRef> refs;
        for (int i = 3; i < argc; ++i)
        {
            std::uint32_t token{};
            if (!parse_form_id(argv[i], token) || token > 0x00ffffff)
            {
                std::cerr << "Expected a 24-bit hexadecimal save reference\n";
                return 2;
            }
            refs.push_back({static_cast<std::uint8_t>(token >> 16), static_cast<std::uint8_t>(token >> 8),
                            static_cast<std::uint8_t>(token)});
        }
        const auto batch = resolve_saved_references(argv[2], refs);
        if (!batch.error.empty())
        {
            std::cerr << batch.error << '\n';
            return 1;
        }
        for (const auto id : batch.formIds)
            std::cout << "Saved FormID 0x" << std::hex << id << std::dec << '\n';
        return 0;
    }

    if ((argc == 4 && command == "--resolve-save-ref") ||
        (argc >= 5 && command == "--find-save-ref-record"))
    {
        std::uint32_t token{};
        if (!parse_form_id(argv[3], token) || token > 0x00ffffff)
        {
            std::cerr << "Expected a 24-bit hexadecimal save reference\n";
            return 2;
        }
        const PackedSaveRef bytes{static_cast<std::uint8_t>(token >> 16),
                                  static_cast<std::uint8_t>(token >> 8),
                                  static_cast<std::uint8_t>(token)};
        const auto resolved = inspect_saved_reference(argv[2], bytes);
        if (!resolved.formId)
        {
            std::cerr << resolved.index.error << '\n';
            return 1;
        }
        std::cout << "Saved FormID 0x" << std::hex << *resolved.formId << std::dec << '\n';
        if (command == "--find-save-ref-record")
        {
            if (*resolved.formId == 0 || is_created_form_id(*resolved.formId))
            {
                std::cout << "Reference has no plugin record\n";
                return 0;
            }
            const std::vector<std::string> paths(argv + 4, argv + argc);
            std::vector<std::string> names;
            names.reserve(paths.size());
            for (const auto& path : paths)
                names.push_back(fs::u8path(path).filename().u8string());
            const auto remapped = remap_save_form(resolved.index, names, *resolved.formId);
            if (!remapped.formId)
            {
                std::cerr << remapped.error << '\n';
                return 1;
            }
            const auto records = index_loaded_forms(paths, *remapped.formId);
            if (!records.error.empty())
            {
                std::cerr << records.error << '\n';
                return 1;
            }
            if (!records.winner)
            {
                std::cerr << "No plugin record for the remapped FormID\n";
                return 1;
            }
            const auto& winner = *records.winner;
            std::cout << "Active FormID 0x" << std::hex << *remapped.formId << std::dec
                      << ": " << std::string_view(winner.record.type.data(), winner.record.type.size())
                      << " in " << winner.plugin << ", payload at 0x" << std::hex
                      << winner.record.payloadOffset << std::dec << '\n';
        }
        return 0;
    }
    if (argc >= 5 && command == "--remap-save-form")
    {
        FormId requested{};
        if (!parse_form_id(argv[3], requested))
        {
            std::cerr << "Expected a 32-bit hexadecimal FormID\n";
            return 2;
        }
        const auto save = inspect_save_index(argv[2]);
        const auto result = remap_save_form(save, {argv + 4, argv + argc}, requested);
        if (!result.formId)
        {
            std::cerr << result.error << '\n';
            return 1;
        }
        std::cout << "Remapped FormID 0x" << std::hex << *result.formId << std::dec << '\n';
        return 0;
    }
    if ((argc == 3 || argc == 4) && command == "--inspect-save")
    {
        std::optional<std::uint32_t> index;
        if (argc == 4)
        {
            const std::string_view argument(argv[3]);
            const auto end = argument.data() + argument.size();
            std::uint32_t value{};
            const auto parsed = std::from_chars(argument.data(), end, value);
            if (parsed.ec != std::errc{} || parsed.ptr != end)
            {
                std::cerr << "Expected a zero-based decimal FormID table index\n";
                return 2;
            }
            index = value;
        }
        const auto save = inspect_save_index(argv[2], index);
        if (!save.error.empty())
        {
            std::cerr << save.error << '\n';
            return 1;
        }
        std::cout << "Save plugins: " << save.plugins.size() << '\n'
                  << "FormID table at " << save.formTableOffset << ", "
                  << save.formCount << " entries\n";
        if (save.selectedFormId)
            std::cout << "FormID at index " << *index << ": 0x"
                      << std::hex << *save.selectedFormId << std::dec << '\n';
        return 0;
    }
    if (argc >= 4 && command == "--index-loaded-forms")
    {
        FormId requested{};
        if (!parse_form_id(argv[2], requested))
        {
            std::cerr << "Expected a 32-bit hexadecimal FormID\n";
            return 2;
        }
        const std::vector<std::string> paths(argv + 3, argv + argc);
        const auto result = index_loaded_forms(paths, requested);
        if (!result.error.empty())
        {
            std::cerr << result.error << '\n';
            return 1;
        }
        std::cout << "Indexed " << result.liveCount << " loaded forms (" << result.overrides
                  << " overrides)\n";
        if (result.winner)
        {
            const auto payload = read_plugin_record(paths[result.winnerSource], result.winner->record);
            if (!payload.error.empty())
            {
                std::cerr << payload.error << '\n';
                return 1;
            }
            const auto subrecords = index_plugin_subrecords(payload.bytes);
            if (!subrecords.error.empty())
            {
                std::cerr << subrecords.error << '\n';
                return 1;
            }
            std::cout << "Winning record in " << result.winner->plugin << ", payload at 0x"
                      << std::hex << result.winner->record.payloadOffset << std::dec << '\n';
            std::cout << "Decoded " << payload.bytes.size() << " bytes in "
                      << subrecords.fields.size() << " subrecords\n";
            const auto& type = result.winner->record.type;
            if (std::string_view(type.data(), type.size()) == "GMST")
            {
                const auto setting = decode_game_setting(payload.bytes);
                if (!setting.error.empty())
                {
                    std::cerr << setting.error << '\n';
                    return 1;
                }
                std::cout << "Setting " << setting.key << " = ";
                std::visit([](const auto& value) { std::cout << value; }, setting.value);
                std::cout << '\n';
            }
            else if (std::string_view(type.data(), type.size()) == "FACT")
            {
                const auto faction = decode_plugin_faction(payload.bytes);
                if (!faction.error.empty())
                {
                    std::cerr << faction.error << '\n';
                    return 1;
                }
                if (faction.factionFlags)
                    std::cout << "Faction flags: 0x" << std::hex << *faction.factionFlags << std::dec << '\n';
                std::cout << "Plugin faction reactions: " << faction.reactions.size() << '\n';
            }
        }
        return 0;
    }

    if (argc == 3 && command == "--index-stats")
    {
        register_builtin_forms();
        const auto index = index_plugin(argv[2]);
        if (!index.error.empty())
        {
            std::cerr << index.error << '\n';
            return 1;
        }

        // The ids are file-local: for the master (compile index 0) they are also the runtime ids.
        const bool fileIsMaster = (index.metadata.header.recordFlags & kFormMasterFlag) != 0;
        struct StatJob
        {
            StatFields fields;
        };
        const auto make_stat = [](void* memory, void* user) -> FormBase* {
            auto* job = static_cast<StatJob*>(user);
            return new (memory) TESObjectSTAT(std::move(job->fields));
        };

        FormRegistry registry;
        std::size_t records = 0, loaded = 0, failed = 0, withEditorId = 0, withBounds = 0, withModel = 0;
        std::string firstError;
        std::string sample;
        FormId firstMissingBounds = 0;
        FormId firstMissingModel = 0;

        for (const auto& record : index.records)
        {
            if (std::string_view(record.type.data(), record.type.size()) != "STAT")
                continue;
            ++records;

            const auto payload = read_plugin_record(argv[2], record);
            if (!payload.error.empty())
            {
                ++failed;
                if (firstError.empty())
                    firstError = payload.error;
                continue;
            }
            auto fields = decode_stat(payload.bytes.data(), payload.bytes.size());
            if (!fields.error.empty())
            {
                ++failed;
                if (firstError.empty())
                    firstError = fields.error;
                continue;
            }

            auto editorId = fields.editorId;
            const bool hasBounds = fields.bounds.present;
            const bool hasModel = !fields.model.empty();
            StatJob job{std::move(fields)};
            const auto flags = loaded_form_flags(record.flags, false, fileIsMaster, true);
            const auto handle = registry.create(record.formId, TESObjectSTAT::kFormType, flags, sizeof(TESObjectSTAT), make_stat, &job);
            if (handle == kInvalidHandle)
            {
                ++failed;
                if (firstError.empty())
                    firstError = "registry refused a stat";
                continue;
            }
            ++loaded;
            if (hasBounds)
                ++withBounds;
            else if (firstMissingBounds == 0)
                firstMissingBounds = record.formId;
            if (hasModel)
                ++withModel;
            else if (firstMissingModel == 0)
                firstMissingModel = record.formId;
            if (!editorId.empty() && registry.set_editor_id(handle, editorId))
                ++withEditorId;
            if (sample.empty())
            {
                auto* stat = static_cast<TESObjectSTAT*>(registry.get(handle));
                char line[512];
                std::snprintf(line, sizeof(line), "0x%08x flags 0x%x \"%s\" %s radius %.3f", record.formId,
                              stat->form_flags(), editorId.c_str(),
                              stat->model().c_str(), stat->bounds().radius());
                sample = line;
            }
        }

        std::cout << "STAT records: " << records << ", loaded " << loaded << ", failed " << failed << '\n'
                  << "with editor ID: " << withEditorId << ", with bounds: " << withBounds
                  << ", with model: " << withModel << '\n';
        if (!firstError.empty())
            std::cout << "first failure: " << firstError << '\n';
        if (!sample.empty())
            std::cout << "sample: " << sample << '\n';
        if (firstMissingBounds)
            std::cout << "first stat without OBND: 0x" << std::hex << firstMissingBounds << std::dec << '\n';
        if (firstMissingModel)
            std::cout << "first stat without MODL: 0x" << std::hex << firstMissingModel << std::dec << '\n';

        // Deletion is the engine's sequence, run here over every form so the run ends with nothing live.
        std::size_t destroyed = 0;
        for (const auto id : registry.ids())
            if (registry.destroy_by_id(id))
                ++destroyed;
        registry.flush_deletions();
        std::cout << "destroyed " << destroyed << " forms, arena live bytes " << registry.arena().live_bytes()
                  << '\n';
        return failed == 0 && destroyed == loaded && registry.arena().live_bytes() == 0 ? 0 : 1;
    }

    if (argc == 3 && command == "--check-ported-forms")
    {
        register_builtin_forms();
        const auto index = index_plugin(argv[2]);
        if (!index.error.empty())
        {
            std::cerr << index.error << '\n';
            return 1;
        }

        std::array<std::size_t, form_type::kCount> decoded{};
        std::array<std::size_t, form_type::kCount> rejected{};
        std::size_t supportedRecords = 0;
        std::size_t failures = 0;
        std::string firstError;
        std::vector<std::string> rejectedRecords;
        for (const auto& record : index.records)
        {
            const auto type = form_type::from_signature(
                static_cast<std::uint8_t>(record.type[0]) |
                (static_cast<std::uint32_t>(static_cast<std::uint8_t>(record.type[1])) << 8) |
                (static_cast<std::uint32_t>(static_cast<std::uint8_t>(record.type[2])) << 16) |
                (static_cast<std::uint32_t>(static_cast<std::uint8_t>(record.type[3])) << 24));
            const auto size = port_form_size(type);
            if (size == 0 || !form_constructor(type))
                continue;

            ++supportedRecords;
            const auto payload = read_plugin_record(argv[2], record);
            if (!payload.error.empty())
            {
                ++rejected[type];
                ++failures;
                if (firstError.empty())
                    firstError = std::string(record.type.data(), record.type.size()) + ": " + payload.error;
                std::ostringstream detail;
                detail << std::string(record.type.data(), record.type.size()) << " 0x" << std::hex << record.formId;
                rejectedRecords.push_back(detail.str());
                continue;
            }

            std::vector<std::max_align_t> storage((size + sizeof(std::max_align_t) - 1) / sizeof(std::max_align_t));
            const char* error = nullptr;
            auto* form = construct_form(type, storage.data(), payload.bytes.data(), payload.bytes.size(), &error);
            if (!form)
            {
                ++rejected[type];
                ++failures;
                if (firstError.empty())
                    firstError = std::string(record.type.data(), record.type.size()) + ": " +
                                 (error ? error : "constructor rejected record");
                std::ostringstream detail;
                detail << std::string(record.type.data(), record.type.size()) << " 0x" << std::hex << record.formId;
                rejectedRecords.push_back(detail.str());
                continue;
            }
            ++decoded[type];
            // Explicit destructor call through the base pointer: virtual, so the most-derived destructor runs and
            // no deallocation happens (the storage belongs to the caller).
            form->~FormBase();
        }

        std::cout << "Supported retail records: " << supportedRecords << ", decoded: " << (supportedRecords - failures)
                  << ", rejected: " << failures << '\n';
        for (std::uint8_t type = 0; type < form_type::kCount; ++type)
        {
            if (decoded[type] || rejected[type])
                std::cout << form_type::name(type) << ": " << decoded[type] << " decoded, " << rejected[type]
                          << " rejected\n";
        }
        if (!firstError.empty())
            std::cerr << "First rejection: " << firstError << '\n';
        for (const auto& rejectedRecord : rejectedRecords)
            std::cerr << "Rejected record: " << rejectedRecord << '\n';
        return failures == 0 ? 0 : 1;
    }

    if (argc >= 3 && command == "--index-loaded-stats")
    {
        register_builtin_forms();
        const std::vector<std::string> paths(argv + 2, argv + argc);
        FormRegistry registry;
        const auto stats = load_order_stats(registry, paths);
        if (!stats.error.empty())
        {
            std::cerr << stats.error << '\n';
            return 1;
        }
        std::cout << "plugins: " << stats.plugins << ", STAT records: " << stats.records
                  << ", created: " << stats.created << ", overrides: " << stats.overrides << ", deleted: " << stats.deleted << ", partial: " << stats.partial
                  << ", failed: " << stats.failed << ", type mismatches: " << stats.typeMismatches
                  << ", reserved ids: " << stats.reservedIds << '\n';
        if (!stats.firstError.empty())
            std::cout << "first failure: " << stats.firstError << '\n';
        std::cout << "live forms: " << registry.live_forms() << '\n';

        std::size_t destroyed = 0;
        for (const auto id : registry.ids())
            if (registry.destroy_by_id(id))
                ++destroyed;
        registry.flush_deletions();
        std::cout << "destroyed " << destroyed << " forms, arena live bytes " << registry.arena().live_bytes()
                  << '\n';
        return stats.failed == 0 && stats.typeMismatches == 0 && registry.live_forms() == 0 &&
                       registry.arena().live_bytes() == 0
                   ? 0
                   : 1;
    }

    if (argc == 4 && command == "--index-forms")
    {
        // A generic validator: any type that registered a constructor and a port size, loaded from one plugin.
        register_builtin_forms();
        if (std::string_view(argv[3]).size() != 4)
        {
            std::cerr << "Expected a four-character record signature\n";
            return 2;
        }
        char sig[5] = {argv[3][0], argv[3][1], argv[3][2], argv[3][3], 0};
        const std::uint8_t formType = form_type::from_signature(form_type::pack_signature(sig));
        const auto portSize = port_form_size(formType);
        const auto construct = form_constructor(formType);
        if (!construct || portSize == 0)
        {
            std::cerr << "Type " << sig << " has no ported constructor with a size\n";
            return 1;
        }

        const auto index = index_plugin(argv[2]);
        if (!index.error.empty())
        {
            std::cerr << index.error << '\n';
            return 1;
        }
        const bool fileIsMaster = (index.metadata.header.recordFlags & kFormMasterFlag) != 0;

        struct FormJob
        {
            const void* payload;
            std::size_t bytes;
            FormConstructor construct;
        };
        const auto run = [](void* memory, void* user) -> FormBase* {
            auto* job = static_cast<FormJob*>(user);
            return job->construct(memory, job->payload, job->bytes);
        };

        FormRegistry registry;
        std::size_t records = 0, loaded = 0, failed = 0, duplicates = 0;
        std::string firstError;
        std::string sample;

        for (const auto& record : index.records)
        {
            if (record.type != std::array<char, 4>{sig[0], sig[1], sig[2], sig[3]})
                continue;
            ++records;
            const auto payload = read_plugin_record(argv[2], record);
            if (!payload.error.empty())
            {
                ++failed;
                if (firstError.empty())
                    firstError = payload.error;
                continue;
            }
            if (registry.find(record.formId))
            {
                ++duplicates;
                continue;
            }
            FormJob job{payload.bytes.data(), payload.bytes.size(), construct};
            const auto flags = loaded_form_flags(record.flags, false, fileIsMaster, true);
            const auto handle = registry.create(record.formId, formType, flags, portSize, run, &job);
            if (handle == kInvalidHandle)
            {
                ++failed;
                if (firstError.empty())
                {
                    char reason[96];
                    std::snprintf(reason, sizeof(reason), "constructor rejected record 0x%08x", record.formId);
                    firstError = reason;
                }
                continue;
            }
            ++loaded;
            if (sample.empty())
            {
                char line[256];
                std::snprintf(line, sizeof(line), "0x%08x type %u flags 0x%x bytes %zu", record.formId, formType,
                              flags, registry.arena().bytes_of(registry.get(handle)));
                sample = line;
            }
        }

        std::cout << sig << " records: " << records << ", loaded " << loaded << ", failed " << failed
                  << ", duplicates " << duplicates << '\n';
        if (!firstError.empty())
            std::cout << "first failure: " << firstError << '\n';
        if (!sample.empty())
            std::cout << "sample: " << sample << '\n';

        std::size_t destroyed = 0;
        for (const auto id : registry.ids())
            if (registry.destroy_by_id(id))
                ++destroyed;
        registry.flush_deletions();
        std::cout << "destroyed " << destroyed << " forms, arena live bytes " << registry.arena().live_bytes()
                  << '\n';
        return failed == 0 && destroyed == loaded && registry.arena().live_bytes() == 0 ? 0 : 1;
    }

    if (argc >= 4 && command == "--find-loaded-form")
    {
        FormId requested{};
        if (!parse_form_id(argv[2], requested))
        {
            std::cerr << "Expected a 32-bit hexadecimal FormID\n";
            return 2;
        }
        const auto result = find_loaded_form({argv + 3, argv + argc}, requested);
        if (!result.error.empty())
        {
            std::cerr << result.error << '\n';
            return 1;
        }
        std::cout << "Found " << result.matches.size() << " plugin records\n";
        for (const auto& match : result.matches)
        {
            const auto& record = match.record;
            std::cout << (&match == &result.matches.back() ? "Winning " : "Overridden ")
                      << std::string_view(record.type.data(), record.type.size()) << " in " << match.plugin
                      << ", file-local ID 0x" << std::hex << record.formId
                      << ", payload at 0x" << record.payloadOffset << std::dec << '\n';
        }
        return 0;
    }

    if (argc >= 4 && command == "--resolve-plugin-form")
    {
        FormId requested{};
        if (!parse_form_id(argv[2], requested))
        {
            std::cerr << "Expected a 32-bit hexadecimal FormID\n";
            return 2;
        }
        const auto result = resolve_plugin_form_id({argv + 3, argv + argc}, requested);
        if (!result.error.empty())
        {
            std::cerr << result.error << '\n';
            return 1;
        }
        std::cout << "Resolved FormID 0x" << std::hex << result.formId << std::dec
                  << " (" << result.owner << ")\n";
        return 0;
    }
    if (argc >= 4 && command == "--find-loaded-setting")
    {
        const auto settings = load_game_settings({argv + 3, argv + argc});
        if (!settings.error.empty())
        {
            std::cerr << settings.error << '\n';
            return 1;
        }
        const auto found = settings.entries.find(argv[2]);
        if (found == settings.entries.end())
        {
            std::cerr << "Setting not found\n";
            return 1;
        }
        std::cout << "Loaded " << settings.entries.size() << " game settings\n";
        std::cout << found->first << " = ";
        std::visit([](const auto& value) { std::cout << value; }, found->second.value);
        std::cout << " (" << found->second.source << ")\n";
        return 0;
    }

    if (argc == 3 && command == "--check-plugin-settings")
    {
        const auto index = index_plugin(argv[2]);
        if (!index.error.empty())
        {
            std::cerr << index.error << '\n';
            return 1;
        }
        std::array<std::size_t, 3> counts{};
        std::size_t failures = 0;
        for (const auto& record : index.records)
        {
            if (std::string_view(record.type.data(), record.type.size()) != "GMST")
                continue;
            const auto payload = read_plugin_record(argv[2], record);
            const auto setting = payload.error.empty() ? decode_game_setting(payload.bytes)
                                                       : GameSettingRecord{{}, {}, payload.error};
            if (!setting.error.empty())
            {
                std::cerr << "GMST 0x" << std::hex << record.formId << std::dec << ": " << setting.error << '\n';
                ++failures;
                continue;
            }
            ++counts[setting.value.index()];
        }
        std::cout << "Decoded GMST records: " << counts[0] << " integer, " << counts[1]
                  << " float, " << counts[2] << " string, " << failures << " failed\n";
        return failures == 0 ? 0 : 1;
    }

    const bool readPayload = command == "--read-plugin-record";
    if (((argc == 3 || argc == 4) && command == "--index-plugin") || (argc == 4 && readPayload))
    {
        FormId requested{};
        if (argc == 4 && !parse_form_id(argv[3], requested))
        {
            std::cerr << "Expected a 32-bit hexadecimal FormID\n";
            return 2;
        }
        const auto started = read_monitor_ticks();
        const auto index = index_plugin(argv[2]);
        log_monitor_ticks("Plugin index", started, read_monitor_ticks());
        if (!index.error.empty())
        {
            std::cerr << index.error << '\n';
            if (g_log) g_log << index.error << std::endl;
            return 1;
        }
        std::cout << "Indexed " << index.records.size() << " records in "
                  << index.groupCount << " groups\n";
        if (argc == 4)
        {
            auto match = std::lower_bound(index.records.begin(), index.records.end(), requested,
                                          [](const PluginRecord& record, FormId id) { return record.formId < id; });
            if (match == index.records.end() || match->formId != requested)
            {
                std::cerr << "FormID not found in this plugin\n";
                return 1;
            }
            for (; match != index.records.end() && match->formId == requested; ++match)
            {
                std::cout << std::string_view(match->type.data(), match->type.size())
                          << " payload at 0x" << std::hex << match->payloadOffset
                          << ", flags 0x" << match->flags << std::dec
                          << ", " << match->payloadSize << " bytes\n";
                if (readPayload)
                {
                    const auto payload = read_plugin_record(argv[2], *match);
                    if (!payload.error.empty())
                    {
                        std::cerr << payload.error << '\n';
                        return 1;
                    }
                    std::cout << "Read " << payload.bytes.size() << " decoded bytes\n";
                    const auto fields = index_plugin_subrecords(payload.bytes);
                    if (!fields.error.empty())
                    {
                        std::cerr << fields.error << '\n';
                        return 1;
                    }
                    for (const auto& field : fields.fields)
                        std::cout << "  " << std::string_view(field.type.data(), field.type.size())
                                  << " at +" << field.payloadOffset << ", " << field.payloadSize << " bytes\n";
                }
            }
        }
        return 0;
    }

    if (argc == 3 && std::string(argv[1]) == "--inspect-plugin")
    {
        const auto result = read_plugin_header(argv[2]);
        if (!result.valid)
        {
            std::cerr << result.error << '\n';
            if (g_log) g_log << result.error << std::endl;
            return 1;
        }
        std::ostringstream report;
        report << "TES4 header valid\n"
               << "Format version: " << std::fixed << std::setprecision(2) << result.header.formatVersion << '\n'
               << "Records: " << result.header.recordCount << '\n'
               << "Next object ID: 0x" << std::hex << result.header.nextObjectId << std::dec << '\n'
               << "Form ID: 0x" << std::hex << result.header.formId << std::dec << '\n'
               << "Record flags: 0x" << std::hex << result.header.recordFlags << std::dec << '\n'
               << "Masters: " << result.header.masters.size();
        for (const auto& master : result.header.masters)
            report << '\n' << "  " << master.name << " (" << master.declaredFileSize << " bytes)";
        std::cout << report.str() << '\n';
        if (g_log) g_log << report.str() << std::endl;
        return 0;
    }

    const bool listTracks = (argc == 5 || argc == 6) && command == "--inspect-nif-entry" &&
        std::string_view(argv[4]) == "--tracks";
    const bool sampleSpline = argc == 7 && command == "--inspect-nif-entry" &&
        std::string_view(argv[4]) == "--sample-spline";
    if ((argc == 4 && command == "--read-bsa-entry") ||
        ((argc == 4 || argc == 5 || listTracks || sampleSpline) && command == "--inspect-nif-entry"))
    {
        std::optional<std::uint32_t> nodeBlock;
        const bool listNodes = argc == 5 && std::string_view(argv[4]) == "--nodes";
        if (argc == 5 && !listNodes && !listTracks)
        {
            const std::string_view arg(argv[4]);
            std::uint32_t number{};
            const auto end = arg.data() + arg.size();
            const auto parsed = std::from_chars(arg.data(), end, number);
            if (parsed.ec != std::errc{} || parsed.ptr != end)
            {
                std::cerr << "Expected a decimal NiNode block index\n";
                return 2;
            }
            nodeBlock = number;
        }
        const auto archive = index_bsa_archive(argv[2]);
        if (!archive.valid)
        {
            std::cerr << archive.error << '\n';
            return 1;
        }
        const auto find_entry = [&](std::string wanted) {
            path_standardize(wanted.data());
            path_remove_dot_slash(wanted.data());
            wanted.resize(std::char_traits<char>::length(wanted.c_str()));
            return find_bsa_entry(archive, wanted);
        };
        const auto* found = find_entry(argv[3]);
        if (!found)
        {
            std::cerr << "BSA entry not found\n";
            return 1;
        }
        const auto started = read_monitor_ticks();
        const auto content = read_bsa_entry(argv[2], archive.info, *found);
        log_monitor_ticks("BSA entry read", started, read_monitor_ticks());
        if (!content.valid)
        {
            std::cerr << content.error << '\n';
            return 1;
        }
        std::cout << "Read " << content.bytes.size() << " bytes from " << found->path << '\n';
        if (command == "--inspect-nif-entry")
        {
            const auto index = index_nif(content.bytes);
            if (!index.error.empty())
            {
                std::cerr << index.error << '\n';
                return 1;
            }
            std::cout << "Bethesda version " << index.bethesdaVersion << ", " << index.blocks.size()
                      << " blocks, " << index.types.size() << " types, " << index.roots.size() << " root slots\n";
            if (sampleSpline)
            {
                std::uint32_t block{};
                float time{};
                const auto parse = [](std::string_view value, auto& out) {
                    const auto end = value.data() + value.size();
                    const auto parsed = std::from_chars(value.data(), end, out);
                    return parsed.ec == std::errc{} && parsed.ptr == end;
                };
                if (!parse(argv[5], block) || !parse(argv[6], time))
                {
                    std::cerr << "Expected a decimal interpolator block and sample time\n";
                    return 2;
                }
                const auto sample = sample_nif_comp_transform(content.bytes, index, block, time);
                if (!sample.error.empty())
                {
                    std::cerr << sample.error << '\n';
                    return 1;
                }
                if (sample.hasTranslation)
                    std::cout << "Translation: " << sample.translation[0] << ' ' << sample.translation[1]
                              << ' ' << sample.translation[2] << '\n';
                if (sample.hasRotation)
                    std::cout << "Rotation (WXYZ): " << sample.rotation[0] << ' ' << sample.rotation[1]
                              << ' ' << sample.rotation[2] << ' ' << sample.rotation[3] << '\n';
                if (sample.hasScale)
                    std::cout << "Scale: " << sample.scale << '\n';
                return 0;
            }
            if (nodeBlock || listNodes || listTracks || (index.bethesdaVersion >= 28 && index.bethesdaVersion <= 34))
            {
                const auto scene = read_nif_node_links(content.bytes, index);
                if (!scene.error.empty())
                {
                    std::cerr << scene.error << '\n';
                    return 1;
                }
                std::size_t childSlots = 0;
                for (const auto& node : scene.nodes)
                    childSlots += node->children.size();
                std::cout << "Validated " << childSlots << " child slots in "
                          << scene.nodes.size() << " supported node blocks and "
                          << scene.shapes.size() << " geometry blocks\n";
                if (listNodes)
                {
                    for (const auto& node : scene.nodes)
                        std::cout << "Block " << node->node << ": " << node->runtime_type().name
                                  << ", " << node->children.size() << " child slots\n";
                    for (const auto& shape : scene.shapes)
                        std::cout << "Block " << shape->node << ": " << shape->runtime_type().name << '\n';
                }
                if (nodeBlock)
                {
                    const auto* node = scene.find(*nodeBlock);
                    if (!node)
                    {
                        std::cerr << "Block is missing or is not a supported scene object\n";
                        return 1;
                    }
                    std::cout << "Runtime type:";
                    for (auto* type = &node->runtime_type(); type; type = type->base)
                        std::cout << ' ' << type->name;
                    std::cout << '\n';
                    if (&node->runtime_type() == &fnv64::niSwitchNodeType)
                    {
                        const auto& switchNode = static_cast<const NifSwitchNode&>(*node);
                        std::cout << "Active child slot: " << switchNode.activeChild
                                  << ", switch flags: 0x" << std::hex << switchNode.switchFlags << std::dec << '\n';
                    }
                    if (&node->runtime_type() == &fnv64::niBillboardNodeType)
                    {
                        const auto& billboard = static_cast<const NifBillboardNode&>(*node);
                        std::cout << "Billboard flags: 0x" << std::hex << billboard.billboardFlags << std::dec << '\n';
                    }
                    if (&node->runtime_type() == &fnv64::niSortAdjustNodeType)
                        std::cout << "Sorting mode: " << static_cast<const NifSortAdjustNode&>(*node).sortingMode << '\n';
                    if (&node->runtime_type() == &fnv64::niTriShapeType)
                    {
                        const auto& shape = static_cast<const NifTriShape&>(*node);
                        const auto printLink = [](const char* label, std::uint32_t block) {
                            std::cout << label;
                            if (block == 0xffffffffu)
                                std::cout << "none\n";
                            else
                                std::cout << block << '\n';
                        };
                        printLink("Geometry data block: ", shape.dataBlock);
                        printLink("Skin block: ", shape.skinBlock);
                        std::uint32_t vertexCount = 0x10000u;
                        NifTriShapeData geometry;
                        if (shape.dataBlock != 0xffffffffu)
                        {
                            geometry = read_nif_tri_shape_data(content.bytes, index, shape.dataBlock);
                            if (!geometry.error.empty())
                            {
                                std::cerr << geometry.error << '\n';
                                return 1;
                            }
                            vertexCount = geometry.vertexCount;
                            std::cout << "Geometry: " << geometry.vertices.size() << " vertices, "
                                      << geometry.triangles.size() << " triangles, "
                                      << geometry.normals.size() << " normals, " << geometry.uv.size() << " UVs\n";
                            std::cout << "Bounding sphere: " << geometry.boundCenter.x << ' '
                                      << geometry.boundCenter.y << ' ' << geometry.boundCenter.z
                                      << ", radius " << geometry.boundRadius << '\n';
                        }
                        if (shape.skinBlock != 0xffffffffu)
                        {
                            const auto skin = read_nif_skin(content.bytes, index, shape.skinBlock, vertexCount);
                            if (!skin.error.empty())
                            {
                                std::cerr << skin.error << '\n';
                                return 1;
                            }
                            printLink("Skeleton root block: ", skin.skeletonRoot);
                            printLink("Skin partition block: ", skin.partitionBlock);
                            std::size_t weightCount = 0;
                            for (const auto& bone : skin.bones)
                                weightCount += bone.weights.size();
                            std::cout << "Skin: " << skin.bones.size() << " bones, " << weightCount
                                      << " vertex weights, " << skin.bodyParts.size() << " body parts\n";
                            std::size_t mappedVertices = 0;
                            for (const auto& part : skin.partitions)
                                mappedVertices += part.vertexMap.size();
                            std::cout << "Skin partitions: " << skin.partitions.size() << ", "
                                      << mappedVertices << " vertex map entries\n";
                            if (!geometry.vertices.empty())
                            {
                                const auto deformed = deform_nif_skin(scene, geometry, skin);
                                if (!deformed.error.empty())
                                    std::cout << "CPU skinning unavailable: " << deformed.error << '\n';
                                else
                                {
                                    float maxDisplacement = 0.0f;
                                    for (std::size_t i = 0; i < deformed.vertices.size(); ++i)
                                        maxDisplacement = std::max(maxDisplacement,
                                            length(deformed.vertices[i] - geometry.vertices[i]));
                                    std::cout << "CPU skinning: " << deformed.weightedVertexCount << " of "
                                              << deformed.vertices.size() << " vertices weighted, max displacement "
                                              << maxDisplacement << '\n';
                                }
                                if (!skin.partitions.empty())
                                {
                                    const auto partitioned = deform_nif_skin_partitions(scene, geometry, skin);
                                    if (!partitioned.error.empty())
                                        std::cout << "Partition skinning unavailable: " << partitioned.error << '\n';
                                    else
                                    {
                                        std::cout << "Partition skinning: " << partitioned.weightedVertexCount
                                                  << " of " << partitioned.vertices.size() << " vertices weighted";
                                        if (deformed.error.empty())
                                        {
                                            float maxDifference = 0.0f;
                                            for (std::size_t i = 0; i < partitioned.vertices.size(); ++i)
                                            {
                                                const auto source = partitioned.sourceVertices[i];
                                                maxDifference = std::max(maxDifference,
                                                    length(partitioned.vertices[i] - deformed.vertices[source]));
                                            }
                                            std::cout << ", max difference from per-bone weights " << maxDifference;
                                        }
                                        std::cout << '\n';
                                    }
                                }
                            }
                        }
                    }
                    const auto& local = node->local;
                    std::cout << "Node " << node->node << " flags 0x" << std::hex << node->flags << std::dec
                              << "\nTranslation: " << local.translation[0] << ' ' << local.translation[1]
                              << ' ' << local.translation[2] << "\nRotation:";
                    for (const auto component : local.rotation)
                        std::cout << ' ' << component;
                    std::cout << "\nScale: " << local.scale << '\n';
                    const auto world = nif_node_world_transform(scene, node->node);
                    if (!world.error.empty())
                    {
                        std::cerr << world.error << '\n';
                        return 1;
                    }
                    if (world.rooted)
                    {
                        std::cout << "World translation: " << world.transform.translation[0] << ' '
                                  << world.transform.translation[1] << ' ' << world.transform.translation[2]
                                  << "\nWorld rotation:";
                        for (const auto component : world.transform.rotation)
                            std::cout << ' ' << component;
                        std::cout << "\nWorld scale: " << world.transform.scale << '\n';
                    }
                    else
                    {
                        std::cout << "World transform unavailable: supported node chain does not reach a file root\n";
                    }
                }
                const auto animation = read_nif_animation_links(content.bytes, index);
                if (!animation.error.empty())
                {
                    std::cerr << animation.error << '\n';
                    return 1;
                }
                if (!animation.sequences.empty())
                {
                    std::size_t tracks = 0;
                    for (const auto& sequence : animation.sequences)
                        tracks += sequence.tracks.size();
                    std::cout << "Validated " << tracks << " tracks in "
                              << animation.sequences.size() << " controller sequences\n";
                }
                if (listTracks)
                {
                    NifIndex meshIndex;
                    NifSceneLinks meshScene;
                    if (argc == 6)
                    {
                        const auto* target = find_entry(argv[5]);
                        if (!target)
                        {
                            std::cerr << "Target mesh entry not found\n";
                            return 1;
                        }
                        const auto mesh = read_bsa_entry(argv[2], archive.info, *target);
                        if (!mesh.valid)
                        {
                            std::cerr << mesh.error << '\n';
                            return 1;
                        }
                        meshIndex = index_nif(mesh.bytes);
                        meshScene = read_nif_node_links(mesh.bytes, meshIndex);
                        if (!meshScene.error.empty())
                        {
                            std::cerr << meshScene.error << '\n';
                            return 1;
                        }
                    }
                    for (const auto& sequence : animation.sequences)
                    {
                        const auto targets = argc == 6 ? resolve_nif_track_targets(sequence, index, meshScene, meshIndex)
                                                       : resolve_nif_track_targets(sequence, index, scene, index);
                        std::cout << "Sequence " << index.string_at(sequence.name) << " [" << sequence.start
                                  << ", " << sequence.stop << "], frequency " << sequence.frequency << '\n';
                        std::size_t matched = 0;
                        for (std::size_t i = 0; i < targets.size(); ++i)
                        {
                            const auto& track = sequence.tracks[i];
                            const auto& target = targets[i];
                            std::cout << "  " << index.string_at(track.nodeName)
                                      << " [" << index.string_at(track.controllerType) << ']';
                            if (track.interpolator < index.blocks.size())
                                std::cout << ' ' << index.types[index.blocks[track.interpolator].typeIndex]
                                          << " block " << track.interpolator;
                            if (target.status == NifTargetStatus::matched)
                            {
                                std::cout << " -> block " << target.block;
                                ++matched;
                            }
                            else
                                std::cout << (target.status == NifTargetStatus::ambiguous ? " (ambiguous)" : " (unresolved)");
                            std::cout << '\n';
                        }
                        std::cout << "Matched " << matched << " of " << targets.size() << " track targets\n";
                    }
                }
            }
        }
        return 0;
    }

    if (argc != 2)
    {
        std::cerr << "Usage: fnv64_x64 <Fallout New Vegas Data directory>\n"
                  << "       fnv64_x64 --inspect-plugin <plugin.esm|plugin.esp>\n"
                  << "       fnv64_x64 --inspect-save <save.fos> [decimal-table-index]\n"
                  << "       fnv64_x64 --index-save-changes <save.fos>\n"
                  << "       fnv64_x64 --find-save-changes <save.fos> <hex-form-id>\n"
                  << "       fnv64_x64 --verify-save-change-headers <save.fos>\n"
                  << "       fnv64_x64 --read-save-changes <save.fos> <hex-form-id> [active-plugin-names...]\n"
                  << "       fnv64_x64 --verify-save-factions <save.fos>\n"
                  << "       fnv64_x64 --restore-save-faction <save.fos> <hex-form-id> <plugins-in-order...>\n"
                  << "       fnv64_x64 --restore-save-reference <save.fos> <hex-form-id> <plugins-in-order...>\n"
                  << "       fnv64_x64 --check-virtual-pages\n"
                  << "       fnv64_x64 --check-crash-dump\n"
                  << "       fnv64_x64 --remap-save-form <save.fos> <hex-form-id> <active-plugin-names...>\n"
                  << "       fnv64_x64 --pack-save-ref <hex-table-index-or-created-id>\n"
                  << "       fnv64_x64 --resolve-save-ref <save.fos> <hex-reference> [hex-reference ...]\n"
                  << "       fnv64_x64 --find-save-ref-record <save.fos> <hex-reference> <plugins-in-order...>\n"
                  << "       fnv64_x64 --index-plugin <plugin.esm|plugin.esp> [hex-form-id]\n"
                  << "       fnv64_x64 --read-plugin-record <plugin.esm|plugin.esp> <hex-form-id>\n"
                  << "       fnv64_x64 --check-plugin-settings <plugin.esm|plugin.esp>\n"
                  << "       fnv64_x64 --find-loaded-setting <key> <plugins-in-order...>\n"
                  << "       fnv64_x64 --resolve-plugin-form <hex-form-id> <plugins-in-order...>\n"
                  << "       fnv64_x64 --find-loaded-form <hex-form-id> <plugins-in-order...>\n"
                  << "       fnv64_x64 --index-loaded-forms <hex-form-id> <plugins-in-order...>\n"
                  << "       fnv64_x64 --index-stats <plugin.esm>\n"
                  << "       fnv64_x64 --index-forms <plugin.esm> <SIGNATURE>\n"
                  << "       fnv64_x64 --check-ported-forms <plugin.esm>\n"
                  << "       fnv64_x64 --index-loaded-stats <plugins-in-order...>\n"
                  << "       fnv64_x64 --inspect-bsa <archive.bsa>\n"
                  << "       fnv64_x64 --list-bsa <archive.bsa>\n"
                  << "       fnv64_x64 --check-bsa <archive.bsa>\n"
        << "       fnv64_x64 --vfs-read <Data directory> <virtual path>\n"
        << "       fnv64_x64 --load-order <Data directory> [plugins.txt]\n";
        std::cerr << "       fnv64_x64 --read-bsa-entry <archive.bsa> <entry-path>\n";
        std::cerr << "       fnv64_x64 --inspect-nif-entry <archive.bsa> <mesh.nif|animation.kf> [decimal-node-block|--nodes]\n";
        std::cerr << "       fnv64_x64 --inspect-nif-entry <archive.bsa> <mesh.nif|animation.kf> --tracks [target-mesh.nif]\n";
        std::cerr << "       fnv64_x64 --inspect-nif-entry <archive.bsa> <mesh.nif|animation.kf> --sample-spline <block> <time>\n";
        return 2;
    }

    const fs::path dataDirectory = fs::u8path(argv[1]);
    std::error_code error;
    if (!fs::is_directory(dataDirectory, error))
    {
        std::cerr << "Not a readable Data directory: " << dataDirectory.u8string();
        if (error)
            std::cerr << " (" << error.message() << ')';
        std::cerr << '\n';
        if (g_log) g_log << "Not a readable Data directory: " << dataDirectory.u8string() << std::endl;
        return 2;
    }

    std::size_t regularFiles = 0;
    std::size_t directories = 0;
    std::uintmax_t totalBytes = 0;

    fs::recursive_directory_iterator it(dataDirectory, fs::directory_options::skip_permission_denied, error);
    const fs::recursive_directory_iterator end;
    for (; it != end; it.increment(error))
    {
        if (error)
        {
            std::cerr << "Warning: skipped an entry: " << error.message() << '\n';
            error.clear();
            continue;
        }

        const auto status = it->symlink_status(error);
        if (error)
        {
            error.clear();
            continue;
        }

        if (fs::is_symlink(status))
        {
            it.disable_recursion_pending();
        }
        else if (fs::is_directory(status))
        {
            ++directories;
        }
        else if (fs::is_regular_file(status))
        {
            ++regularFiles;
            const auto bytes = it->file_size(error);
            if (!error)
                totalBytes += bytes;
            else
                error.clear();
        }
    }

    if (error)
    {
        std::cerr << "Could not finish scanning the Data directory: " << error.message() << '\n';
        return 1;
    }

    std::cout << "FNV64 x64 startup: filesystem access works\n"
              << "Pointer width: " << sizeof(void*) * 8 << " bits\n"
              << "Data directory: " << dataDirectory.u8string() << '\n'
              << "Subdirectories: " << directories << '\n'
              << "Regular files: " << regularFiles << '\n'
              << "Total file size: " << totalBytes << " bytes\n";
    if (g_log)
        g_log << "Data directory: " << dataDirectory.u8string() << "\n"
              << "Subdirectories: " << directories << "\n"
              << "Regular files: " << regularFiles << "\n"
              << "Total file size: " << totalBytes << " bytes" << std::endl;

    const auto basePlugin = dataDirectory / "FalloutNV.esm";
    if (fs::is_regular_file(basePlugin, error))
    {
        const auto settings = load_game_settings({basePlugin.u8string()});
        if (!settings.error.empty())
        {
            std::cerr << "Could not load base game settings: " << settings.error << '\n';
            if (g_log)
                g_log << "Could not load base game settings: " << settings.error << std::endl;
            return 1;
        }
        std::cout << "Loaded " << settings.entries.size() << " base game settings\n";
        if (g_log)
            g_log << "Loaded " << settings.entries.size() << " base game settings" << std::endl;
    }
    return 0;
}
