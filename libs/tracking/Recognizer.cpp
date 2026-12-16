#include "Recognizer.hpp"
#include <onnxruntime_cxx_api.h>
#include <cmath>

namespace cst {
namespace {
constexpr int Width = 128, Height = 256, Plane = Width*Height;
constexpr int MinWidth = 16, MinHeight = 32;
Ort::SessionOptions options() {
    Ort::SessionOptions value;
    value.SetIntraOpNumThreads(2);
    value.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
    return value;
}
}

struct Recognizer::Model {
    explicit Model(const QString& path) : session(env, path.toStdWString().c_str(), options()) {
        Ort::AllocatorWithDefaultOptions allocator;
        inputName = session.GetInputNameAllocated(0, allocator).get();
        outputName = session.GetOutputNameAllocated(0, allocator).get();
        // The type info owns the shape info, so it has to stay alive while the shape is read.
        const auto input = session.GetInputTypeInfo(0), output = session.GetOutputTypeInfo(0);
        const auto in = input.GetTensorTypeAndShapeInfo().GetShape(), out = output.GetTensorTypeAndShapeInfo().GetShape();
        if (in.size() != 4 || in[1] != 3 || in[2] != Height || in[3] != Width || out.size() < 2 || out[1] != int64_t(Look{}.size()))
            throw std::runtime_error("Unexpected person-recognition model layout");
    }
    LookPtr describe(const QImage& image) {
        for (int y = 0; y < Height; ++y) {
            const auto* row = reinterpret_cast<const QRgb*>(image.constScanLine(y));
            for (int x = 0; x < Width; ++x) {
                const int i = y*Width+x;
                tensor[i] = (qRed(row[x])/255.f-0.485f)/0.229f;
                tensor[i+Plane] = (qGreen(row[x])/255.f-0.456f)/0.224f;
                tensor[i+2*Plane] = (qBlue(row[x])/255.f-0.406f)/0.225f;
            }
        }
        const std::array<int64_t,4> shape{1,3,Height,Width};
        auto mem = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
        auto input = Ort::Value::CreateTensor<float>(mem, tensor.data(), tensor.size(), shape.data(), shape.size());
        const char* in = inputName.c_str();
        const char* out = outputName.c_str();
        const auto outputs = session.Run(Ort::RunOptions{nullptr}, &in, &input, 1, &out, 1);
        auto look = std::make_shared<Look>();
        if (outputs[0].GetTensorTypeAndShapeInfo().GetElementCount() != look->size())
            throw std::runtime_error("Unexpected person-recognition output layout");
        const auto* values = outputs[0].GetTensorData<float>();
        double sum = 0;
        for (size_t i = 0; i < look->size(); ++i) sum += double(values[i])*values[i];
        const double length = std::sqrt(sum);
        // A blank or invalid result has no direction to compare.
        if (!(length > 0) || !std::isfinite(length)) return {};
        for (size_t i = 0; i < look->size(); ++i) (*look)[i] = float(values[i]/length);
        return look;
    }
private:
    Ort::Env env{ORT_LOGGING_LEVEL_ERROR,"Cam Subject Tracker"};
    Ort::Session session;
    std::string inputName, outputName;
    std::vector<float> tensor = std::vector<float>(3*Plane);
};
Recognizer::Recognizer(const QString& modelPath) : model_(std::make_unique<Model>(modelPath)) {}
Recognizer::~Recognizer() = default;
LookPtr Recognizer::describe(const QImage& source, const QRectF& box) {
    const QRectF pixels(box.x()*source.width(), box.y()*source.height(), box.width()*source.width(), box.height()*source.height());
    const auto crop = pixels.intersected(QRectF(source.rect())).toRect();
    if (crop.width() < MinWidth || crop.height() < MinHeight) return {};
    // The model was trained on people stretched to this shape, so the aspect ratio is not kept.
    return model_->describe(source.copy(crop).scaled(Width,Height,Qt::IgnoreAspectRatio,Qt::SmoothTransformation)
                                .convertToFormat(QImage::Format_RGB32));
}
}
