#pragma once
#include "steam_achievement_callbacks.h"

namespace bo2lan::achievements::callbacks {
// Historical CCallbackBase ABI: preserve the order of the three virtual
// methods and do not add a virtual destructor. Only Win32 MSVC production
// code registers these observers with Steam. Tests use a local fake dispatcher.
class CallbackBase {
public:
    virtual void Run(void*) = 0;
    virtual void Run(void*, bool, std::uint64_t) = 0;
    virtual int GetCallbackSizeBytes() = 0;
protected:
    std::uint8_t flags_ = 0;
    int callback_ = 0;
};
#if defined(_MSC_VER) && defined(_M_IX86)
static_assert(sizeof(CallbackBase) == 12);
#endif

template<int Id, class Payload, void (*Sink)(int, const Event&, bool)>
class Observer final : public CallbackBase {
public:
    void Run(void* p) override {
        const auto event = Decode(Id, p, sizeof(Payload));
        if (event.kind != Kind::Ignored) Sink(Id, event, false);
    }
    void Run(void* p, bool failed, std::uint64_t) override {
        if (failed) {
            Sink(Id, {}, true);
            return;
        }
        Run(p);
    }
    int GetCallbackSizeBytes() override { return static_cast<int>(sizeof(Payload)); }
};
} // namespace bo2lan::achievements::callbacks
