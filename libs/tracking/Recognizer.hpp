#pragma once
#include "Tracking.hpp"

namespace cst {
// Describes a person's overall appearance with the recognition model. Not thread safe.
class Recognizer {
public:
    // Throws std::exception when the model cannot be loaded.
    explicit Recognizer(const QString& modelPath);
    ~Recognizer();
    // box is normalized to source. Returns null when the crop is too small to describe.
    LookPtr describe(const QImage& source, const QRectF& box);
private:
    struct Model;
    std::unique_ptr<Model> model_;
};
}
