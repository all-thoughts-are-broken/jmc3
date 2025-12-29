#include "download.h"

namespace jmc3 {
    Napi::Object Downloader::Init(Napi::Env env, Napi::Object exports) {
        Napi::Function func = DefineClass(env, "Downloader", {
            // 实例方法
            InstanceMethod("downloadAsync", &Downloader::DownloadAsync),
            InstanceMethod("downloadWithRetryAsync", &Downloader::DownloadWithRetryAsync),
            InstanceMethod("downloadBatchAsync", &Downloader::DownloadBatchAsync)
        });

        Napi::FunctionReference *constructor = new Napi::FunctionReference();
        *constructor = Napi::Persistent(func);
        env.SetInstanceData(constructor);

        exports.Set("Downloader", func);
        return exports;
    }

    // 构造函数
    Downloader::Downloader(const Napi::CallbackInfo &info)
    : ObjectWrap<Downloader>(info) {

        DownloaderConfig config{
            .maxRetries = 3,
            .timeout = 3,
            .useProxy = false,
            .proxy = ""
        };

        if (info[0].IsObject()) {

            Napi::Object obj = info[0].As<Napi::Object>();

            if (obj.Has("maxRetries")) {
                config.maxRetries = obj.Get("maxRetries").As<Napi::Number>().Int32Value();
            }

            if (obj.Has("useProxy")) {
                config.useProxy = obj.Get("useProxy").As<Napi::Boolean>().Value();
            }

            if (obj.Has("proxy")) {
                config.proxy = obj.Get("proxy").As<Napi::String>().Utf8Value();
            }

            if (obj.Has("timeout")) {
                config.timeout = obj.Get("timeout").As<Napi::Number>().Int32Value();
            }
        }

        timeout_ = config.timeout;
        useProxy_ = config.useProxy;
        proxy_ = config.proxy;
        maxRetries_ = config.maxRetries;
    }

    Napi::Value Downloader::DownloadAsync(const Napi::CallbackInfo &info) {
        const Napi::Env env = info.Env();

        if (info.Length() < 2 || !info[0].IsString() || !info[1].IsString()) {
            Napi::TypeError::New(env, ", 需要两个字符串参数: url, savePath").ThrowAsJavaScriptException();
            return env.Null();
        }

        std::string url = info[0].As<Napi::String>().Utf8Value();
        std::string savePath = info[1].As<Napi::String>().Utf8Value();

        DownloadWorker *worker = new DownloadWorker(env, url, savePath, timeout_, useProxy_, proxy_);
        Napi::Promise promise = worker->GetPromise();
        worker->Queue();

        return promise;
    }

    Napi::Value Downloader::DownloadWithRetryAsync(const Napi::CallbackInfo &info) {
        const Napi::Env env = info.Env();

        if (info.Length() < 2 || !info[0].IsString() || !info[1].IsString()) {
            Napi::TypeError::New(env, ", 需要两个字符串参数: url, savePath").ThrowAsJavaScriptException();
            return env.Null();
        }

        std::string url = info[0].As<Napi::String>().Utf8Value();
        std::string savePath = info[1].As<Napi::String>().Utf8Value();

        DownloadWithRetryWorker *worker = new DownloadWithRetryWorker(env, url, savePath, timeout_, useProxy_, proxy_, maxRetries_);
        Napi::Promise promise = worker->GetPromise();
        worker->Queue();

        return promise;
    }

    Napi::Value Downloader::DownloadBatchAsync(const Napi::CallbackInfo &info) {
        const Napi::Env env = info.Env();

        if (info.Length() < 2 || !info[0].IsArray() || !info[1].IsNumber()) {
            Napi::TypeError::New(env, "参数错误").ThrowAsJavaScriptException();
            return env.Null();
        }

        Napi::Array jsArray = info[0].As<Napi::Array>();
        int numThreads = info[1].As<Napi::Number>().Int32Value();

        std::vector<DownloadTask> tasks;
        size_t length = jsArray.Length();

        for (size_t i = 0; i < length; i++) {
            Napi::Value val = jsArray[i];

            if (!val.IsObject()) {
                // 跳过非对象元素，或者抛出异常
                continue;
            }

            Napi::Object obj = val.As<Napi::Object>();
            DownloadTask task;

            // 获取 url
            if (obj.Has("url") && obj.Get("url").IsString()) {
                task.url = obj.Get("url").As<Napi::String>().Utf8Value();
            } else {
                // 可以设置默认值或抛出异常
                task.url = "";
            }

            // 获取 savePath
            if (obj.Has("savePath") && obj.Get("savePath").IsString()) {
                task.savePath = obj.Get("savePath").As<Napi::String>().Utf8Value();
            } else {
                task.savePath = "";
            }

            tasks.push_back(task);
        }

        DownloadBatchWorker *worker = new DownloadBatchWorker(env, tasks, numThreads, timeout_, useProxy_, proxy_, maxRetries_);
        Napi::Promise promise = worker->GetPromise();
        worker->Queue();

        return promise;
    }
}
