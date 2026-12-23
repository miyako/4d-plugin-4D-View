// The entry point 4D calls: lifecycle and dispatch only.
#include "SdkHost.h"
#include "../render/Render.h"

void PluginMain(PA_long32 selector, PA_PluginParameters params) {
    try {
        switch (selector) {
            case kInitPlugin: case kServerInitPlugin: pv::plugin::start(); return;
            case kDeinitPlugin: case kServerDeinitPlugin: pv::plugin::stop(); return;
            case kCloseProcess: return;           // offscreen areas belong to the database, not to a process
            default: break;
        }
        pv::render::install();
        pv::plugin::useSystemFormats();
        if (selector == 1) pv::plugin::areaEvent(params);
        else pv::plugin::dispatch(selector, params);
    } catch (...) {}                                                              // no exception may reach 4D
}
