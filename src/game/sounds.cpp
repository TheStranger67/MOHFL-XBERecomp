// More of the same sound at once. The game's sounds are EA's AEMS banks: an event (0xBCF00) makes an instance of one of
// a bank's classes, a small graph of modules that plays the samples and goes away when they end. Each class has its own
// most instances at once, and an event past that is dropped with nothing heard. The limits are small for a console's
// memory: on the beach in D-Day six gunshots, three hits and two passing bullets, where two machine guns ask for twenty
// of each a second, so that most of a burst was silent with 27 of the 192 channels in use.
//
// The limit is a word of the class in the bank's data, and the table of instances is made from it as the bank is loaded
// (0xBAA20), so it is raised before that. Classes of one are the music, the ambience and the like, and stay as they are.
// The instances come from the sound library's own heap of 320 KB, sized for the old limits, with nothing asking whether
// there was room: they get memory of their own, outside the game's.
//
// The gunshots are also cut short. Theirs is the one class with a counter that goes up at each shot of the player's, in
// every instance there is, whoever fired: at three the instance ends and takes its sound with it, a second long and a
// quarter of it heard. The counter (module type 0x07) goes into a comparison (0x05), that into an "any of these" (0x20)
// and that into the module that ends the instance (0x1C). The comparison gets a range that nothing is in. What else
// ends an instance is left alone: its samples coming to their end, and the game's own events for it.
//
// bank: +2 version, +0xC count of classes, +0x10 the classes, an offset until the bank is loaded
// class: 0x1C bytes from version 8 on, before that 0x14; +2 most instances and +4 count of modules, words, +0xC modules
// module: +4 type, +6 count of outputs, bytes, +8 outputs, +0xC its constants; as long as the table of types says
// output: 8 bytes, +0 the inputs it goes to, two words each with the number of a module first, +4 their count, a word
#include <vector>

#include "kernel/memory.h"
#include "xdk/hle.h"

namespace {

constexpr uint32_t kVersion = 0x2, kClassCount = 0xC, kClasses = 0x10;
constexpr uint32_t kLongClasses = 8, kLongClass = 0x1C, kShortClass = 0x14;
constexpr uint32_t kMost = 0x2, kModuleCount = 0x4, kModules = 0xC;
constexpr uint16_t kNewMost = 64;
constexpr uint32_t kType = 0x4, kOutputCount = 0x6, kOutputs = 0x8, kConstants = 0xC;
constexpr uint32_t kOutputSize = 8, kInputCount = 4, kInputSize = 4;
constexpr uint8_t kCounter = 0x07, kInRange = 0x05, kAny = 0x20, kEnds = 0x1C;
constexpr uint32_t kTypes = 0x15D970, kTypeSize = 8, kModuleSize = 4;  // the last a byte
// the library's channels, 0x88 bytes each; a sound may need more than one
constexpr uint32_t kChannels = 0x3F015C, kChannelCount = 0x3F00F8, kChannelSize = 0x88, kInUse = 0x65;
constexpr int kKeptFree = 32;  // for the sounds that are not in these classes: speech, music, menus
constexpr uint32_t kNoRoom = uint32_t(-9);  // what the game's own limit answers

uint8_t Byte(uint32_t addr) { return *static_cast<const uint8_t*>(kernel::HostPtr(addr)); }
uint16_t& Word(uint32_t addr) { return *static_cast<uint16_t*>(kernel::HostPtr(addr)); }

int FreeChannels() {
    uint32_t channels = kernel::R32(kChannels);
    int count = channels ? int16_t(Word(kChannelCount)) : 0, free = 0;
    for (int i = 0; i < count; i++) free += !Byte(channels + uint32_t(i) * kChannelSize + kInUse);
    return free;
}

// the modules of a type that one's outputs go to
std::vector<uint32_t> Next(const std::vector<uint32_t>& modules, uint32_t module, uint8_t type) {
    std::vector<uint32_t> next;
    uint32_t output = kernel::R32(module + kOutputs);
    for (uint32_t i = 0; i < Byte(module + kOutputCount); i++, output += kOutputSize) {
        uint32_t inputs = kernel::R32(output);
        for (uint32_t j = 0; j < Word(output + kInputCount); j++) {
            uint32_t to = Word(inputs + j * kInputSize);
            if (to < modules.size() && Byte(modules[to] + kType) == type) next.push_back(modules[to]);
        }
    }
    return next;
}

// a class whose instances end at a count of something plays on past it
void EndNoSoundAtCount(uint32_t cls) {
    std::vector<uint32_t> modules;
    uint32_t module = kernel::R32(cls + kModules);
    for (uint32_t i = 0; i < Word(cls + kModuleCount); i++) {
        modules.push_back(module);
        module += Byte(kTypes + kTypeSize * Byte(module + kType) + kModuleSize);
    }
    for (uint32_t counter : modules) {
        if (Byte(counter + kType) != kCounter) continue;
        for (uint32_t compare : Next(modules, counter, kInRange)) {
            bool ends = false;
            for (uint32_t any : Next(modules, compare, kAny)) ends |= !Next(modules, any, kEnds).empty();
            if (!ends) continue;
            kernel::W32(compare + kConstants, 0x7FFFFFFF);
            kernel::W32(compare + kConstants + 4, 0x7FFFFFFE);
        }
    }
}

thread_local bool t_making_instance = false;

}  // namespace

X86_EXTERN_FUNC(__imp__sub_000BAA20);
// makes a loaded bank ready (bank), cdecl
X86_FUNC(sub_000BAA20) {
    uint32_t bank = kernel::R32(ctx.esp + 4);
    uint32_t classes = bank + kernel::R32(bank + kClasses), count = kernel::R32(bank + kClassCount);
    uint32_t size = Byte(bank + kVersion) >= kLongClasses ? kLongClass : kShortClass;
    for (uint32_t i = 0; i < count; i++) {
        uint16_t& most = Word(classes + i * size + kMost);
        if (most > 1 && most < kNewMost) most = kNewMost;
    }
    __imp__sub_000BAA20(ctx, base);
    for (uint32_t i = 0; i < count; i++) EndNoSoundAtCount(classes + i * size);
}

X86_EXTERN_FUNC(__imp__sub_000BC970);
// a new instance (bank, class, the event's number), cdecl; 0 or an error
X86_FUNC(sub_000BC970) {
    if (Word(kernel::R32(ctx.esp + 8) + kMost) > 1 && FreeChannels() < kKeptFree) {
        kernel::Return(ctx, kNoRoom, 0);
        return;
    }
    t_making_instance = true;
    __imp__sub_000BC970(ctx, base);
    t_making_instance = false;
}

X86_EXTERN_FUNC(__imp__sub_000C16D0);
// memory from the sound library's heap (size), cdecl
X86_FUNC(sub_000C16D0) {
    if (t_making_instance) {
        if (uint32_t memory = mem::AllocSystem(kernel::R32(ctx.esp + 4))) {
            kernel::Return(ctx, memory, 0);
            return;
        }
    }
    __imp__sub_000C16D0(ctx, base);
}

X86_EXTERN_FUNC(__imp__sub_000C17F0);
// gives it back (memory), cdecl
X86_FUNC(sub_000C17F0) {
    uint32_t memory = kernel::R32(ctx.esp + 4);
    if (memory - mem::kSystemBase < mem::kSystemSize) {
        mem::FreeSystem(memory);
        kernel::Return(ctx, 0, 0);
        return;
    }
    __imp__sub_000C17F0(ctx, base);
}
