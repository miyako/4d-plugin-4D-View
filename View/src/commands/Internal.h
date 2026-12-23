// Shared by the files of commands/.
#pragma once
#include "Commands.h"
#include "core/Format.h"
#include "core/Strings.h"
#include "core/Text.h"

namespace pv::detail {

struct Fail { Err code; std::string text; };
[[noreturn]] inline void fail(Err e, std::string t = {}) { throw Fail{e, std::move(t)}; }
inline void check(Err e) { if (e != Err::ok) fail(e); }
inline void require(bool ok, Err e) { if (!ok) fail(e); }

// Arguments, results and the locked area of one call.
struct Ctx {
    Host& host;
    const CommandInfo& info;
    std::span<const Arg> args;
    CallResult& r;
    AreaPtr area;
    std::unique_lock<std::mutex> lock;

    bool given(std::size_t k) const { return k < args.size() && !std::holds_alternative<std::monostate>(args[k].v); }
    double d(std::size_t) const;
    std::int32_t i(std::size_t) const;
    std::string s(std::size_t) const;
    Value v(std::size_t) const;
    const Bytes& blob(std::size_t) const;
    const ArrayValue& array(std::size_t) const;
    std::vector<std::int32_t> numbers(std::size_t) const;       // error 8 when it holds something else
    std::vector<std::string> texts(std::size_t) const;          // error 9
    bool on(std::size_t) const;                                 // 0 or 1; anything else is out of range

    void out(int k, Arg v) { r.outputs.emplace_back(k, std::move(v)); }
    void outList(int k, const std::vector<std::int32_t>&);
    void outList(int k, const std::vector<std::string>&);
    void result(Arg v) { r.result = std::move(v); }

    void open(bool defaultsToo = false);                        // the area of parameter 0, locked
    Document& doc() { return area->document; }
    Document& edit() { area->document.beginProgram(); return area->document; }      // before a change
    Pos pos(std::size_t k);
    std::int32_t column(std::size_t k);
    std::int32_t row(std::size_t k);
    Range range(std::size_t k);
    Value value(Pos);                                           // asks 4D when it must
    template <class F> auto unlocked(F fn) {                    // while 4D runs
        lock.unlock();
        struct Again { std::unique_lock<std::mutex>& l; ~Again() { l.lock(); } } again{lock};
        return fn();
    }
};
using Handler = void (*)(Ctx&);
struct Command { const char* name; Handler run; };
std::span<const Command> areaHandlers();
std::span<const Command> cellHandlers();
std::span<const Command> dataHandlers();
std::span<const Command> fileHandlers();

void answer(Host&, const AreaPtr&, std::vector<Request>, const Dynamic&, AreaId);           // no lock held
Err writeNoted(Host&, OutsideWrite&, const Value&);                                          // no lock held; fills key, before and after
void assign(Host&, const AreaPtr&, std::unique_lock<std::mutex>&, Pos, Value);              // through links and dynamic columns
Err changed(Host&, const AreaPtr&, std::int32_t column, std::int32_t row, std::int32_t code = event::cellValueChanged);    // fires it; True takes the step back
std::string textOf(const Value&);                                                             // as typed, without quotes
Value convert(const Value&, ArrayValue::Type);
Value convert(const Value&, FieldInfo::Type);
Value typed(const std::string&);                                                              // what a user typed, never a formula
// Fires the events for a new current cell and a new selection. A method that returns True puts the old ones back.
Err announce(Host&, const AreaPtr&, Pos before, const Selection& chosen, std::int32_t modifiers);
Value controlValue(Host&, const Control&);                                                    // what its variable holds
Bytes selectionBlob(Area&);
void trustClip(const Bytes&, Clip&);                                                          // cells of another program do not call 4D
std::string errorMethod();
void setErrorMethod(std::string);
struct PluginSettings { std::array<std::int32_t, 7> v{1, 1, kDefaultColumns, kDefaultRows, 150, 100, 1}; };
PluginSettings& pluginSettings();                 // under the mutex below
std::mutex& globalMutex();
void applyDefaultSize(Area&);

}  // namespace pv::detail
