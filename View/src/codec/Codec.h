// Documents to and from files. Everything here works on bytes; files and dialogs belong to the host.
#pragma once
#include "core/Document.h"
#include "core/Json.h"

namespace pv {

struct PictureInfo { std::string mime; double width = 0, height = 0; };          // points; mime is empty when it is not a picture
PictureInfo pictureInfo(const Bytes&);
PicturePtr makePicture(Bytes);                    // nullptr when it is not a picture

// Turns a picture that Excel cannot show (SVG, PDF) into PNG. The render layer supplies it; may be empty.
using Rasterizer = std::function<Bytes(const Picture&, double scale)>;
void setRasterizer(Rasterizer);
const Rasterizer& rasterizer();

struct Loaded { Err error = Err::ok; std::vector<std::string> warnings, sheets; json::Value area; bool ours = false; };      // sheets: names, in order
// The sorts of warnings, with the English text that such a warning starts with: "loss." + kind in the strings.
struct LossKind { const char* kind; const char* text; };
const std::vector<LossKind>& lossKinds();

// Excel workbook. What Excel has no place for goes to customXml/4dview/document.xml, with a fingerprint
// for each record: a record whose cell changed in another application is dropped, with a warning.
Bytes writeXlsx(Document&, const json::Value& area = {}, const Range* part = nullptr);
Loaded readXlsx(const Bytes&, Document&);

Bytes writeCsv(Document&, const Range&, bool bom = true);
Loaded readCsv(const Bytes&, Document&);          // the message of an error gives the record and the field
struct TextOptions { std::string field = "\t", record = "\r", wrapper; bool hidden = true; };
std::string writeText(Document&, const Range&, const TextOptions& = {});
Loaded readText(const Bytes&, Document&, const TextOptions& = {});
std::vector<std::vector<std::string>> splitText(const std::string&, const TextOptions&);
Bytes writeSylk(Document&, const Range&);
Loaded readSylk(const Bytes&, Document&);
std::string writeHtml(Document&, const Range&, bool page = true);

// Reads whichever format the bytes are in.
Loaded readAny(const Bytes&, const std::string& name, Document&);

Bytes writeClip(const Clip&);                     // PV Copy to blob: our own cells, nothing lost
bool readClip(const Bytes&, Clip&);
json::Value printToJson(const PrintSetup&);
bool printFromJson(const json::Value&, PrintSetup&);
json::Value styleToJson(const Style&);
Style styleFromJson(const json::Value&);
std::string excelNumberFormat(const Document&, const Value&, const Style&);

}  // namespace pv
