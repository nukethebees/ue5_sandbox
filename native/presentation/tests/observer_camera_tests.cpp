#include <ioj/presentation/observer_camera.h>

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <limits>

TEST(NativeObserverCamera, AggregatesTargetsAndLooksBackAtTheirFocus) {
    std::array<ioj::Vector3f, 2> const targets{{{10., 20., 30.}, {30., 40., 50.}}};
    auto const camera{
        ioj::presentation::make_observer_camera_transform(targets, {0., -2., 0.}, 100.)};
    ASSERT_TRUE(camera);
    EXPECT_EQ(camera->focus, (ioj::Vector3f{20., 30., 40.}));
    EXPECT_EQ(camera->transform.location, (ioj::Vector3f{20., -70., 40.}));
    EXPECT_TRUE(ioj::almost_equal(camera->transform.forward(), ioj::Vector3f{0., 1., 0.}, 1.e-6f));

    ioj::presentation::ObserverCamera observer{.transform = camera->transform};
    observer.advance({.right = 1.f, .forward = 1.f, .up = 1.f, .speed = 100.f}, 0.5);
    EXPECT_FLOAT_EQ(observer.speed, 100.f);
    EXPECT_NEAR(observer.transform.location.x(), 20.0 - 50.0 / std::sqrt(2.0), 1.e-5);
    EXPECT_NEAR(observer.transform.location.y(), -70.0 + 50.0 / std::sqrt(2.0), 1.e-5);
    EXPECT_FLOAT_EQ(observer.transform.location.z(), 90.f);
    observer.advance({.pitch = 100.f, .speed = 100.f}, 0.0);
    EXPECT_NEAR(observer.transform.rotator().pitch, 89.0, 1.e-3);
}

TEST(NativeObserverCamera, RejectsMissingOrDegenerateInputs) {
    std::array<ioj::Vector3f, 1> targets{{{1., 2., 3.}}};
    auto const make = [&](ioj::Vector3f direction, double distance) {
        return ioj::presentation::make_observer_camera_transform(targets, direction, distance);
    };
    EXPECT_FALSE(ioj::presentation::make_observer_camera_transform({}, {1., 0., 0.}, 1.));
    EXPECT_FALSE(make({}, 1.));
    EXPECT_FALSE(make({1., 0., 0.}, 0.));
    EXPECT_FALSE(make({1., 0., 0.}, -1.));
    EXPECT_FALSE(make({1., 0., 0.}, std::numeric_limits<double>::infinity()));
    EXPECT_FALSE(make({std::numeric_limits<double>::quiet_NaN(), 0., 0.}, 1.));
    targets[0].z() = std::numeric_limits<double>::quiet_NaN();
    EXPECT_FALSE(make({1., 0., 0.}, 1.));
}
