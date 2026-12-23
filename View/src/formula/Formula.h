// Formulas. Two notations, that of 4D View and that of Excel, share one tree and one evaluator.
#pragma once
#include "core/Cell.h"
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace pv {

enum class Dialect : std::uint8_t { view, excel };

struct Ref {
    std::int32_t col = 0, row = 0;                // always the absolute position; 0: the reference was deleted
    bool absCol = false, absRow = false;          // $
    bool operator==(const Ref&) const = default;
};

enum class Op : std::uint8_t {
    number, text, boolean, date, time, error, missing,       // literals; missing: an omitted argument
    cell, range, name, field,
    negate, plus, logicalNot, percent,                       // one operand
    add, subtract, multiply, divide, remainder, quotient, power, concat, logicalAnd, logicalOr,
    equal, notEqual, less, greater, lessEqual, greaterEqual,
    paren, function, external,                               // external: a 4D method or command
};
struct Node {
    Op op = Op::missing;
    double number = 0;                            // also the function's index
    std::string text;                             // literal, name, or [table]field
    Ref a, b;
    std::vector<Node> args;
};
struct Formula {
    Dialect dialect = Dialect::view;
    std::string source;                           // without the leading =; empty after the references moved
    Node root;
    bool supported = true;                        // false: keep the source and the last value
};
using FormulaPtr = std::shared_ptr<const Formula>;

// ---- functions ------------------------------------------------------------------------------------------------

struct Function {
    const char* view;                             // name in 4D View; nullptr: only known from Excel, written in capitals
    const char* excel;                            // nullptr: written in another form (see print)
    int least, most;                              // -1: any number
    const char* group;                            // of the insertion menu
    const char* arguments;
};
const std::vector<Function>& functions();
int findFunction(const std::string& name, Dialect);

// ---- text to tree and back ----------------------------------------------------------------------------------------

struct ParseError { std::size_t at = 0; std::string message; };
// rows and columns limit what counts as a cell reference. Never fails for Excel: an unknown construct gives
// a formula that is not supported.
std::optional<Formula> parseFormula(const std::string& source, Dialect, std::int32_t columns, std::int32_t rows, ParseError* = nullptr);
// The text in a dialect. textual tells whether a node gives text, to choose between + and & for Excel.
std::string printFormula(const Formula&, Dialect, const std::function<bool(const Node&)>& textual = {});
std::string refText(const Ref&);
std::string literalText(const std::string&);      // quoted for a 4D View formula

// ---- references ------------------------------------------------------------------------------------------------------

void visitRefs(const Node&, const std::function<void(const Node&)>&);        // cell, range, name and external nodes
Formula moved(const Formula&, std::int32_t columns, std::int32_t rows, std::int32_t maxColumn, std::int32_t maxRow);   // copy and fill
// What a structural change does to a position. Returns false when nothing changes.
struct Shift { bool rows = true; std::int32_t at = 0, count = 0; Range within; };   // count < 0 deletes; within: the band that moves
bool shiftRange(Range&, const Shift&);            // left = 0 when it was deleted
FormulaPtr shifted(const FormulaPtr&, const Shift&);
FormulaPtr relocated(const FormulaPtr&, const Range& from, std::int32_t columns, std::int32_t rows);   // cells moved elsewhere

// ---- evaluation ------------------------------------------------------------------------------------------------------------

struct ExternalCall {
    enum class Kind : std::uint8_t { name, call, evaluate, field } kind = Kind::name;
    std::string name;                             // method, command or variable; the code to run for evaluate
    std::vector<Value> args;
    std::string key() const;
    bool operator==(const ExternalCall&) const = default;
};
// What the evaluator needs from the sheet. A function that returns false has noted what is missing:
// the evaluation stops and starts again once it is there.
class Source {
public:
    virtual ~Source() = default;
    virtual bool cell(Pos, Value&) = 0;
    virtual bool each(const Range&, const std::function<void(Pos, const Value&)>&) = 0;     // cells with a value, row by row
    virtual std::optional<Range> named(const std::string&) = 0;
    virtual bool external(const ExternalCall&, Value&) = 0;
    virtual Range extent() = 0;                   // the whole sheet
    virtual double now() = 0;                     // seconds since 1970, local time
    virtual double random() = 0;                  // 0 <= x < 1
};
struct Evaluation { Value value; bool ready = true; };
Evaluation evaluate(const Formula&, Pos at, Source&);
bool isVolatile(const Node&);                     // Random, CurrentDate, 4D calls: recalculated each time

const char* errorText(FormulaError);              // #VALUE! and so on
double toSerial(const Value&);                    // Excel's day number
Value fromSerial(double, Value::Kind);

}  // namespace pv
