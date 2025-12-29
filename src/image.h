#pragma once

#include <napi.h>
#include <opencv2/opencv.hpp>
#include <spdlog/spdlog.h>
#include <string>
#include <vector>
#include <atomic>
#include <BS_thread_pool.hpp>
#include "crypto.h"


static bool decodeImage(int aid, const std::string &inputPath, const std::string &outputPath) {
    spdlog::info("开始处理: {}", inputPath);
    try {
        cv::Mat image = cv::imread(inputPath);
        if (image.empty()) {
            spdlog::error("读取图片失败: {}", inputPath);
            return false;
        }
        // 获取图片信息
        int width = image.cols;
        int height = image.rows;

        // 计算图片分段数
        int segments = jmc3::countImageSegments(aid, inputPath);
        if (segments == 0) {
            // 直接保存结果图像为JPEG
            if (!cv::imwrite(outputPath, image)) {
                spdlog::error("图片保存失败: {}", outputPath);
                return false;
            }
            spdlog::info("还原成功: {}", outputPath);
            return true;
        }

        // 计算每段高度
        int segmentHeight = height / segments;
        int remainder = height % segments;

        // 创建一张新的图片
        cv::Mat dstImg(height, width, CV_8UC3, cv::Scalar(255, 255, 255));

        // 当前粘贴位置Y坐标
        int dstY = 0;

        for (int i = 0; i < segments; i++) {
            // 计算当前分段高度
            int currentSegmentHeight = segmentHeight;
            if (i == 0) {
                currentSegmentHeight += remainder;
            }

            // 计算源图中的Y坐标（从底部开始）
            int srcY = height - (segmentHeight * (i + 1) + remainder);

            // 如果源图坐标过低，限制在范围内
            if (srcY < 0) {
                srcY = 0;
            }

            // 提取图像分段
            cv::Rect srcROI(0, srcY, width, currentSegmentHeight);
            cv::Mat srcSegment = image(srcROI);

            // 将分段粘贴到新图像
            cv::Rect dstROI(0, dstY, srcSegment.cols, srcSegment.rows);
            srcSegment.copyTo(dstImg(dstROI));

            // 更新粘贴位置
            dstY += currentSegmentHeight;
        }

        // 保存结果图像为JPEG
        if (!cv::imwrite(outputPath, dstImg)) {
            spdlog::error("图片保存失败: {}", outputPath);
            return false;
        }
        spdlog::info("还原成功: {}", outputPath);
        return  true;
    } catch (const std::exception &e) {
        spdlog::error("还原图片出错: {}", e.what());
        return false;
    }

}

namespace jmc3 {
    struct DecodeImageTask {
        std::string inputPath;
        std::string outputPath;
    };
    class ImageProcessor : public Napi::ObjectWrap<ImageProcessor> {
    public:
        static Napi::Object Init(Napi::Env env, Napi::Object exports);
        ImageProcessor(const Napi::CallbackInfo &info);
    private:
        int aid_;
        // 异步方法
        Napi::Value DecodeImageAsync(const Napi::CallbackInfo &info);
        Napi::Value DecodeImageBatchAsync(const Napi::CallbackInfo &info);
    };

    class DecodeImageWorker : public Napi::AsyncWorker {
    public:
        DecodeImageWorker(Napi::Env env, int aid, const std::string &inputPath, const std::string &outputPath)
        : AsyncWorker(env),
        inputPath_(inputPath),
        outputPath_(outputPath),
        aid_(aid),
        deferred_(Napi::Promise::Deferred::New(env)) {};
        ~DecodeImageWorker() {};

        Napi::Promise GetPromise() {
            return deferred_.Promise();
        }

        void Execute() override {
            result_ = decodeImage(aid_, inputPath_, outputPath_);
       }

        void OnOK() override {
            deferred_.Resolve(Napi::Boolean::New(Env(), result_));
        };
    private:
        std::string inputPath_;
        std::string outputPath_;
        int aid_;
        bool result_ = false;
        Napi::Promise::Deferred deferred_;
    };
    class DecodeImageBatchWorker : public Napi::AsyncWorker {
    public:
        DecodeImageBatchWorker(Napi::Env env, const std::vector<DecodeImageTask> &tasks, int numThreads, int aid)
        : AsyncWorker(env),
        tasks_(tasks),
        numThreads_(numThreads),
        aid_(aid),
        deferred_(Napi::Promise::Deferred::New(env)) {};
        ~DecodeImageBatchWorker() {};

        Napi::Promise GetPromise() {
            return deferred_.Promise();
        }

        void Execute() override {
            if (numThreads_ <= 0) {
                numThreads_ = static_cast<int>(std::thread::hardware_concurrency());
            }

            std::vector<DecodeImageTask> failedTasks;
            std::mutex resultsMutex;

            // 创建线程池
            BS::thread_pool pool(numThreads_);

            // 提交所有任务（无需保存 futures）
            for (const auto &task : tasks_) {
                pool.detach_task([this, task, &failedTasks, &resultsMutex]() {
                    if (!decodeImage(aid_, task.inputPath, task.outputPath)) {
                        std::lock_guard<std::mutex> lock(resultsMutex);
                        failedTasks.push_back(task);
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
                obj.Set("inputPath", Napi::String::New(env, failedTasks_[i].inputPath));
                obj.Set("outputPath", Napi::String::New(env, failedTasks_[i].outputPath));
                result[i] = obj;
            }

            deferred_.Resolve(result);
        };
    private:
        std::vector<DecodeImageTask> tasks_;
        int numThreads_;
        std::vector<DecodeImageTask> failedTasks_;
        int aid_;
        Napi::Promise::Deferred deferred_;
    };
};
