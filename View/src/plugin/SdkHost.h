// The core's Host on the 4D SDK, and the conversions both sides of it need.
#pragma once
#include "Adapter.h"
#include "4DPluginAPI.h"

namespace pv::plugin {

std::string utf8(const PA_Unichar*, PA_long32 length);
std::string utf8(PA_Unistring&);
inline PA_Unichar* unichars(std::u16string& s) { return reinterpret_cast<PA_Unichar*>(s.data()); }

// A 4D variable that is cleared when it goes out of scope.
class Var {
public:
    Var() = default;
    explicit Var(PA_Variable v) : v_(v), used_(true) {}
    static Var number(std::int32_t);
    static Var real(double);
    static Var text(const std::string&);
    static Var of(PA_VariableKind k) { return Var(PA_CreateVariable(k)); }
    static Var tableField(std::int32_t table, std::int32_t field);
    static Var operation(char);
    static Var from(const Value&);                // the 4D type that is closest
    Var(Var&& o) noexcept : v_(o.v_), used_(std::exchange(o.used_, false)) {}
    Var& operator=(Var&& o) noexcept { std::swap(v_, o.v_); std::swap(used_, o.used_); return *this; }
    ~Var() { if (used_) PA_ClearVariable(&v_); }
    PA_VariableKind kind() const { return v_.fType == eVK_Undefined && !used_ ? eVK_Undefined : PA_GetVariableKind(v_); }
    double toNumber() const;
    std::string toText() const;
    PA_Variable& raw() { return v_; }
    PA_Variable release() { used_ = false; return v_; }
private:
    PA_Variable v_{};
    bool used_ = false;
};
Var run4D(PA_long32 command, std::vector<Var>& args);
Var run4D(PA_long32 command);
Var parseJson(const std::string&);

Bytes pictureBytes(PA_Picture);                   // PNG or JPEG or SVG; others are converted. Empty: none
PA_Picture makePicture4D(const Bytes&);
Value valueOf(const PA_Variable&);                // what a scalar holds; none for the other types
Value element(const PA_Variable& array, PA_long32 index);        // from 0
bool setElement(PA_Variable& array, PA_long32 index, const Value&);
ArrayValue::Type arrayType(PA_VariableKind);
PA_VariableKind arrayKind(ArrayValue::Type);
std::string pointedName(const PointerBlock&);     // "" for a field
Var pointerTo(const std::string& variable);
Value dateValue(short day, short month, short year);
void dateParts(const Value&, short& day, short& month, short& year);

bool cooperative();                               // the current process may use the interface
struct UserAction { UserAction(); ~UserAction(); };              // what follows was asked for on the screen
struct ProgramAction { ProgramAction(); ~ProgramAction(); private: int old_; };

class SdkHost final : public Host {
public:
    std::int32_t process() override { return PA_GetCurrentProcessNumber(); }
    bool interactive() override;
    std::string language() override;

    bool callMethod(const std::string&, const std::vector<Arg>&, Value* result = nullptr) override;
    Value external(const ExternalCall&) override;
    Result<Value> readVariable(const std::string&) override;
    Err writeVariable(const std::string&, const Value&) override;
    std::int32_t arraySize(const std::string&) override;
    ArrayValue readArray(const std::string&, std::int32_t first, std::int32_t count) override;
    Err writeArray(const std::string&, std::int32_t row, const Value&) override;

    std::int32_t tableCount() override { return PA_CountTables(); }
    std::int32_t fieldCount(std::int32_t t) override { return t >= 1 && t <= PA_CountTables() ? PA_CountFields(short(t)) : 0; }
    Result<FieldInfo> fieldInfo(FieldRef) override;
    Result<Value> readField(FieldRef) override;
    Err writeField(FieldRef, const Value&) override;
    std::int32_t selectionSize(std::int32_t) override;
    Result<std::vector<std::vector<Value>>> readSelection(std::int32_t, const std::vector<FieldRef>&, std::int32_t, std::int32_t) override;
    Err writeSelection(std::int32_t, std::int32_t, FieldRef, const Value&) override;
    FieldRef primaryKey(std::int32_t) override;
    Err sortSelection(std::int32_t, FieldRef, bool) override;
    Err sortArrays(const std::vector<std::string>&, std::size_t, bool) override;
    std::vector<Value> calculatedColumn(const std::string&, AreaId, std::int32_t, std::int32_t, std::int32_t, std::int32_t) override;

    Result<Bytes> readFile(const std::string&) override;
    Err writeFile(const std::string&, const Bytes&) override;
    bool fileExists(const std::string&) override;
    Result<std::string> chooseFile(bool save, const std::string& suggestion, std::int32_t& format) override;
    void setSystem(bool ok, const std::string* document) override;
    void alert(const std::string&) override;
    void beep() override;
    bool confirm(const std::string& message, const std::string& ok, const std::string& cancel) override;

    Clipboard readClipboard() override { return plugin::readClipboard(); }
    void writeClipboard(const Clipboard& c) override { plugin::writeClipboard(c); }
    Err print(const std::shared_ptr<Area>&, const Bytes&, const PrintSetup&, int, bool) override;
    Err pageSetup(PrintSetup&) override;
    Err saveTemplate(const std::shared_ptr<Area>&, const Bytes&) override;
    std::optional<Bytes> readTemplate(const std::string& area);
    Err fullScreen(const std::shared_ptr<Area>&) override;                 // these three in PluginArea.cpp
    std::string windowTitle(const Area&) override;
    void setWindowTitle(const Area&, const std::string&) override;
};
SdkHost& host();

}  // namespace pv::plugin
