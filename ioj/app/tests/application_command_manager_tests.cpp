#include "app/application_error.h"
#include "app/application_errors.h"
#include <ioj/strings.h>

#include <gtest/gtest.h>

namespace ioj::tests {

TEST(ApplicationErrors, FatalChecksPreserveDiagnosticHistory) {
    Strings strings;
    ApplicationErrors errors{strings};
    testing::internal::CaptureStderr();
    EXPECT_FALSE(errors.has_fatal());

    auto const warning{errors.warn(ApplicationErrorKind::LoadLevel, "Missing level")};
    EXPECT_FALSE(errors.has_fatal());
    EXPECT_FALSE(errors.has_fatal());

    auto const fatal{errors.fatal(ApplicationErrorKind::LoadLevel, "Missing level")};
    EXPECT_NE(warning, fatal);
    EXPECT_TRUE(errors.has_fatal());
    EXPECT_TRUE(errors.has_fatal());

    errors.warn(ApplicationErrorKind::SaveSettings, "Busy");
    errors.warn(ApplicationErrorKind::SaveSettings, "Settings not saved");
    EXPECT_TRUE(errors.has_fatal());
}

}
