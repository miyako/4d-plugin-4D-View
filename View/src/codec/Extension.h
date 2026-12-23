// The private part of our workbooks: customXml/4dview/document.xml, JSON inside one XML element.
#pragma once
#include "Codec.h"
#include "Zip.h"
#include <set>

namespace pv {

inline constexpr const char* kExtensionPart = "customXml/4dview/document.xml";
inline constexpr int kExtensionVersion = 1;

class ExtensionWriter {
public:
    explicit ExtensionWriter(Document& d) : d_(d) {}
    void cell(Pos, const Cell*, const Value&, const std::string& excelFormula);
    void finish(ZipWriter&, const json::Value& area, const std::string& styles, const std::string& sheet, std::set<std::string>& kinds);
private:
    Document& d_;
    json::Value formulas_ = json::Value::array(), extras_ = json::Value::array(), pictures_ = json::Value::array();
    std::vector<std::pair<std::string, PicturePtr>> media_;
};

// What the reader found in the ordinary parts, for the fingerprints.
struct ImportedCell { std::string formula; };
struct ExtensionInput {
    const ZipReader& zip;
    std::map<Pos, std::string> formulas;          // Excel text of each formula cell
    std::string styles, sheet;
};
bool extensionIntact(const ZipReader&, json::Value& extension, const std::string& styles, const std::string& sheet, Loaded&);    // false: edited elsewhere, or not ours
void applyExtension(const json::Value&, bool intact, const ExtensionInput&, Document&, Loaded&);

std::string valueText(const Value&);              // exact, for fingerprints
json::Value rangeToJson(const Range&);
Range rangeFromJson(const json::Value&);
json::Value borderToJson(const Edge&);
Edge borderFromJson(const json::Value&);
json::Value valueToJson(const Value&);            // pictures are left out
Value valueFromJson(const json::Value&);
const char* themeXml();

}  // namespace pv
