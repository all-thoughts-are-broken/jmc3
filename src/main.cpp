#include <napi.h>
#include "crypto.h"
#include "download.h"
#include "image.h"
#include "pdf.h"

Napi::Object Init(Napi::Env env, Napi::Object exports) {
    jmc3::ImageProcessor::Init(env, exports);
    jmc3::Downloader::Init(env, exports);
    exports.Set("convertImagesToPDFAsync", Napi::Function::New(env, jmc3::convertImagesToPDFAsync));
    exports.Set("mergePDFsAsync", Napi::Function::New(env, jmc3::mergePDFsAsync));
    exports.Set("setPDFPasswordAsync", Napi::Function::New(env, jmc3::setPDFPasswordAsync));

    return exports;
}

NODE_API_MODULE('jmc3', Init)
