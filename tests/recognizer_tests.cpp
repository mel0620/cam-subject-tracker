#include "Recognizer.hpp"
#include <QPainter>
#include <gtest/gtest.h>
#include <Windows.h>

namespace {
// The models are copied next to the test program, which may be started from any folder.
QString modelPath(const QString& name = "subject.onnx") {
    wchar_t path[32768];
    const auto program=QString::fromWCharArray(path,int(GetModuleFileNameW(nullptr,path,DWORD(std::size(path)))));
    return program.left(program.lastIndexOf('\\')+1)+name;
}
struct Outfit { QColor hair, skin, top, bottom, shoes; bool skirt; };
const Outfit Casual{{35,25,20},{205,160,130},{200,40,45},{35,50,110},{235,235,235},false};
const Outfit Formal{{215,180,95},{240,205,180},{240,225,120},{25,120,70},{60,30,20},true};
QImage figure(const Outfit& outfit) {
    QImage image(160,320,QImage::Format_RGB32);
    image.fill(QColor(120,122,126));
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    const auto part=[&](const QColor& color, const QRectF& area, double radius) {
        p.setBrush(color);
        p.drawRoundedRect(area,radius,radius);
    };
    part(outfit.hair,{60,14,40,outfit.skirt ? 74.0 : 34.0},18);
    part(outfit.skin,{64,24,32,38},15);
    part(outfit.skin,{72,56,16,16},4);
    part(outfit.top,{30,74,18,90},8);
    part(outfit.top,{112,74,18,90},8);
    part(outfit.skin,{31,158,16,16},7);
    part(outfit.skin,{113,158,16,16},7);
    part(outfit.top,{46,68,68,100},10);
    if (outfit.skirt) {
        part(outfit.skin,{58,230,14,66},5);
        part(outfit.skin,{88,230,14,66},5);
        p.setBrush(outfit.bottom);
        p.drawPolygon(QPolygonF{QPointF(50,160),QPointF(110,160),QPointF(126,248),QPointF(34,248)});
    } else {
        part(outfit.bottom,{48,160,30,136},6);
        part(outfit.bottom,{82,160,30,136},6);
    }
    part(outfit.shoes,{46,292,32,14},6);
    part(outfit.shoes,{82,292,32,14},6);
    return image;
}
QImage darkened(const QImage& source) {
    auto image=source.copy();
    QPainter(&image).fillRect(image.rect(),QColor(0,0,0,90));
    return image;
}
const QRectF Whole(0,0,1,1);

class Recognizer : public testing::Test {
protected:
    // Loading takes far longer than describing, so all tests share one model.
    static void SetUpTestSuite() { recognizer=std::make_unique<cst::Recognizer>(modelPath()); }
    static void TearDownTestSuite() { recognizer.reset(); }
    static inline std::unique_ptr<cst::Recognizer> recognizer;
};
TEST_F(Recognizer, ALookHasUnitLengthAndRepeatsForTheSamePicture) {
    const auto image=figure(Casual);
    const auto first=recognizer->describe(image,Whole), second=recognizer->describe(image,Whole);
    ASSERT_TRUE(first && second);
    EXPECT_NEAR(cst::similarity(*first,*first),1,1e-5);
    EXPECT_NEAR(cst::similarity(*first,*second),1,1e-5);
}
TEST_F(Recognizer, DimmerLightAndDistanceMatterLessThanADifferentPerson) {
    const auto image=figure(Casual);
    const auto look=recognizer->describe(image,Whole);
    const auto again=recognizer->describe(darkened(image).scaled(96,192,Qt::IgnoreAspectRatio,Qt::SmoothTransformation),Whole);
    const auto other=recognizer->describe(figure(Formal),Whole);
    ASSERT_TRUE(look && again && other);
    EXPECT_GT(cst::similarity(*look,*again),cst::similarity(*look,*other)+0.1);
}
TEST_F(Recognizer, OnlyTheBoxIsDescribed) {
    const auto person=figure(Casual);
    QImage stage(1280,720,QImage::Format_RGB32);
    stage.fill(Qt::darkBlue);
    QPainter p(&stage);
    p.drawImage(640,200,person);
    p.drawImage(200,200,figure(Formal));
    p.end();
    const auto alone=recognizer->describe(person,Whole);
    const auto onStage=recognizer->describe(stage,{640/1280.0,200/720.0,160/1280.0,320/720.0});
    ASSERT_TRUE(alone && onStage);
    EXPECT_NEAR(cst::similarity(*alone,*onStage),1,1e-3);
}
TEST_F(Recognizer, EveryPictureFormatGivesTheSameLook) {
    const auto image=figure(Casual);
    const auto look=recognizer->describe(image,Whole);
    ASSERT_TRUE(look);
    for (const auto format : {QImage::Format_RGB888,QImage::Format_BGR888,QImage::Format_RGBA8888,
                              QImage::Format_ARGB32_Premultiplied,QImage::Format_RGBX64}) {
        const auto converted=recognizer->describe(image.convertToFormat(format),Whole);
        ASSERT_TRUE(converted) << format;
        EXPECT_GT(cst::similarity(*look,*converted),0.999) << format;
    }
}
TEST_F(Recognizer, ABoxPastTheEdgeUsesOnlyTheVisiblePart) {
    const auto image=figure(Casual);
    const auto visible=recognizer->describe(image,{0,0,0.75,1});
    const auto clamped=recognizer->describe(image,{-0.5,-0.25,1.25,1.5});
    ASSERT_TRUE(visible && clamped);
    EXPECT_NEAR(cst::similarity(*visible,*clamped),1,1e-5);
}
TEST_F(Recognizer, TooSmallOrOutOfFrameBoxesHaveNoLook) {
    const auto image=figure(Casual);
    EXPECT_TRUE(recognizer->describe(image,{0.25,0.25,0.5,0.5}));
    EXPECT_FALSE(recognizer->describe(image,{0.5,0.25,10/160.0,0.5}));
    EXPECT_FALSE(recognizer->describe(image,{0.25,0.5,0.5,20/320.0}));
    EXPECT_FALSE(recognizer->describe(image,{0.97,0.25,0.5,0.5}));
    EXPECT_FALSE(recognizer->describe(image,{1.2,0.1,0.5,0.5}));
    EXPECT_FALSE(recognizer->describe(image,{-0.8,0.1,0.5,0.5}));
    EXPECT_FALSE(recognizer->describe(image,{}));
    EXPECT_FALSE(recognizer->describe({},Whole));
}
TEST(RecognizerModel, AMissingOrDifferentModelIsReported) {
    EXPECT_THROW(cst::Recognizer{modelPath("missing.onnx")},std::exception);
    EXPECT_THROW(cst::Recognizer{modelPath("person.onnx")},std::runtime_error);
}
}
