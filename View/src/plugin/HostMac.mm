// macOS: presentation, appearance, clipboard, input method and printing.
// Presentation, printing and the input view come from 4D Chart, Copyright (c) 2026 Keisuke Miyako (MIT);
// see THIRD-PARTY-NOTICES/4D-Chart.txt. The clipboard comes from 4D Draw.
#include "Adapter.h"
#include "../codec/Codec.h"
#include "../core/Text.h"
#include "../render/Render.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#import <AppKit/AppKit.h>
#import <PDFKit/PDFKit.h>

namespace pv::plugin {

double backingScale(const DrawTarget& t) {
    if (!t.context) return 1;
    CGSize s = CGContextConvertSizeToDeviceSpace(static_cast<CGContextRef>(t.context), CGSizeMake(1, 1));
    double scale = std::fabs(s.width);
    return scale >= 1 && scale <= 4 ? scale : 1;
}

// 4D hands over a flipped context (window update) or an unflipped one (FORM SCREENSHOT, printing);
// a negative y scale means flipped. Leaves the origin at the area's bottom left, y up.
static void enter(CGContextRef c, const DrawTarget& t) {
    CGContextSaveGState(c);
    if (CGContextGetCTM(c).d < 0) {
        CGContextTranslateCTM(c, t.area.x, t.area.bottom());
        CGContextScaleCTM(c, 1, -1);
    } else {
        CGContextTranslateCTM(c, t.area.x, t.portHeight - t.area.bottom());
    }
    CGContextClipToRect(c, CGRectMake(0, 0, t.area.width, t.area.height));
}
void present(const DrawTarget& t, const void* pixels, int w, int h, std::size_t row) {
    auto c = static_cast<CGContextRef>(t.context);
    if (!c || w <= 0 || h <= 0) return;
    CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGDataProviderRef provider = CGDataProviderCreateWithData(nullptr, pixels, row * std::size_t(h), nullptr);
    CGImageRef image = CGImageCreate(std::size_t(w), std::size_t(h), 8, 32, row, space,
                                     CGBitmapInfo(kCGBitmapByteOrder32Little) | CGBitmapInfo(kCGImageAlphaPremultipliedFirst),
                                     provider, nullptr, false, kCGRenderingIntentDefault);
    if (image) {
        enter(c, t);
        CGContextSetInterpolationQuality(c, kCGInterpolationNone);
        CGContextDrawImage(c, CGRectMake(0, 0, t.area.width, t.area.height), image);
        CGContextRestoreGState(c);
        CGImageRelease(image);
    }
    CGDataProviderRelease(provider);
    CGColorSpaceRelease(space);
}
bool presentPdf(const DrawTarget& t, const Bytes& pdf) {
    auto c = static_cast<CGContextRef>(t.context);
    if (!c) return false;
    CGDataProviderRef provider = CGDataProviderCreateWithData(nullptr, pdf.data(), pdf.size(), nullptr);
    CGPDFDocumentRef d = CGPDFDocumentCreateWithProvider(provider);
    CGPDFPageRef page = d ? CGPDFDocumentGetPage(d, 1) : nullptr;
    if (page) { enter(c, t); CGContextDrawPDFPage(c, page); CGContextRestoreGState(c); }
    if (d) CGPDFDocumentRelease(d);
    CGDataProviderRelease(provider);
    return page != nullptr;
}

Locale systemFormats() {
    @autoreleasepool {
        Locale l;
        NSLocale* user = [NSLocale currentLocale];
        auto text = [](NSString* s) { return s ? std::string([s UTF8String]) : std::string(); };
        std::string decimal = text([user objectForKey:NSLocaleDecimalSeparator]);
        l.decimal = decimal == "," ? ',' : '.';
        l.thousands = text([user objectForKey:NSLocaleGroupingSeparator]);
        if (std::string c = text([user objectForKey:NSLocaleCurrencySymbol]); !c.empty()) l.currency = c;
        NSDateFormatter* f = [[NSDateFormatter alloc] init];
        f.locale = user;
        f.dateStyle = NSDateFormatterShortStyle;
        f.timeStyle = NSDateFormatterNoStyle;
        l.shortDate = text(f.dateFormat);
        if (std::string am = text(f.AMSymbol); !am.empty()) l.am = am;
        if (std::string pm = text(f.PMSymbol); !pm.empty()) l.pm = pm;
#if !__has_feature(objc_arc)
        [f release];
#endif
        return l;
    }
}
bool darkMode() {
    @autoreleasepool {
        NSAppearance* a = NSApp ? NSApp.effectiveAppearance : NSAppearance.currentDrawingAppearance;
        return [[a bestMatchFromAppearancesWithNames:@[ NSAppearanceNameAqua, NSAppearanceNameDarkAqua ]] isEqualToString:NSAppearanceNameDarkAqua];
    }
}
bool highContrast() { return NSWorkspace.sharedWorkspace.accessibilityDisplayShouldIncreaseContrast; }
bool mouseButtonDown() { return NSEvent.pressedMouseButtons & 1; }
bool rightButtonDown() { return NSEvent.pressedMouseButtons & 2; }
void setCursor(const std::string& n) {
    @autoreleasepool {
        NSCursor* c = NSCursor.arrowCursor;
        if (n == "cross") c = NSCursor.crosshairCursor;
        else if (n == "ibeam") c = NSCursor.IBeamCursor;
        else if (n == "move") c = NSCursor.openHandCursor;
        else if (n == "resize-ew") c = NSCursor.resizeLeftRightCursor;
        else if (n == "resize-ns") c = NSCursor.resizeUpDownCursor;
        if (NSCursor.currentCursor != c) [c set];
    }
}

// ---- clipboard ----------------------------------------------------------------------------------------------------

static Bytes bytesOf(NSData* d) { auto* p = static_cast<const std::uint8_t*>(d.bytes); return d.length ? Bytes(p, p + d.length) : Bytes{}; }
static NSData* dataOf(const Bytes& b) { return [NSData dataWithBytes:b.data() length:b.size()]; }
static NSString* const kSvg = @"public.svg-image";
static NSString* const kCells = @"com.4d.view.cells";
static std::string textOf(NSString* s) { const char* c = s.UTF8String; return c ? c : ""; }

static PicturePtr readPicture(NSPasteboard* p) {
    if (Bytes png = bytesOf([p dataForType:NSPasteboardTypePNG]); !png.empty()) return makePicture(png);
    if (Bytes svg = bytesOf([p dataForType:kSvg]); !svg.empty()) if (auto v = makePicture(svg)) return v;
    if (NSData* d = [p dataForType:NSPasteboardTypePDF]) {
        NSPDFImageRep* r = [NSPDFImageRep imageRepWithData:d];
        NSSize s = r.bounds.size;
        if (r && s.width >= 1 && s.height >= 1 && s.width * s.height * 4 <= 100e6) {
            NSBitmapImageRep* b = [[[NSBitmapImageRep alloc] initWithBitmapDataPlanes:nullptr pixelsWide:NSInteger(std::ceil(s.width * 2)) pixelsHigh:NSInteger(std::ceil(s.height * 2))
                bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO colorSpaceName:NSCalibratedRGBColorSpace bytesPerRow:0 bitsPerPixel:0] autorelease];
            b.size = s;
            [NSGraphicsContext saveGraphicsState];
            NSGraphicsContext.currentContext = [NSGraphicsContext graphicsContextWithBitmapImageRep:b];
            [r drawInRect:NSMakeRect(0, 0, s.width, s.height)];
            [NSGraphicsContext restoreGraphicsState];
            if (auto v = makePicture(bytesOf([b representationUsingType:NSBitmapImageFileTypePNG properties:@{}]))) return v;
        }
    }
    if (![NSImage canInitWithPasteboard:p]) return nullptr;
    NSImage* image = [[[NSImage alloc] initWithPasteboard:p] autorelease];
    CGImageRef cg = [image CGImageForProposedRect:nullptr context:nil hints:nil];
    if (!cg) return nullptr;
    NSBitmapImageRep* rep = [[[NSBitmapImageRep alloc] initWithCGImage:cg] autorelease];
    rep.size = image.size;
    return makePicture(bytesOf([rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}]));
}
Host::Clipboard readClipboard() {
    @autoreleasepool {
        NSPasteboard* p = NSPasteboard.generalPasteboard;
        Host::Clipboard c;
        c.cells = bytesOf([p dataForType:kCells]);
        c.text = textOf([p stringForType:NSPasteboardTypeString]);
        c.html = textOf([p stringForType:NSPasteboardTypeHTML]);
        if (c.cells.empty()) c.picture = readPicture(p);
        return c;
    }
}
void writeClipboard(const Host::Clipboard& c) {
    @autoreleasepool {
        NSPasteboard* p = NSPasteboard.generalPasteboard;
        [p clearContents];
        if (!c.cells.empty()) [p setData:dataOf(c.cells) forType:kCells];
        if (NSString* s = [NSString stringWithUTF8String:c.text.c_str()]; s.length) [p setString:s forType:NSPasteboardTypeString];
        if (NSString* s = [NSString stringWithUTF8String:c.html.c_str()]; s.length) [p setString:s forType:NSPasteboardTypeHTML];
        if (c.picture) {
            bool svg = c.picture->mime == "image/svg+xml";
            if (svg) [p setData:dataOf(c.picture->bytes) forType:kSvg];
            Bytes png = c.picture->mime == "image/png" ? c.picture->bytes : render::rasterize(*c.picture, 2);
            if (!png.empty()) [p setData:dataOf(png) forType:NSPasteboardTypePNG];
        }
    }
}

std::string nativePath(const std::string& path) {
    if (path.empty() || path[0] == '/' || path.find(':') == std::string::npos) return path;
    @autoreleasepool {
        CFStringRef s = CFStringCreateWithBytes(nullptr, reinterpret_cast<const UInt8*>(path.data()), CFIndex(path.size()), kCFStringEncodingUTF8, false);
        if (!s) return path;
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
        CFURLRef url = CFURLCreateWithFileSystemPath(nullptr, s, kCFURLHFSPathStyle, path.back() == ':');
#pragma clang diagnostic pop
        CFRelease(s);
        if (!url) return path;
        char b[4096];
        std::string out = path;
        if (CFURLGetFileSystemRepresentation(url, true, reinterpret_cast<UInt8*>(b), sizeof b)) out = b;
        if (path.back() == ':' && out.back() != '/') out += '/';
        CFRelease(url);
        return out;
    }
}

// ---- printing --------------------------------------------------------------------------------------------------------

// 4D reports the print queue's name (HP_OfficeJet_9010), AppKit wants the display name.
static NSPrinter* printerNamed(const std::string& name) {
    NSString* n = name.empty() ? nil : [NSString stringWithUTF8String:name.c_str()];
    if (!n) return nil;
    if (NSPrinter* p = [NSPrinter printerWithName:n]) return p;
    PMPrinter queue = PMPrinterCreateFromPrinterID((__bridge CFStringRef)n);
    if (!queue) return nil;
    NSString* display = (__bridge NSString*)PMPrinterGetName(queue);
    NSPrinter* p = display ? [NSPrinter printerWithName:display] : nil;
    PMRelease(queue);
    return p;
}
Err print(const PrintJob& job) {
    @autoreleasepool {
        if (job.pdf.empty() || !NSApp) return Err::unavailable;
        PDFDocument* d = [[[PDFDocument alloc] initWithData:dataOf(job.pdf)] autorelease];
        if (!d) return Err::unavailable;
        NSPrintInfo* info = [[[NSPrintInfo sharedPrintInfo] copy] autorelease];
        info.horizontallyCentered = info.verticallyCentered = YES;
        info.orientation = job.pageWidth > job.pageHeight ? NSPaperOrientationLandscape : NSPaperOrientationPortrait;
        info.paperSize = NSMakeSize(job.pageWidth, job.pageHeight);
        info.leftMargin = info.rightMargin = info.topMargin = info.bottomMargin = 0;
        if (NSPrinter* p = printerNamed(job.printer)) info.printer = p;
        info.dictionary[NSPrintCopies] = @(job.copies);
        if (job.duplex) {
            PMSetDuplex(static_cast<PMPrintSettings>(info.PMPrintSettings), job.duplex == 2 ? kPMDuplexTumble : kPMDuplexNoTumble);
            [info updateFromPMPrintSettings];
        }
        bool toFile = !job.outputPath.empty();
        if (toFile) {
            NSString* path = [NSString stringWithUTF8String:job.outputPath.c_str()];
            if (!path) return Err::notFound;
            info.jobDisposition = NSPrintSaveJob;
            info.dictionary[NSPrintJobSavingURL] = [NSURL fileURLWithPath:path];
        }
        NSPrintOperation* o = [d printOperationForPrintInfo:info scalingMode:kPDFPrintPageScaleDownToFit autoRotate:NO];
        if (!o) return Err::unavailable;
        o.jobTitle = [NSString stringWithUTF8String:job.title.c_str()];
        o.showsPrintPanel = job.dialog && !toFile;
        o.showsProgressPanel = job.dialog && !toFile;
        return [o runOperation] ? Err::ok : Err::cancelled;
    }
}

}  // namespace pv::plugin

// ---- text input -------------------------------------------------------------------------------------------------------
// While text is typed, a 1 x 1 view in the area's window is first responder and routes keys through
// interpretKeyEvents:, so the input method sees them. It never takes the mouse. Ending may run in 4D's own
// process context, where HIToolbox must not be called: the view only gives up first responder.

@interface PVTextInputView : NSView <NSTextInputClient> {
@public
    pv::plugin::TextInputClient* client;          // null: detached
    pv::Rect area;
    NSResponder* previous;                        // not retained: 4D's own responder
    NSView* target;                               // not retained: the view under the area, redisplayed after input
    NSString* marked;
}
@end

static std::u16string toUtf16(id string) {
    NSString* s = [string isKindOfClass:NSAttributedString.class] ? [(NSAttributedString*)string string] : (NSString*)string;
    std::u16string w(s.length, u'\0');
    if (s.length) [s getCharacters:reinterpret_cast<unichar*>(w.data()) range:NSMakeRange(0, s.length)];
    return w;
}

@implementation PVTextInputView
- (BOOL)acceptsFirstResponder { return YES; }
- (BOOL)isFlipped { return YES; }
- (NSView*)hitTest:(NSPoint)point { return nil; }
- (BOOL)resignFirstResponder {
    // The focus moved (a click in another field). The responder chain is changing: detach without touching it.
    if (client) {
        auto* c = client;
        client = nullptr;
        c->focusLost();
        [target setNeedsDisplay:YES];
        [self retain];
        dispatch_async(dispatch_get_main_queue(), ^{ [self removeFromSuperview]; [self release]; });
    }
    return YES;
}
- (void)dealloc { [marked release]; [super dealloc]; }
- (void)changed { [target setNeedsDisplay:YES]; }
- (void)keyDown:(NSEvent*)event {
    if (!client) return;
    if (event.modifierFlags & NSEventModifierFlagCommand) { [previous keyDown:event]; return; }
    if (event.keyCode == 76 && !marked.length) { client->key(pv::ui::Key::keypadEnter, 0); [self changed]; return; }     // Enter is not Return
    if (event.keyCode == 120 && !marked.length) { client->key(pv::ui::Key::edit, 0); [self changed]; return; }            // F2
    if (event.keyCode == 36 && !marked.length) {                                 // with its modifiers: a line break, or the cell above
        std::uint32_t m = (event.modifierFlags & NSEventModifierFlagShift ? pv::ui::shift : 0u) | (event.modifierFlags & NSEventModifierFlagOption ? pv::ui::option : 0u) | (event.modifierFlags & NSEventModifierFlagControl ? pv::ui::control : 0u);
        client->key(pv::ui::Key::enter, m);
        [self changed];
        return;
    }
    [self interpretKeyEvents:@[ event ]];
    [self changed];
}
- (void)insertText:(id)string replacementRange:(NSRange)range {
    if (!client) return;
    [marked release];
    marked = nil;
    client->insertText(toUtf16(string));
    [self changed];
}
- (void)setMarkedText:(id)string selectedRange:(NSRange)selected replacementRange:(NSRange)range {
    if (!client) return;
    std::u16string w = toUtf16(string);
    [marked release];
    marked = w.empty() ? nil : [[NSString alloc] initWithCharacters:reinterpret_cast<const unichar*>(w.data()) length:w.size()];
    client->setMarkedText(w, std::int32_t(std::min<NSUInteger>(selected.location, w.size())));
    [self changed];
}
- (void)unmarkText {
    if (!client || !marked) return;
    std::u16string w = toUtf16(marked);
    [marked release];
    marked = nil;
    client->insertText(w);
    [self changed];
}
- (BOOL)hasMarkedText { return marked.length > 0; }
- (NSRange)markedRange { return marked.length ? NSMakeRange(0, marked.length) : NSMakeRange(NSNotFound, 0); }
- (NSRange)selectedRange { return NSMakeRange(marked.length, 0); }
- (NSArray<NSAttributedStringKey>*)validAttributesForMarkedText { return @[]; }
- (NSAttributedString*)attributedSubstringForProposedRange:(NSRange)range actualRange:(NSRangePointer)actual { return nil; }
- (NSUInteger)characterIndexForPoint:(NSPoint)point { return NSNotFound; }
- (NSRect)firstRectForCharacterRange:(NSRange)range actualRange:(NSRangePointer)actual {
    auto r = client ? client->caret() : std::nullopt;
    NSView* host = self.superview;
    if (!r || !host || !self.window) return NSZeroRect;
    NSRect n = NSMakeRect(area.x + r->x, area.y + r->y, std::max(1.0, r->width), std::max(1.0, r->height));
    if (!host.isFlipped) n.origin.y = host.bounds.size.height - NSMaxY(n);
    return [self.window convertRectToScreen:[host convertRect:n toView:nil]];
}
- (void)doCommandBySelector:(SEL)selector {
    if (!client) return;
    using pv::ui::Key;
    struct Map { const char* name; Key key; std::uint32_t modifiers; };
    static const Map map[] = {
        {"deleteBackward:", Key::backspace, 0}, {"deleteForward:", Key::del, 0},
        {"moveLeft:", Key::left, 0}, {"moveRight:", Key::right, 0}, {"moveUp:", Key::up, 0}, {"moveDown:", Key::down, 0},
        {"moveLeftAndModifySelection:", Key::left, pv::ui::shift}, {"moveRightAndModifySelection:", Key::right, pv::ui::shift},
        {"moveUpAndModifySelection:", Key::up, pv::ui::shift}, {"moveDownAndModifySelection:", Key::down, pv::ui::shift},
        {"moveWordLeft:", Key::left, pv::ui::option}, {"moveWordRight:", Key::right, pv::ui::option},
        {"moveWordLeftAndModifySelection:", Key::left, pv::ui::option | pv::ui::shift}, {"moveWordRightAndModifySelection:", Key::right, pv::ui::option | pv::ui::shift},
        {"moveToBeginningOfLine:", Key::home, 0}, {"moveToLeftEndOfLine:", Key::home, 0}, {"scrollToBeginningOfDocument:", Key::home, 0},
        {"moveToEndOfLine:", Key::end, 0}, {"moveToRightEndOfLine:", Key::end, 0}, {"scrollToEndOfDocument:", Key::end, 0},
        {"moveToBeginningOfLineAndModifySelection:", Key::home, pv::ui::shift}, {"moveToEndOfLineAndModifySelection:", Key::end, pv::ui::shift},
        {"moveToBeginningOfDocumentAndModifySelection:", Key::home, pv::ui::shift}, {"moveToEndOfDocumentAndModifySelection:", Key::end, pv::ui::shift},
        {"scrollPageUp:", Key::pageUp, 0}, {"scrollPageDown:", Key::pageDown, 0},
        {"insertNewline:", Key::enter, 0}, {"insertLineBreak:", Key::enter, 0}, {"insertNewlineIgnoringFieldEditor:", Key::enter, 0},
        {"insertTab:", Key::tab, 0}, {"insertBacktab:", Key::tab, pv::ui::shift}, {"cancelOperation:", Key::escape, 0},
    };
    for (const Map& m : map) if (!std::strcmp(sel_getName(selector), m.name)) { client->key(m.key, m.modifiers); return; }
}
@end

namespace pv::plugin {
namespace {

// PV_IME_TEST: keys through NSApp, then the calls an input method makes for a composition and its commit.
void selfTest(PVTextInputView* view) {
    auto after = [](double seconds, void (^block)(void)) {
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, int64_t(seconds * NSEC_PER_SEC)), dispatch_get_main_queue(), block);
    };
    static bool done = false;
    if (std::exchange(done, true)) return;
    [view retain];
    after(0.2, ^{
        for (NSString* c in @[ @"a", @"b" ]) for (NSEventType type : {NSEventTypeKeyDown, NSEventTypeKeyUp})
            [NSApp postEvent:[NSEvent keyEventWithType:type location:NSZeroPoint modifierFlags:0 timestamp:0 windowNumber:view.window.windowNumber context:nil
                characters:c charactersIgnoringModifiers:c isARepeat:NO keyCode:[c isEqualToString:@"a"] ? 0 : 11] atStart:NO];
    });
    after(0.6, ^{ if (view->client) [view setMarkedText:@"にほん" selectedRange:NSMakeRange(3, 0) replacementRange:NSMakeRange(NSNotFound, 0)]; });
    after(1.2, ^{
        NSRect r = [view firstRectForCharacterRange:NSMakeRange(0, 0) actualRange:nullptr];
        if (tracing()) std::fprintf(stderr, "PV ime caret %.0f,%.0f %.0fx%.0f\n", r.origin.x, r.origin.y, r.size.width, r.size.height);
        if (view->client) [view insertText:@"日本" replacementRange:NSMakeRange(NSNotFound, 0)];
        [view release];
    });
}

class MacTextInput final : public TextInput {
public:
    ~MacTextInput() override { end(); [view_ release]; }
    bool begin(TextInputClient& client, const Rect& area) override {
        @autoreleasepool {
            if (active()) { view_->area = area; return true; }
            [view_ release];
            view_ = nil;
            NSWindow* window = NSApp.keyWindow;
            NSView* content = window.contentView;
            if (!content) return false;
            NSPoint inside = NSMakePoint(area.x + 1, area.y + 1);
            if (!content.isFlipped) inside.y = content.bounds.size.height - inside.y;
            view_ = [[PVTextInputView alloc] initWithFrame:NSMakeRect(0, 0, 1, 1)];
            view_->client = &client;              // set first: becoming first responder may already send area events
            view_->area = area;
            view_->previous = window.firstResponder;
            view_->target = [content hitTest:[content convertPoint:inside toView:content.superview]];
            if (!view_->target) view_->target = content;
            [content addSubview:view_];
            if (![window makeFirstResponder:view_]) { view_->client = nullptr; [view_ removeFromSuperview]; return false; }
            if (tracing()) std::fprintf(stderr, "PV text input begins\n");
            if (std::getenv("PV_IME_TEST")) selfTest(view_);
            return true;
        }
    }
    void end() override {
        @autoreleasepool {
            if (!active()) return;
            view_->client = nullptr;
            NSWindow* window = view_.window;
            if (window && window.firstResponder == view_) {
                NSResponder* p = view_->previous;
                BOOL restored = [p isKindOfClass:NSView.class] && [(NSView*)p window] == window && [window makeFirstResponder:p];
                if (!restored) [window makeFirstResponder:nil];
            }
            [view_->target setNeedsDisplay:YES];
            [view_ removeFromSuperview];
            if (tracing()) std::fprintf(stderr, "PV text input ends\n");
        }
    }
    bool active() const override { return view_ && view_->client; }
    bool ownsFocus() const override { return active(); }
private:
    PVTextInputView* view_ = nil;
};
}  // namespace

std::unique_ptr<TextInput> TextInput::create() { return std::make_unique<MacTextInput>(); }

}  // namespace pv::plugin
