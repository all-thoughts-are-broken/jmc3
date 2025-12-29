#include "pdf.h"

namespace {
    struct ImageInfo {
        unsigned int width;
        unsigned int height;
        double scale;
        std::unique_ptr<PoDoFo::PdfImage> image;
    };
    unsigned int getMostFrequentWidth(const std::vector<ImageInfo> &imageInfos) {
        if (imageInfos.empty()) return 0;

        std::unordered_map<unsigned int, int> counts;
        for (const auto &info : imageInfos) {
            counts[info.width]++;
        }

        unsigned int mostFrequent = imageInfos[0].width;
        int maxCount = 0;
        for (const auto &[width, count] : counts) {
            if (count > maxCount) {
                maxCount = count;
                mostFrequent = width;
            }
        }
        return mostFrequent;
    }

    class convertImagesToPDFWorker : public Napi::AsyncWorker {
    public:
        convertImagesToPDFWorker(Napi::Env env, std::vector<std::string> &images, const std::string &output)
        : AsyncWorker(env),
        images_(images),
        output_(output),
        deferred_(Napi::Promise::Deferred::New(env)
            ) {}
        ~convertImagesToPDFWorker() {}

        Napi::Promise GetPromise() {
            return deferred_.Promise();
        }

        void Execute() override {
            using namespace PoDoFo;
            try {
                PdfMemDocument document;
                // 对图片路径排序
                std::sort(images_.begin(), images_.end());
                // 读取所有图片
                std::vector<ImageInfo> imageInfos;
                for (const auto &image : images_) {
                    std::unique_ptr<PdfImage> img = document.CreateImage();
                    img->Load(image);
                    imageInfos.push_back(ImageInfo{img->GetWidth(), img->GetHeight(), 1, std::move(img)});
                }
                // 确定页面大小
                unsigned int targetWidth = getMostFrequentWidth(imageInfos);
                unsigned totalHeight = 0;
                for (auto &imageInfo : imageInfos) {
                    // 计算 scale
                    if (imageInfo.width != targetWidth) {
                        imageInfo.scale = static_cast<double>(targetWidth) / imageInfo.width;
                        totalHeight += imageInfo.height * static_cast<unsigned int>(imageInfo.scale);
                    }
                    totalHeight += imageInfo.height;
                }
                PdfPage &page = document.GetPages().CreatePage(Rect(0, 0, targetWidth, totalHeight));
                PdfPainter painter;
                painter.SetCanvas(page);
                // 绘制图片
                unsigned int currentY = totalHeight;
                for (auto &imageInfo : imageInfos) {
                    currentY -= imageInfo.height;
                    painter.DrawImage(*imageInfo.image, 0, currentY, imageInfo.scale, imageInfo.scale);
                    // 释放掉图片
                    imageInfo.image.reset();
                }
                // 结束绘制
                painter.FinishDrawing();
                // 保存
                document.Save(output_);
                spdlog::info("PDF 创建成功: {}, 尺寸: {}x{}", output_, targetWidth, totalHeight);
                result_ = true;
            } catch (const std::exception &e) {
                spdlog::error("PoDoFo 错误: {}", e.what());
            }
        }

        void OnOK() override {
            deferred_.Resolve(Napi::Boolean::New(Env(), result_));
        }
    private:
        std::vector<std::string> images_;
        std::string output_;
        bool result_ = false;
        Napi::Promise::Deferred deferred_;
    };

    class mergePDFsWorker : public Napi::AsyncWorker {
    public:
        mergePDFsWorker(Napi::Env env, std::vector<std::string> &pdfs, const std::string &output)
        : AsyncWorker(env),
        pdfs_(pdfs),
        output_(output),
        deferred_(Napi::Promise::Deferred::New(env)
            ) {}
        ~mergePDFsWorker() {}

        Napi::Promise GetPromise() {
            return deferred_.Promise();
        }

        void Execute() override {
            using namespace PoDoFo;

            if (pdfs_.empty()) {
                return;
            }

            try {
                PdfMemDocument mergedDoc;

                for (const auto &pdf : pdfs_) {
                    PdfMemDocument sourceDoc;
                    sourceDoc.Load(pdf);

                    // 0.10.x 版本 API
                    mergedDoc.GetPages().AppendDocumentPages(sourceDoc);
                }

                mergedDoc.Save(output_);
                spdlog::info("PDF 合并成功: {}", output_);
                result_ = true;

            } catch (const std::exception &e) {
                spdlog::error("failed to merge pdfs: {}", e.what());
            }
        }

        void OnOK() override {
            deferred_.Resolve(Napi::Boolean::New(Env(), result_));
        }
    private:
        std::vector<std::string> pdfs_;
        std::string output_;
        bool result_ = false;
        Napi::Promise::Deferred deferred_;
    };

    class setPDFPasswordWorker : public Napi::AsyncWorker {
    public:
        setPDFPasswordWorker(Napi::Env env, const std::string &inputPath, const std::string &outputPath, const std::string &password)
        : AsyncWorker(env),
        inputPath_(inputPath),
        outputPath_(outputPath),
        password_(password),
        deferred_(Napi::Promise::Deferred::New(env)
            ) {}
        ~setPDFPasswordWorker() {}

        Napi::Promise GetPromise() {
            return deferred_.Promise();
        }

        void Execute() override {
            using namespace PoDoFo;
            try {
                PdfMemDocument document;
                document.Load(inputPath_);
                // 创建加密对象 (用户密码, 所有者密码)
                auto encrypt = PdfEncrypt::Create(password_, password_);

                // 设置加密
                document.SetEncrypt(std::move(encrypt));

                // 保存到新文件
                document.Save(outputPath_);

                spdlog::info("pdf: {} 设置密码: {} 成功", inputPath_, password_);
                result_ = true;
            } catch (const std::exception &e) {
                spdlog::error("设置 pdf 密码失败: {}", e.what());
            }
        }

        void OnOK() override {
            deferred_.Resolve(Napi::Boolean::New(Env(), result_));
        }
    private:
        std::string inputPath_;
        std::string outputPath_;
        const std::string password_;
        bool result_ = false;
        Napi::Promise::Deferred deferred_;
    };
}

namespace jmc3 {
    Napi::Value convertImagesToPDFAsync(const Napi::CallbackInfo &info) {
        Napi::Env env = info.Env();

        if (info.Length() < 2 || !info[0].IsArray() || !info[1].IsString()) {
            Napi::TypeError::New(env, "参数错误").ThrowAsJavaScriptException();
            return env.Null();
        }

        Napi::Array jsArray = info[0].As<Napi::Array>();
        std::string outputPath = info[1].As<Napi::String>().Utf8Value();

        std::vector<std::string> images;
        size_t length = jsArray.Length();

        for (size_t i = 0; i < length; i++) {
            Napi::Value val = jsArray[i];

            if (val.IsString()) {
                images.push_back(val.As<Napi::String>().Utf8Value());
            }
        }

        auto *worker = new convertImagesToPDFWorker(env, images, outputPath);
        Napi::Promise promise = worker->GetPromise();
        worker->Queue();

        return promise;
    };

    Napi::Value mergePDFsAsync(const Napi::CallbackInfo &info) {
        Napi::Env env = info.Env();

        if (info.Length() < 2 || !info[0].IsArray() || !info[1].IsString()) {
            Napi::TypeError::New(env, "参数错误").ThrowAsJavaScriptException();
            return env.Null();
        }

        Napi::Array jsArray = info[0].As<Napi::Array>();
        std::string outputPath = info[1].As<Napi::String>().Utf8Value();

        std::vector<std::string> pdfs;
        size_t length = jsArray.Length();

        for (size_t i = 0; i < length; i++) {
            Napi::Value val = jsArray[i];

            if (val.IsString()) {
                pdfs.push_back(val.As<Napi::String>().Utf8Value());
            }
        }

        auto *worker = new mergePDFsWorker(env, pdfs, outputPath);
        Napi::Promise promise = worker->GetPromise();
        worker->Queue();

        return promise;
    };

    Napi::Value setPDFPasswordAsync(const Napi::CallbackInfo &info) {
        const Napi::Env env = info.Env();

        if (info.Length() < 3 || !info[0].IsString() || !info[1].IsString() || !info[2].IsString()) {
            Napi::TypeError::New(env, "参数错误").ThrowAsJavaScriptException();
            return env.Null();
        }

        std::string inputPath = info[0].As<Napi::String>().Utf8Value();
        std::string outputPath = info[1].As<Napi::String>().Utf8Value();
        std::string password = info[2].As<Napi::String>().Utf8Value();

        auto *worker = new setPDFPasswordWorker(env, inputPath, outputPath, password);
        Napi::Promise promise = worker->GetPromise();
        worker->Queue();

        return promise;
    }

}
