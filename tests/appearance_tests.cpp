#include "Appearance.hpp"
#include <QTemporaryDir>
#include <gtest/gtest.h>

TEST(Appearance, SavesThemesForTheNextSession) {
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const auto file = directory.filePath("appearance.ini");
    {
        Appearance appearance(file);
        EXPECT_EQ(appearance.theme(), QString("slate"));
        appearance.setTheme("warm");
    }
    EXPECT_EQ(Appearance(file).theme(), QString("warm"));
    {
        Appearance appearance(file);
        appearance.setTheme("midnight");
    }
    EXPECT_EQ(Appearance(file).theme(), QString("midnight"));
}

TEST(Appearance, PreviewOverridesDoNotChangeTheSavedTheme) {
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const auto file = directory.filePath("appearance.ini");
    Appearance(file).setTheme("light");
    {
        Appearance preview(file, "warm");
        EXPECT_EQ(preview.theme(), QString("warm"));
        preview.setTheme("invalid");
        EXPECT_EQ(preview.theme(), QString("slate"));
    }
    EXPECT_EQ(Appearance(file).theme(), QString("light"));
}
