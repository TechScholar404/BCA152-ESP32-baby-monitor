# Laboratory 6 Requirements Traceability Matrix

## Objective

Establish traceability between the functional
requirements, source code implementation,
and verification results of the Baby Monitor.

## Functional Requirements

| ID | Requirement | Implementation | Verification Status |
|---|---|---|---|
| FR-01 | Audio acquisition | AppDriver.cpp | Previously passed |
| FR-02 | Mono PCM audio preprocessing | AppDriver.cpp | Implemented |
| FR-03 | Complete audio inference window | AppAudio.cpp | Implemented; fault testing pending |
| FR-04 | Edge Impulse audio classification | AppModel.cpp, AppAudio.cpp | Previously passed |
| FR-05 | Crying and noise state transitions | CryConfirmation.hpp | Unit tests passed |
| FR-06 | RainMaker Boolean cry-state reporting | AppRmaker.cpp | Previously passed |
| FR-07 | Crying notification and state recovery | AppAudio.cpp, AppRmaker.cpp | Partially verified |
| FR-08 | Startup and periodic heap monitoring | main.cpp | Partially verified |
| FR-09 | Audio, inference and network error handling | AppDriver.cpp, AppAudio.cpp, main.cpp | Partially verified |
| FR-10 | Alexa integration attempt and limitations | AppRmaker.cpp | Limitation documented |

## Supporting Features

| Feature | Implementation | Status |
|---|---|---|
| Audio recording | AppUploader.cpp | Implemented |
| Edge Impulse HTTPS upload | AppUploader.cpp | Verification pending |
| Physical BOOT button | main.cpp | Implemented |
| Wi-Fi provisioning reset | main.cpp | Verification pending |
| Cry confirmation unit testing | test/test_cry_detection/test_main.cpp | 8/8 PASS |

## Verification Documents

- unit-testing.md
- functional-verification.md
- memory-verification.md
- fault-experiments.md
- alexa-verification.md

## Conclusion

The functional requirements are mapped to
their corresponding implementation files.

Additional runtime and fault testing is required
before claiming complete requirements compliance.
