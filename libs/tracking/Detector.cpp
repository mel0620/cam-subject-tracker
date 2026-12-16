#include "Crowd.hpp"
#include "Recognizer.hpp"
#include <onnxruntime_cxx_api.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <condition_variable>
#include <mutex>
#include <thread>

namespace cst {
namespace {
constexpr int Side = 416;
constexpr int Plane = Side * Side;
double area(QRectF r) { return r.width() * r.height(); }

class NanoDet {
public:
    explicit NanoDet(const QString& path)
        : session(env, path.toStdWString().c_str(), options()) {
        Ort::AllocatorWithDefaultOptions allocator;
        inputName = session.GetInputNameAllocated(0, allocator).get();
        for (size_t i = 0; i < session.GetOutputCount(); ++i)
            outputNames.emplace_back(session.GetOutputNameAllocated(i, allocator).get());
    }
    std::vector<Detection> detect(const QImage& image) {
        const QRect content(QPoint((Side-image.width())/2,(Side-image.height())/2), image.size());
        std::fill(tensor.begin(), tensor.end(), 0.f);
        for (int y = 0; y < image.height(); ++y) {
            const auto* row = reinterpret_cast<const QRgb*>(image.constScanLine(y));
            for (int x = 0; x < image.width(); ++x) {
                const int i = (y+content.y())*Side+x+content.x();
                tensor[i] = (qBlue(row[x])-103.53f)/57.375f;
                tensor[i+Plane] = (qGreen(row[x])-116.28f)/57.12f;
                tensor[i+2*Plane] = (qRed(row[x])-123.675f)/58.395f;
            }
        }
        const std::array<int64_t,4> shape{1,3,Side,Side};
        auto mem = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
        auto input = Ort::Value::CreateTensor<float>(mem, tensor.data(), tensor.size(), shape.data(), shape.size());
        const char* name = inputName.c_str();
        std::vector<const char*> names;
        for (const auto& out : outputNames) names.push_back(out.c_str());
        auto outputs = session.Run(Ort::RunOptions{nullptr}, &name, &input, 1, names.data(), names.size());
        std::vector<Detection> candidates;
        struct Level { const float* scores{}; const float* offsets{}; int count{}, stride{}, columns{}; };
        std::array<Level,4> levels{};
        for (const auto& output : outputs) {
            const auto dimensions = output.GetTensorTypeAndShapeInfo().GetShape();
            if (dimensions.size() < 2) continue;
            const int columns = int(std::sqrt(double(dimensions[dimensions.size()-2])));
            const auto channels = dimensions.back();
            if (columns <= 0 || columns*columns != dimensions[dimensions.size()-2]) continue;
            for (int i = 0; i < 4; ++i) {
                const int stride = 8 << i;
                if (columns != Side/stride && columns != (Side+stride-1)/stride) continue;
                auto& level = levels[i];
                level.count = columns*columns;
                level.stride = stride;
                level.columns = columns;
                if (channels == 80) level.scores = output.GetTensorData<float>();
                if (channels == 32) level.offsets = output.GetTensorData<float>();
            }
        }
        bool decoded = false;
        for (const auto& level : levels) {
            if (!level.scores || !level.offsets) continue;
            decoded = true;
            for (int i = 0; i < level.count; ++i) {
                const auto* scores = level.scores+i*80;
                const float score = scores[0];
                if (score < 0.28f || score < *std::max_element(scores+1,scores+80)) continue;
                const auto* distances = level.offsets+i*32;
                const double x = (i % level.columns)*level.stride + (level.stride-1)*0.5;
                const double y = (i / level.columns)*level.stride + (level.stride-1)*0.5;
                const auto rectangle = QRectF(QPointF(x-offset(distances)*level.stride,y-offset(distances+8)*level.stride),
                    QPointF(x+offset(distances+16)*level.stride,y+offset(distances+24)*level.stride)).intersected(QRectF(content));
                QRectF normalized((rectangle.x()-content.x())/content.width(), (rectangle.y()-content.y())/content.height(),
                    rectangle.width()/content.width(),rectangle.height()/content.height());
                if (normalized.width()>0.018 && normalized.height()>0.055) candidates.push_back({normalized,score});
            }
        }
        if (!decoded) throw std::runtime_error("Unexpected NanoDet output layout");
        std::sort(candidates.begin(), candidates.end(), [](const auto& a,const auto& b) { return a.confidence>b.confidence; });
        std::vector<Detection> people;
        for (const auto& detection : candidates) {
            const bool duplicate = std::any_of(people.begin(), people.end(), [&](const auto& person) {
                const auto intersection = area(detection.box.intersected(person.box));
                const auto smaller = std::min(area(detection.box),area(person.box));
                return intersection/(area(detection.box)+area(person.box)-intersection)>0.42 ||
                       intersection/smaller>0.70;
            });
            if (!duplicate) {
                auto person = detection;
                person.clothing = clothingColors(image, person.box);
                people.push_back(std::move(person));
            }
            if (people.size()==MaxPeople) break;
        }
        return people;
    }
private:
    static ClothingColors clothingColors(const QImage& image, QRectF box) {
        ClothingColors colors{};
        constexpr int samples = 12;
        // Sample the middle of the torso. Hands, faces and the outer edges of
        // a box contribute little useful information during an occlusion.
        for (int y=0; y<samples; ++y) {
            const int row = std::clamp(int(image.height() * (box.y() + box.height() * (0.24 + 0.34*y/samples))),
                                       0, image.height()-1);
            const auto* pixels = reinterpret_cast<const QRgb*>(image.constScanLine(row));
            for (int x=0; x<samples; ++x) {
                const int col = std::clamp(int(image.width() * (box.x() + box.width() * (0.28 + 0.44*x/samples))),
                                           0, image.width()-1);
                const auto pixel = pixels[col];
                // Distribute the sample between neighboring bins so a change
                // in exposure or LED color does not abruptly change the match.
                const float r = qRed(pixel)*3.f/255, g = qGreen(pixel)*3.f/255, b = qBlue(pixel)*3.f/255;
                const int red = std::min(int(r),2), green = std::min(int(g),2), blue = std::min(int(b),2);
                for (int dr=0; dr<=1; ++dr) for (int dg=0; dg<=1; ++dg) for (int db=0; db<=1; ++db) {
                    const float weightR = dr ? r-red : 1-(r-red);
                    const float weightG = dg ? g-green : 1-(g-green);
                    const float weightB = db ? b-blue : 1-(b-blue);
                    colors[(red+dr)*16 + (green+dg)*4 + blue+db] += weightR*weightG*weightB/(samples*samples);
                }
            }
        }
        return colors;
    }
    static Ort::SessionOptions options() {
        Ort::SessionOptions value;
        value.SetIntraOpNumThreads(2);
        value.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
        return value;
    }
    static double offset(const float* values) {
        const float maximum = *std::max_element(values,values+8);
        double sum = 0, weighted = 0;
        for (int i=0; i<8; ++i) {
            const double weight = std::exp(values[i]-maximum);
            sum += weight;
            weighted += weight*i;
        }
        return weighted/sum;
    }
    Ort::Env env{ORT_LOGGING_LEVEL_ERROR,"Cam Subject Tracker"};
    Ort::Session session;
    std::string inputName;
    std::vector<std::string> outputNames;
    std::vector<float> tensor = std::vector<float>(3*Plane);
};
}

struct PeopleFinder::Models {
    NanoDet detector;
    Crowd crowd;
    std::unique_ptr<Recognizer> recognizer;
    explicit Models(const QString& folder) : detector(folder+"/person.onnx") {
        try { recognizer = std::make_unique<Recognizer>(folder+"/subject.onnx"); }
        catch (const std::exception& e) { qWarning("Recognition unavailable: %s", e.what()); }
    }
};
PeopleFinder::PeopleFinder(const QString& modelFolder) : models_(std::make_unique<Models>(modelFolder)) {}
PeopleFinder::~PeopleFinder() = default;
TrackingResult PeopleFinder::find(const QImage& source, const Attention& attention, TrackingClock::time_point time) {
    // Two looks and one detection fit inside the 125 ms between samples.
    constexpr int LooksPerFrame = 2;
    const auto small = source.scaled(Side,Side,Qt::KeepAspectRatio,Qt::FastTransformation).convertToFormat(QImage::Format_RGB32);
    TrackingResult result{time,models_->detector.detect(small),{},models_->recognizer!=nullptr};
    models_->crowd.update(result.people,time);
    if (models_->recognizer) {
        for (const int i : models_->crowd.wanted(result.people,attention,time,LooksPerFrame))
            models_->crowd.learn(result.people[i],models_->recognizer->describe(source,result.people[i].box),time);
    }
    return result;
}

struct PersonDetector::Worker {
    std::mutex mutex;
    std::condition_variable_any ready;
    QImage next;
    Attention attention;
    std::optional<TrackingResult> result;
    std::jthread thread;

    explicit Worker(const QString& modelFolder) : thread([this,modelFolder](std::stop_token stop) {
        try {
            PeopleFinder finder(modelFolder);
            while (!stop.stop_requested()) {
                QImage image;
                Attention wanted;
                {
                    std::unique_lock lock(mutex);
                    if (!ready.wait(lock,stop,[this] { return !next.isNull(); })) break;
                    image = std::exchange(next,QImage{});
                    wanted = attention;
                }
                auto found = finder.find(image,wanted,TrackingClock::now());
                std::lock_guard lock(mutex);
                result = std::move(found);
            }
        } catch (const std::exception& e) {
            std::lock_guard lock(mutex);
            result = TrackingResult{TrackingClock::now(),{},QString::fromUtf8(e.what())};
        }
    }) {}
};
PersonDetector::PersonDetector(const QString& modelFolder) : worker(std::make_unique<Worker>(modelFolder)) {}
PersonDetector::~PersonDetector() = default;
void PersonDetector::submit(const QImage& source, const Attention& attention) {
    // The capture loop reuses its buffer, and looks need the full resolution.
    auto image = source.copy();
    {
        std::lock_guard lock(worker->mutex);
        worker->next = std::move(image);
        worker->attention = attention;
    }
    worker->ready.notify_one();
}
std::optional<TrackingResult> PersonDetector::take() {
    std::lock_guard lock(worker->mutex);
    return std::exchange(worker->result,std::nullopt);
}
}
