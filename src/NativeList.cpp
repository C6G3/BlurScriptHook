#include "NativeList.hpp"

#include "Text.hpp"

#include <algorithm>

namespace bsh {
namespace {

constexpr auto byName = [](const auto& a, const auto& b) { return compareNoCase(a.name, b.name) < 0; };

template <class Item>
const Item* lookUp(const std::vector<Item>& items, std::string_view name)
{
    const auto found = std::lower_bound(items.begin(), items.end(), name, [](const Item& item, std::string_view wanted) {
        return compareNoCase(item.name, wanted) < 0;
    });
    return found != items.end() && compareNoCase(found->name, name) == 0 ? &*found : nullptr;
}

} // namespace

NativeList::NativeList(std::string_view text)
{
    // One native per line, its parts separated by tabs. After an empty line: tuning variables.
    while (!text.empty()) {
        std::string_view line = takeUntil(text, '\n');
        if (line.empty())
            break;
        NativeInfo& native = natives_.emplace_back();
        native.line = line;
        native.name = takeUntil(line, '\t');
        native.arguments = takeUntil(line, '\t');
        native.returns = takeUntil(line, '\t');
        native.tags = takeUntil(line, '\t');
        native.what = takeUntil(line, '\t');
        native.use = takeUntil(line, '\t');
        while (!line.empty())
            native.examples.push_back(trimmed(takeUntil(line, '\x01')));
    }
    while (!text.empty()) {
        std::string_view line = takeUntil(text, '\n');
        TuningNote& note = tuning_.emplace_back();
        note.line = line;
        note.name = takeUntil(line, '\t');
        note.flags = takeUntil(line, '\t');
        note.what = takeUntil(line, '\t');
        note.use = line;
    }
    std::ranges::stable_sort(natives_, byName);
    std::ranges::stable_sort(tuning_, byName);
}

const NativeInfo* NativeList::find(std::string_view name) const { return lookUp(natives_, name); }
const TuningNote* NativeList::tuningNote(std::string_view name) const { return lookUp(tuning_, name); }

std::vector<const NativeInfo*> NativeList::search(std::string_view words) const
{
    std::vector<const NativeInfo*> found;
    for (const NativeInfo& native : natives_)
        if (hasWords(native.line, words))
            found.push_back(&native);
    std::ranges::stable_partition(found, [words](const NativeInfo* native) { return hasWords(native->name, words); });
    return found;
}

std::string_view NativeList::suggestion(std::string_view name) const
{
    std::string_view best;
    int bestDistance = static_cast<int>(name.size()) / 4 + 2; // further away is no help
    for (const NativeInfo& native : natives_)
        if (const int distance = editDistance(native.name, name); distance < bestDistance) {
            best = native.name;
            bestDistance = distance;
        }
    return best;
}

std::vector<std::string> NativeList::libraries() const
{
    std::vector<std::string> names;
    for (const NativeInfo& native : natives_) {
        const std::string_view library = native.name.substr(0, native.name.find('.'));
        if (names.empty() || names.back() != library)
            names.emplace_back(library);
    }
    return names;
}

} // namespace bsh
