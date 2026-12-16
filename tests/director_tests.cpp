#include "Director.hpp"
#include <QJsonDocument>
#include <gtest/gtest.h>

namespace {
cst::LookPtr basis(int axis) {
    auto look = std::make_shared<cst::Look>();
    (*look)[axis] = 1;
    return look;
}
TEST(Director, LockViewsSurviveTheTripBetweenProcesses) {
    const auto line = QJsonDocument(cst::encodeViews({basis(0),basis(767)})).toJson(QJsonDocument::Compact);
    EXPECT_FALSE(line.contains('\n'));
    const auto views = cst::decodeViews(QJsonDocument::fromJson(line).array());
    ASSERT_EQ(views.size(),2u);
    EXPECT_EQ(*views[0],*basis(0));
    EXPECT_EQ(*views[1],*basis(767));
}
TEST(Director, DamagedLockViewsAreRejected) {
    EXPECT_TRUE(cst::decodeViews({"not a look"}).empty());
    EXPECT_TRUE(cst::decodeViews({QString(4096,'A')}).empty());
    auto tooLong = std::make_shared<cst::Look>();
    tooLong->fill(1);
    EXPECT_TRUE(cst::decodeViews(cst::encodeViews({basis(0),tooLong})).empty());
}
}
