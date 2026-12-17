
#pragma once

constexpr float kCryThreshold = 0.85f;
constexpr float kNoiseThreshold = 0.85f;

constexpr unsigned kRequiredCryFrames = 3;
constexpr unsigned kRequiredNoiseFrames = 3;

enum class CryState {
    Uncertain,
    NoCrying,
    Crying
};

struct CryConfirmation {

    unsigned cryCount = 0;
    unsigned noiseCount = 0;

    CryState state = CryState::Uncertain;

    void reset() {
        cryCount = 0;
        noiseCount = 0;
        state = CryState::Uncertain;
    }

    CryState update(float crying, float noise) {

        const bool cry =
            crying >= kCryThreshold &&
            crying > noise;

        const bool quiet =
            noise >= kNoiseThreshold &&
            noise > crying;

        if (cry) {
            if (cryCount < kRequiredCryFrames) {
                ++cryCount;
            }
        } else {
            cryCount = 0;
        }

        if (quiet) {
            if (noiseCount < kRequiredNoiseFrames) {
                ++noiseCount;
            }
        } else {
            noiseCount = 0;
        }

        if (noiseCount >= kRequiredNoiseFrames) {
            state = CryState::NoCrying;
            cryCount = 0;
        } else if (cryCount >= kRequiredCryFrames) {
            state = CryState::Crying;
        }

        return state;
    }
};
