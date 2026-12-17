#include <unity.h>
#include "CryConfirmation.hpp"

void setUp(void) {}
void tearDown(void) {}

void test_cry_confirmation() {
    CryConfirmation detector;

    detector.update(0.95f, 0.05f);
    detector.update(0.95f, 0.05f);

    TEST_ASSERT_TRUE(detector.state == CryState::Uncertain);

    detector.update(0.95f, 0.05f);

    TEST_ASSERT_TRUE(detector.state == CryState::Crying);
}

void test_noise_confirmation() {
    CryConfirmation detector;

    for (int i = 0; i < 3; i++) {
        detector.update(0.05f, 0.95f);
    }

    TEST_ASSERT_TRUE(detector.state == CryState::NoCrying);
}

void test_uncertain_prediction() {
    CryConfirmation detector;

    for (int i = 0; i < 5; i++) {
        detector.update(0.55f, 0.45f);
    }

    TEST_ASSERT_TRUE(detector.state == CryState::Uncertain);
}

void test_cry_counter_reset() {
    CryConfirmation detector;

    detector.update(0.95f, 0.05f);
    detector.update(0.95f, 0.05f);
    detector.update(0.50f, 0.50f);

    TEST_ASSERT_EQUAL_UINT(0, detector.cryCount);

    detector.update(0.95f, 0.05f);

    TEST_ASSERT_EQUAL_UINT(1, detector.cryCount);
    TEST_ASSERT_TRUE(detector.state == CryState::Uncertain);
}

void test_cry_to_noise() {
    CryConfirmation detector;

    for (int i = 0; i < 3; i++) {
        detector.update(0.95f, 0.05f);
    }

    TEST_ASSERT_TRUE(detector.state == CryState::Crying);

    for (int i = 0; i < 3; i++) {
        detector.update(0.05f, 0.95f);
    }

    TEST_ASSERT_TRUE(detector.state == CryState::NoCrying);
}

void test_noise_to_cry() {
    CryConfirmation detector;

    for (int i = 0; i < 3; i++) {
        detector.update(0.05f, 0.95f);
    }

    TEST_ASSERT_TRUE(detector.state == CryState::NoCrying);

    for (int i = 0; i < 3; i++) {
        detector.update(0.95f, 0.05f);
    }

    TEST_ASSERT_TRUE(detector.state == CryState::Crying);
}

void test_reset_state() {
    CryConfirmation detector;

    for (int i = 0; i < 3; i++) {
        detector.update(0.95f, 0.05f);
    }

    detector.reset();

    TEST_ASSERT_EQUAL_UINT(0, detector.cryCount);
    TEST_ASSERT_EQUAL_UINT(0, detector.noiseCount);
    TEST_ASSERT_TRUE(detector.state == CryState::Uncertain);
}

void test_below_threshold() {
    CryConfirmation detector;

    for (int i = 0; i < 5; i++) {
        detector.update(0.84f, 0.16f);
    }

    TEST_ASSERT_TRUE(detector.state == CryState::Uncertain);
}

extern "C" void app_main(void) {
    UNITY_BEGIN();

    RUN_TEST(test_cry_confirmation);
    RUN_TEST(test_noise_confirmation);
    RUN_TEST(test_uncertain_prediction);
    RUN_TEST(test_cry_counter_reset);
    RUN_TEST(test_cry_to_noise);
    RUN_TEST(test_noise_to_cry);
    RUN_TEST(test_reset_state);
    RUN_TEST(test_below_threshold);

    UNITY_END();
}
