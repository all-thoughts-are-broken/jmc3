#include "image.h"

namespace jmc3 {
    Napi::Object ImageProcessor::Init(Napi::Env env, Napi::Object exports) {
        Napi::Function func = DefineClass(env, "ImageProcessor", {
            // 实例方法
            InstanceMethod("decodeImageAsync", &ImageProcessor::DecodeImageAsync),
            InstanceMethod("decodeImageBatchAsync", &ImageProcessor::DecodeImageBatchAsync)
        });

        Napi::FunctionReference *constructor = new Napi::FunctionReference();
        *constructor = Napi::Persistent(func);
        env.SetInstanceData(constructor);

        exports.Set("ImageProcessor", func);
        return exports;
    }

    ImageProcessor::ImageProcessor(const Napi::CallbackInfo &info)
    : ObjectWrap<ImageProcessor>(info), aid_(0) {
        Napi::Env env = info.Env();

        if (info.Length() < 1) {
            Napi::TypeError::New(env, "需要数字型 aid 参数").ThrowAsJavaScriptException();
            return;
        }

        aid_ = info[0].As<Napi::Number>().Int32Value();
    }


    Napi::Value ImageProcessor::DecodeImageAsync(const Napi::CallbackInfo &info) {
        Napi::Env env = info.Env();
        if (info.Length() < 2 || !info[0].IsString() || !info[1].IsString()) {
            Napi::TypeError::New(env, "参数错误, 需要两个字符串参数: inputPath, outputPath").ThrowAsJavaScriptException();
            return env.Null();
        }

        std::string inputPath = info[0].As<Napi::String>();
        std::string outputPath = info[1].As<Napi::String>();

        auto *worker = new DecodeImageWorker(env, aid_, inputPath, outputPath);
        Napi::Promise promise = worker->GetPromise();
        worker->Queue();

        return promise;
    }

    Napi::Value ImageProcessor::DecodeImageBatchAsync(const Napi::CallbackInfo &info) {
        Napi::Env env = info.Env();
        if (info.Length() < 2 || !info[0].IsArray() || !info[1].IsNumber()) {
            Napi::TypeError::New(env, "参数错误").ThrowAsJavaScriptException();
            return env.Null();
        }

        Napi::Array jsArray = info[0].As<Napi::Array>();
        int numThreads = info[1].As<Napi::Number>().Int32Value();

        std::vector<DecodeImageTask> tasks;
        size_t length = jsArray.Length();

        for (size_t i = 0; i < length; i++) {
            Napi::Value val = jsArray[i];

            if (!val.IsObject()) {
                // 跳过非对象元素，或者抛出异常
                continue;
            }

            Napi::Object obj = val.As<Napi::Object>();
            DecodeImageTask task;

            // 获取 inputPath
            if (obj.Has("inputPath") && obj.Get("inputPath").IsString()) {
                task.inputPath = obj.Get("inputPath").As<Napi::String>().Utf8Value();
            } else {
                // 可以设置默认值或抛出异常
                task.inputPath = "";
            }

            // 获取 outputPath
            if (obj.Has("outputPath") && obj.Get("outputPath").IsString()) {
                task.outputPath = obj.Get("outputPath").As<Napi::String>().Utf8Value();
            } else {
                task.outputPath = "";
            }

            tasks.push_back(task);
        }

        auto *worker = new DecodeImageBatchWorker(env, tasks, numThreads, aid_);
        Napi::Promise promise = worker->GetPromise();
        worker->Queue();

        return promise;
    }
}
