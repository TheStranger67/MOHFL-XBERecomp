#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

#include "common/sheet_pictures.h"
#include "game/screens.h"
#include "xdk/hle.h"

// A screen's file as the UI library has it, to make one (recomp_menu.cpp) or to add to one of the game's
// (exit_menu.cpp). What points to something is an offset from the file's start, which the library makes a pointer.
namespace screen_file {

struct Element {
    uint32_t state, layer_count, layers, event_count, events;
};
struct Layer {
    uint32_t shows, count, entries;  // the first the offset of a flag
};
struct Entry {
    uint16_t type, none;
    uint32_t at;  // the item, or a child's number
};
constexpr uint16_t kPicture = 0, kText = 7, kChild = 0xFFFF;
struct Event {
    uint16_t flags, event;
    uint32_t code;  // or a child's number
};
constexpr uint16_t kOwn = 0x8000, kChilds = 0xC000;
constexpr uint16_t kEnter = 0xFFFE, kLeave = 0xFFFB, kFocus = 0xFFFC;
struct State {
    uint32_t visible = 1, active = 0;
    float x = 0, y = 0, z = 0, turn[6] = {}, scale[3] = {1, 1, 1}, none = 0, colour[4] = {1, 1, 1, 1}, add[4] = {};
    int32_t minus_one = -1;
    uint32_t one = 1, rest[3] = {};
};
static_assert(sizeof(State) == 0x70 && offsetof(State, x) == screens::kPlace && offsetof(State, scale) == screens::kScale);
struct Corner {
    float u, v, x, y, z;
    uint8_t colour[4];  // the last its alpha
};
struct Picture {
    uint16_t number, set;
    uint32_t flags;
    Corner corners[4];
};
static_assert(sizeof(Picture) == 0x68);
constexpr uint32_t kLoaded = 2, kBlended = 1;  // a picture's flags
struct TextItem {
    int32_t string;  // from here
    uint32_t none = 0;
    uint16_t font, set = 9;
    uint32_t none2 = 0, align = 0;  // to the left
    float colour[4], add[3] = {}, half = 0.5f, x = 0, y = 0, z = 0, gap[2] = {3, 3}, one = 1;
    int32_t minus_one = -1;
};
static_assert(sizeof(TextItem) == 0x50);
struct String {
    uint32_t one, room, chars;
};

class File {
public:
    File() = default;
    File(const void* data, uint32_t size) {
        const uint8_t* from = static_cast<const uint8_t*>(data);
        bytes_.assign(from, from + size);
    }
    uint32_t Size() const { return uint32_t(bytes_.size()); }
    const uint8_t* Data() const { return bytes_.data(); }
    uint32_t Add(const void* data, uint32_t size) {
        bytes_.resize((bytes_.size() + 3) & ~size_t(3));
        uint32_t at = Size();
        bytes_.resize(at + size);
        if (size) std::memcpy(&bytes_[at], data, size);
        return at;
    }
    template <typename T>
    uint32_t Add(const T& value) {
        return Add(&value, sizeof(T));
    }
    template <typename T>
    uint32_t Add(const std::vector<T>& values) {
        return Add(values.data(), uint32_t(values.size() * sizeof(T)));
    }
    template <typename T>
    T Get(uint32_t at) const {
        T value;
        std::memcpy(&value, &bytes_[at], sizeof(T));
        return value;
    }
    template <typename T>
    std::vector<T> List(uint32_t at, uint32_t count) const {
        std::vector<T> out(count);
        std::memcpy(out.data(), &bytes_[at], count * sizeof(T));
        return out;
    }
    template <typename T>
    void Set(uint32_t at, const T& value) {
        std::memcpy(&bytes_[at], &value, sizeof(T));
    }
    // An offset the library does not make a pointer, as it does those it finds from the file's start: Copied does.
    void Point(uint32_t at) { pointers_.push_back(at); }
    const std::vector<uint32_t>& Pointers() const { return pointers_; }

private:
    std::vector<uint8_t> bytes_;
    std::vector<uint32_t> pointers_;
};

// `cut` of a texture `width` by `height` at x, y, `w` by `h`
inline Picture PictureAt(uint32_t number, uint32_t set, uint32_t flags, float width, float height, game::sheet::Cut cut,
                         float x, float y, float w, float h) {
    float u0 = cut.x / width, v0 = cut.y / height, u1 = (cut.x + cut.w) / width, v1 = (cut.y + cut.h) / height;
    auto corner = [](float u, float v, float cx, float cy) { return Corner{u, v, cx, cy, 0, {0xFF, 0xFF, 0xFF, 0xFF}}; };
    return {uint16_t(number), uint16_t(set), flags,
            {corner(u0, v0, x, y), corner(u1, v0, x + w, y), corner(u1, v1, x + w, y + h), corner(u0, v1, x, y + h)}};
}
constexpr uint32_t kButtons = 12;  // the front end's set with the controller's buttons

inline uint32_t AddLayer(File& f, uint32_t flag, const std::vector<Entry>& entries) {
    uint32_t at = f.Add(entries);
    return f.Add(Layer{flag, uint32_t(entries.size()), at});
}

// one more child of an element the file has, drawn over all else of it while `flag` is set
inline void Adopt(File& f, Element& parent, uint32_t child, uint32_t flag) {
    auto layers = f.List<uint32_t>(parent.layers, parent.layer_count);
    layers.push_back(AddLayer(f, flag, {{kChild, kChild, child}}));
    auto events = f.List<Event>(parent.events, parent.event_count);
    size_t children = 0;
    while (children < events.size() && events[children].event == kChild) children++;
    events.insert(events.begin() + ptrdiff_t(children), {kChilds, kChild, child});
    parent.layers = f.Add(layers);
    parent.layer_count = uint32_t(layers.size());
    parent.events = f.Add(events);
    parent.event_count = uint32_t(events.size());
}

// a file of the game's is known by its hash
inline uint64_t Hash(const uint8_t* data, uint32_t size) {
    uint64_t h = 0xCBF29CE484222325;
    for (uint32_t i = 0; i < size; i++) h = (h ^ data[i]) * 0x100000001B3;
    return h;
}

constexpr uint32_t kAllocate = 0x825D0;  // cdecl (0, size, 0x400): memory the library frees with the next
constexpr uint32_t kRelease = 0x828A0;   // cdecl (pointer)

// in the game's memory, 0 for an empty one
inline uint32_t Copied(X86Context& ctx, const File& f) {
    // more than any of the files is over 64 KB
    uint32_t to = f.Size() ? kernel::CallGuest(ctx, kAllocate, {0, f.Size(), 0x400}) : 0;
    if (!to) return 0;
    std::memcpy(kernel::HostPtr(to), f.Data(), f.Size());
    for (uint32_t at : f.Pointers()) kernel::W32(to + at, kernel::R32(to + at) + to);
    return to;
}

}  // namespace screen_file
