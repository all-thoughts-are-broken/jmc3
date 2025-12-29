#pragma once

#include <string>
#include <vector>
#include <utility>
#include <memory>
#include <atomic>
#include <spdlog/spdlog.h>
#include <BS_thread_pool.hpp>
#include <cpr/cpr.h>
#include <napi.h>

#include "image.h"

namespace jmc3 {
    struct DownloadTask {
        std::string url;
        std::string savePath;
    };
    // 下载结果结构体
    struct DownloadResult {
        std::string url;
        std::string savePath;
        bool success;
        std::string errorMsg;
        int retries;
    };
    // 配置结构体
    struct DownloaderConfig {
        int maxRetries = 3;
        int timeout = 30;          // 秒
        bool useProxy = false;
        std::string proxy = "";
    };

    // 单个文件下载
    static bool download(
        const std::string &url,
        const std::string &savePath,
        int timeout,
        bool useProxy,
        const std::string &proxy
        ) {
        namespace fs = std::filesystem;
        spdlog::info("开始下载: url: {}", url);
        try {
            // 先创建目录和文件流，准备直接写入硬盘
            fs::path savePath_obj(savePath);

            // 创建父目录
            std::error_code ec;
            fs::create_directories(savePath_obj.parent_path(), ec);
            if (ec) {
                spdlog::error("无法创建目录: {}", ec.message());
                return false;
            }

            // 打开文件流 (注意使用 binary 模式)
            std::ofstream file(savePath, std::ios::binary);
            if (!file.is_open()) {
                spdlog::error("无法创建/打开文件: {}, url: {}", savePath, url);
                return false;
            }
            cpr::Response response;

            auto writeCallBack = cpr::WriteCallback{[&file](std::string_view data, intptr_t) {
                if (file.good()) {
                    file.write(data.data(), data.size());
                    // 返回 true 表示继续下载，返回 false 会中断下载
                    return true;
                }
                return false;
            }};

            if (useProxy) {
                response = cpr::Get(
                cpr::Url{url},
                cpr::Timeout{timeout * 1000},  // 转换为毫秒
                cpr::Proxies{{"http", proxy}, {"https", proxy}},
                writeCallBack);
            } else {
                response = cpr::Get(
                    cpr::Url{url},
                    cpr::Timeout{timeout * 1000},  // 转换为毫秒
                    writeCallBack);
            }

            // 不仅要关闭文件，还要检查下载是否真的完成
            file.close();

            // 检查传输层错误 (例如超时、连接中断)
            if (response.error) {
                spdlog::error("下载传输失败 (cpr/curl error): {}, url: {}", response.error.message, url);
                // 下载失败，删除损坏的文件，避免留下烂图
                fs::remove(savePath);
                return false;
            }

            if (response.status_code != 200) {
                spdlog::error("HTTP Error status: {}, url: {}", response.status_code, url);
                fs::remove(savePath);
                return false;
            }

            spdlog::info("下载成功: url: {}, savePath: {}", url, savePath);
            return true;
        } catch (const std::exception &e) {
            spdlog::error("failed to download url: {}, error: {}", url, e.what());
            return false;
        }
    };
    // 单个文件下载（带重试）
    static DownloadResult downloadWithRetry(
        const std::string &url,
        const std::string &savePath,
        int timeout,
        bool useProxy,
        int maxRetries,
        const std::string &proxy
        ) {
        DownloadResult result{
            .url = url,
            .savePath = savePath,
            .success = false,
            .errorMsg = "",
            .retries = 0
        };
        for (int attempt = 0; attempt <= maxRetries; ++attempt) {
            result.retries = attempt;

            try {
                if (download(url, savePath, timeout, useProxy, proxy)) {
                    result.success = true;
                    return result;
                }
            } catch (const std::exception& e) {
                result.errorMsg = e.what();
            }

            // 如果不是最后一次尝试，进行延迟重试
            if (attempt < maxRetries) {
                int delay = 1000 * (attempt + 1);  // 指数退避：1s, 2s, 3s...
                spdlog::info("⟳ Retry {} / {} for {} (waiting {} ms...)", attempt + 1, maxRetries, url, delay);
                std::this_thread::sleep_for(std::chrono::milliseconds(delay));
            }
        }

        result.errorMsg = "Failed after " + std::to_string(maxRetries + 1) + " attempts";
        return result;
    };
    class Downloader : public Napi::ObjectWrap<Downloader> {
    public:
        static Napi::Object Init(Napi::Env env, Napi::Object exports);
        Downloader(const Napi::CallbackInfo &info);
    private:
        int maxRetries_;
        int timeout_;
        bool useProxy_;
        std::string proxy_;
        // 异步方法
        Napi::Value DownloadAsync(const Napi::CallbackInfo &info);
        Napi::Value DownloadWithRetryAsync(const Napi::CallbackInfo &info);
        Napi::Value DownloadBatchAsync(const Napi::CallbackInfo &info);
    };

    class DownloadWorker : public Napi::AsyncWorker {
    public:
        DownloadWorker(
        Napi::Env env,
        const std::string &url,
        const std::string &savePath,
        int timeout,
        bool useProxy,
        const std::string &proxy
        ) : AsyncWorker(env),
        url_(url),
        savePath_(savePath),
        timeout_(timeout),
        useProxy_(useProxy),
        proxy_(proxy),
        deferred_(Napi::Promise::Deferred::New(env)) {}
        ~DownloadWorker() {}

        Napi::Promise GetPromise() {
            return deferred_.Promise();
        }

        void Execute() override {
            result_ = download(url_, savePath_, timeout_, useProxy_, proxy_);
        }

        void OnOK() override {
            deferred_.Resolve(Napi::Boolean::New(Env(), result_));
        }
    private:
        std::string url_;
        std::string savePath_;
        int timeout_;
        bool useProxy_;
        std::string proxy_;
        bool result_;
        Napi::Promise::Deferred deferred_;
    };
    class DownloadWithRetryWorker : public Napi::AsyncWorker {
    public:
        DownloadWithRetryWorker(
            Napi::Env env,
            const std::string &url,
            const std::string &savePath,
            int timeout,
            bool useProxy,
            const std::string &proxy,
            int maxRetries
            ) : AsyncWorker(env),
            url_(url),
            savePath_(savePath),
            timeout_(timeout),
            useProxy_(useProxy),
            proxy_(proxy),
            maxRetries_(maxRetries),
            deferred_(Napi::Promise::Deferred::New(env)) {}
        ~DownloadWithRetryWorker() {}

        Napi::Promise GetPromise() {
            return deferred_.Promise();
        }

        void Execute() override {
            DownloadResult result = downloadWithRetry(url_, savePath_, timeout_, useProxy_, maxRetries_, proxy_);
            if (result.success) {
                result_ = true;
            } else {
                result_ = false;
            }
        }

        void OnOK() override {
            deferred_.Resolve(Napi::Boolean::New(Env(), result_));
        }

    private:
        std::string url_;
        std::string savePath_;
        int timeout_;
        bool useProxy_;
        std::string proxy_;
        int maxRetries_;
        bool result_;
        Napi::Promise::Deferred deferred_;
    };
    class DownloadBatchWorker : public Napi::AsyncWorker {
    public:
        DownloadBatchWorker(
            Napi::Env env,
            const std::vector<DownloadTask> &tasks,
            int numThreads,
            int timeout,
            bool useProxy,
            const std::string &proxy,
            int maxRetries
            ) : AsyncWorker(env),
            tasks_(tasks),
            numThreads_(numThreads),
            timeout_(timeout),
            useProxy_(useProxy),
            proxy_(proxy),
            maxRetries_(maxRetries),
            deferred_(Napi::Promise::Deferred::New(env)) {}
        ~DownloadBatchWorker() {}

        Napi::Promise GetPromise() {
            return deferred_.Promise();
        }

        void Execute() override {
            if (numThreads_ <= 0) {
                numThreads_ = static_cast<int>(std::thread::hardware_concurrency() * 2);
            }

            std::vector<DownloadResult> failedTasks;
            std::mutex resultsMutex;

            // 创建线程池
            BS::thread_pool pool(numThreads_);

            // 提交所有任务
            for (const auto &task : tasks_) {
                pool.detach_task([this, task, &failedTasks, &resultsMutex]() {
                    DownloadResult result = downloadWithRetry(
                        task.url,
                        task.savePath,
                        timeout_,
                        useProxy_,
                        maxRetries_,
                        proxy_
                        );
                    if (!result.success) {
                        std::lock_guard<std::mutex> lock(resultsMutex);
                        failedTasks.push_back(result);
                    }
                });
            }

            // 等待所有任务完成
            pool.wait();

            failedTasks_ = failedTasks;
        }

        void OnOK() override {
            Napi::Env env = Env();
            Napi::Array result = Napi::Array::New(env, failedTasks_.size());

            for (size_t i = 0; i < failedTasks_.size(); i++) {
                Napi::Object obj = Napi::Object::New(env);
                obj.Set("url", Napi::String::New(env, failedTasks_[i].url));
                obj.Set("savePath", Napi::String::New(env, failedTasks_[i].savePath));
                obj.Set("success", Napi::Boolean::New(env, failedTasks_[i].success));
                obj.Set("errorMsg", Napi::String::New(env, failedTasks_[i].errorMsg));
                obj.Set("retries", Napi::Number::New(env, failedTasks_[i].retries));
                result[i] = obj;
            }

            deferred_.Resolve(result);
        }
    private:
        std::vector<DownloadTask> tasks_;
        std::vector<DownloadResult> failedTasks_;
        int numThreads_;
        int timeout_;
        bool useProxy_;
        std::string proxy_;
        int maxRetries_;
        Napi::Promise::Deferred deferred_;
    };
}
