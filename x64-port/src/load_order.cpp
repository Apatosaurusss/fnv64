#include "load_order.hpp"

#include <algorithm>
#include <cctype>

namespace
{
char lower(char c)
{
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

bool equals_ignore_case(std::string_view a, std::string_view b)
{
    if (a.size() != b.size())
        return false;
    for (std::size_t i = 0; i < a.size(); ++i)
        if (lower(a[i]) != lower(b[i]))
            return false;
    return true;
}

bool starts_with_ignore_case(std::string_view text, std::string_view prefix)
{
    return text.size() >= prefix.size() && equals_ignore_case(text.substr(0, prefix.size()), prefix);
}

std::string_view trim(std::string_view text)
{
    while (!text.empty() && (text.front() == ' ' || text.front() == '\t' || text.front() == '\r'))
        text.remove_prefix(1);
    while (!text.empty() && (text.back() == ' ' || text.back() == '\t' || text.back() == '\r'))
        text.remove_suffix(1);
    return text;
}

// "DeadMoney.esm" -> "DeadMoney", which is the prefix of "DeadMoney - Main.bsa".
std::string_view stem_of(std::string_view name)
{
    const auto dot = name.find_last_of('.');
    return dot == std::string_view::npos ? name : name.substr(0, dot);
}

std::vector<std::string_view> lines_of(std::string_view text)
{
    if (text.substr(0, 3) == "\xEF\xBB\xBF")
        text.remove_prefix(3);
    std::vector<std::string_view> lines;
    while (!text.empty())
    {
        const auto end = text.find('\n');
        auto line = text.substr(0, end);
        if (!line.empty() && line.back() == '\r')
            line.remove_suffix(1);
        lines.push_back(line);
        if (end == std::string_view::npos)
            break;
        text.remove_prefix(end + 1);
    }
    return lines;
}
} // namespace

PluginListResult parse_plugin_list(std::string_view text)
{
    PluginListResult result;
    result.valid = true;

    std::vector<std::string> starred;
    std::vector<std::string> plain;
    for (auto line : lines_of(text))
    {
        line = trim(line);
        if (line.empty() || line.front() == '#')
            continue;
        const bool active = line.front() == '*';
        if (active)
            line = trim(line.substr(1));
        if (line.empty())
            continue;
        auto name = std::string(line);
        (active ? starred : plain).push_back(std::move(name));
    }

    // A mod manager writes every plugin and stars the enabled ones; the engine's own file lists only active plugins.
    result.plugins = starred.empty() ? std::move(plain) : std::move(starred);
    return result;
}

std::vector<std::string> parse_archive_list_value(std::string_view value)
{
    std::vector<std::string> archives;
    while (true)
    {
        const auto comma = value.find(',');
        const auto item = trim(value.substr(0, comma));
        if (!item.empty())
            archives.emplace_back(item);
        if (comma == std::string_view::npos)
            break;
        value.remove_prefix(comma + 1);
    }
    return archives;
}

std::vector<std::string> parse_archive_list(std::string_view iniText)
{
    for (auto line : lines_of(iniText))
    {
        const auto text = trim(line);
        constexpr std::string_view key = "SArchiveList=";
        if (text.size() >= key.size() && equals_ignore_case(text.substr(0, key.size()), key))
            return parse_archive_list_value(text.substr(key.size()));
    }
    return {};
}

LoadOrderResult resolve_load_order(const std::vector<std::string>& iniArchives,
                                   const std::vector<LoadOrderPlugin>& plugins,
                                   const std::vector<std::string>& archivesInData)
{
    LoadOrderResult result;

    auto present = [&](std::string_view name) {
        return std::find_if(archivesInData.begin(), archivesInData.end(), [&](const std::string& candidate) {
                   return equals_ignore_case(candidate, name);
               }) != archivesInData.end();
    };
    auto add = [&](const std::string& name) {
        const bool known = std::find_if(result.archives.begin(), result.archives.end(), [&](const std::string& existing) {
                               return equals_ignore_case(existing, name);
                           }) != result.archives.end();
        if (!known)
            result.archives.push_back(name);
    };

    for (const auto& archive : iniArchives)
    {
        if (present(archive))
            add(archive);
        else
            result.missing.push_back(archive);
    }

    // TESDataHandler loads `Update.bsa` unconditionally when it is present, before any plugin's archives, so the
    // official patch loses to DLC archives that touch the same asset.
    if (present("Update.bsa"))
        add("Update.bsa");

    // The engine globs `Data\<stem>*.bsa`, so the directory order decides among a plugin's own archives. Sorting keeps
    // that deterministic; the engine's FindFirstFile order is also alphabetical on NTFS.
    std::vector<std::string> sorted = archivesInData;
    std::sort(sorted.begin(), sorted.end(), [](const std::string& a, const std::string& b) {
        return std::lexicographical_compare(a.begin(), a.end(), b.begin(), b.end(),
                                            [](char x, char y) { return lower(x) < lower(y); });
    });

    for (const auto& plugin : plugins)
    {
        if (!plugin.hasMasters)
            continue;
        const auto stem = stem_of(plugin.name);
        if (stem.empty())
            continue;
        for (const auto& archive : sorted)
        {
            if (starts_with_ignore_case(archive, stem) && archive.size() >= 4 &&
                equals_ignore_case(std::string_view(archive).substr(archive.size() - 4), ".bsa"))
                add(archive);
        }
    }

    return result;
}
