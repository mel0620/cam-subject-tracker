#include "Recognizer.hpp"

namespace cst {
struct Recognizer::Model {};
Recognizer::Recognizer(const QString&) {}
Recognizer::~Recognizer() = default;
LookPtr Recognizer::describe(const QImage&, const QRectF&) { return {}; }
}
