# ESP32 IoT Baby-Cry Monitoring System

**Laboratory Activity No. 6 â€” BCA152 Microcontrollers**

**Developer:** Kate Alexia Pansoy

## Project Overview

The ESP32 Baby Monitor is an IoT-based audio monitoring system that detects baby crying using an INMP441 digital microphone and an Edge Impulse machine learning model.

The system performs audio classification directly on the ESP32 and reports crying events through ESP RainMaker. FreeRTOS supports concurrent audio acquisition, processing, and classification.

## Features

- Real-time audio acquisition using an I2S microphone.
- On-device baby crying and noise classification.
- FreeRTOS multitasking.
- Cry confirmation using consecutive predictions.
- ESP RainMaker remote monitoring.
- Baby crying mobile notifications.
- Alexa-compatible sensor integration.
- Unit testing and static code analysis.

### Edge Impulse Data Acquisition

The ESP32 supports microphone recording and HTTPS
uploading to Edge Impulse for dataset collection.

| Configuration | Value |
|---|---|
| Recording duration | 3 seconds |
| Maximum clips setting | 20 |
| Supported labels | crying, noise |
| Upload protocol | HTTPS |
| Queue capacity | 16 chunks |
| Samples per chunk | 128 |
| Upload task allocation | On demand |

### Physical Button Control

| Button Action | Function |
|---|---|
| Short BOOT press | Start or stop recording |
| Hold BOOT for 5 seconds | Reset Wi-Fi provisioning |

The built-in BOOT button uses GPIO0.

The uploader checks available memory, Wi-Fi connectivity,
system time and recording completeness before uploading.

Recording and uploading require final functional
verification.

## Learning Objectives

- Implement an embedded audio acquisition system.
- Integrate a trained machine learning model into ESP32.
- Apply FreeRTOS task management and inter-task communication.
- Implement reliable cry-state transitions.
- Integrate ESP RainMaker cloud services.
- Evaluate software quality through testing and static analysis.
- Practice incremental development using Git and GitHub.

## System Architecture

The system follows this processing pipeline:

```mermaid
flowchart TD
    A[Environmental Sound] --> B[INMP441 Microphone]
    B --> C[I2S Audio Acquisition]
    C --> D[FreeRTOS Audio Processing]
    D --> E[Edge Impulse Classification]
    E --> F[Cry Confirmation Logic]
    F --> G[ESP RainMaker]
    G --> H[Mobile Notification]
    G -.-> I[Alexa Integration]
```

*Figure 1. Baby Monitor system architecture, including the attempted Alexa integration.*

### Audio and ML Model

The Edge Impulse model classifies audio into two categories:

- Baby crying
- Background noise

The model uses spectrogram-based audio processing and neural network classification.

Previously recorded model performance:

| Metric | Result |
|---|---:|
| Validation accuracy | 96.2% |
| Testing accuracy | 93.50% |
| Baby crying test recall | 90.7% |
| Noise test recall | 94.3% |
| Required accuracy | 90% |

The trained model was exported as a C++ library and integrated into the ESP32 firmware.

## FreeRTOS Architecture

FreeRTOS manages the concurrent execution of audio acquisition, audio processing, and machine learning inference.

The application separates these responsibilities to support continuous audio monitoring and efficient task execution.

## Hardware / Simulated Components

| Component | Purpose |
|---|---|
| ESP32-WROOM DevKit | Main microcontroller |
| INMP441 | Digital I2S microphone |
| Breadboard | Hardware prototyping |
| Jumper wires | Electrical connections |
| USB data cable | Power and firmware upload |
| Smartphone | RainMaker monitoring |
| Computer | Development and model training |

The project uses physical hardware for functional verification.

## Pin Configuration

The INMP441 microphone uses the following connections:

| INMP441 Pin | ESP32 Connection |
|---|---|
| VDD | 3.3V |
| GND | GND |
| SCK | GPIO26 |
| WS | GPIO25 |
| SD | GPIO33 |
| L/R | GND (left channel) |

The exact GPIO assignments and channel selection must match the application source configuration and physical wiring.

## Task Design

| Task | Priority | Responsibility |
|---|---:|---|
| FeedTask | 5 | Acquire microphone audio |
| DetectTask | 4 | Process and prepare audio data |
| ActionTask | 3 | Perform inference and handle classification results |
| WifiReset | 2 | Handle BOOT button and Wi-Fi reset |

Tasks cooperate to maintain continuous audio acquisition and classification.

## Inter-Task Communication

Audio buffers and inter-task signaling support communication between the audio acquisition, processing, and inference stages.

```mermaid
flowchart LR
    A[FeedTask] --> B[Audio Buffer]
    B --> C[DetectTask]
    C --> D[Prepared Audio]
    D --> E[ActionTask]
    E --> F[Cry State]
    F --> G[RainMaker Reporting]
```

*Figure 2. Conceptual FreeRTOS task-communication architecture.*

## State Machine

The cry confirmation logic uses three states:

- Uncertain
- No Crying
- Crying

```mermaid
stateDiagram-v2
    [*] --> Uncertain
    Uncertain --> Crying: Confirmed crying
    Uncertain --> NoCrying: Confirmed noise
    NoCrying --> Crying: Three qualifying cry predictions
    Crying --> NoCrying: Three qualifying noise predictions
```

*Figure 3. Cry detection state transitions.*

| Parameter | Value |
|---|---:|
| Crying confidence threshold | 85% |
| Noise confidence threshold | 85% |
| Required crying predictions | 3 |
| Required noise predictions | 3 |
| Configured RainMaker alert hold | 30 seconds |

Consecutive qualifying predictions reduce the likelihood of false state transitions.

## Repository Structure

```text
BCA152-ESP32-baby-monitor/
â”œâ”€â”€ components/
â”‚   â””â”€â”€ ei_model/
â”œâ”€â”€ docs/
â”œâ”€â”€ include/
â”‚   â””â”€â”€ CryConfirmation.hpp
â”œâ”€â”€ src/
â”‚   â”œâ”€â”€ main.cpp
â”‚   â”œâ”€â”€ AppAudio.cpp
â”‚   â”œâ”€â”€ AppDriver.cpp
â”‚   â”œâ”€â”€ AppModel.cpp
â”‚   â”œâ”€â”€ AppRmaker.cpp
â”‚   â””â”€â”€ AppUploader.cpp
â”œâ”€â”€ test/
â”‚   â””â”€â”€ test_cry_detection/
â”‚       â””â”€â”€ test_main.cpp
â”œâ”€â”€ partitions.csv
â”œâ”€â”€ platformio.ini
â”œâ”€â”€ .gitignore
â””â”€â”€ README.md
```

## Getting Started

### Software Requirements

- Visual Studio Code
- PlatformIO
- ESP-IDF
- Git
- Edge Impulse Studio
- ESP RainMaker application
- Amazon Alexa application for integration testing

### Clone the Repository

```bash
git clone --recurse-submodules https://github.com/TechScholar404/BCA152-ESP32-baby-monitor.git
cd BCA152-ESP32-baby-monitor
```

Connect the ESP32 to the computer using a USB data cable and verify the microphone wiring before uploading.

## Building the Project

### Build Firmware

```bash
pio run -e esp32dev
```

### Upload Firmware

```bash
pio run -e esp32dev -t upload
```

### Open Serial Monitor

```bash
pio device monitor -b 115200
```

### Previously Recorded Build Results

| Resource | Usage |
|---|---:|
| RAM | 28.6% |
| Flash | 48.5% |
| RAM used | 93,856 bytes |
| Flash used | 1,525,683 bytes |

## Running the Wokwi Simulation

The Baby Monitor is implemented and tested using physical ESP32 hardware.

A complete Wokwi simulation has not been verified. Physical testing is used to evaluate microphone acquisition, real-world audio classification, and RainMaker connectivity.

## Unit Testing

Unit testing verifies the cry confirmation logic independently of the complete audio processing system.

Test file:

```text
test/test_cry_detection/test_main.cpp
```

Run the tests:

```bash
pio test -e esp32dev
```

Previously recorded results:

| Result | Count |
|---|---:|
| Total tests | 8 |
| Passed | 8 |
| Failed | 0 |
| Pass rate | 100% |

Restore the normal application firmware after hardware unit testing.

The final unit testing verification achieved 8/8 passed in two consecutive executions.

See [Unit Testing Verification](docs/unit-testing.md).

## Static Code Analysis

Cppcheck is used to identify potential software defects, unused functions, and coding issues.

```bash
pio check -e esp32dev --skip-packages
```

Previously recorded findings:

| Severity | Application Code | Third-Party SDK |
|---|---:|---:|
| High | 0 | 5 |
| Medium | 0 | 3 |
| Low | 13 | 527 |

Third-party Edge Impulse SDK findings are distinguished from application source findings. Static analysis does not guarantee the absence of software defects.

## Functional Verification

| Test | Result |
|---|---|
| ESP32 startup | PASS |
| I2S microphone acquisition | PASS |
| Edge Impulse model deployment | PASS |
| Baby crying detection | PASS |
| Normal noise classification | PASS |
| Wi-Fi connection | PASS |
| RainMaker integration | PASS |
| RainMaker crying notification | PASS |
| Automatic RainMaker OFF recovery | Pending verification |
| Wi-Fi interruption and recovery | Pending verification |
| Periodic memory monitoring | Pending verification |
| Alexa automatic announcement | Limitation documented |

These results reflect previously observed behavior. Pending tests must be completed before claiming full functional verification.

### RainMaker Provisioning and Reporting

The Baby Monitor uses the following RainMaker configuration:

| Property | Value |
|---|---|
| Node | Baby node |
| Device | Cry sensor |
| Parameter | Baby crying |
| Parameter data type | Boolean |

The application reports confirmed crying events to RainMaker and generates mobile notifications.

### Alexa Integration / Limitations

The RainMaker skill was linked to Amazon Alexa, and an Alexa-compatible motion sensor was implemented.

An Alexa routine was configured to announce baby crying events. However, automatic routine triggering and voice announcements were not successfully demonstrated.

The attempted integration and its limitations address the documentation requirement of FR-10.

See [Functional Verification Results](docs/functional-verification.md).

### Controlled Fault Experiments

The system includes error-handling mechanisms
for audio acquisition, network interruptions,
memory availability and audio uploading.

Complete fault tolerance verification remains
pending.

See [Controlled Fault Experiments](docs/fault-experiments.md).

### Requirements Traceability

The Requirements Traceability Matrix maps
functional requirements to source code,
verification results and known limitations.

See [Requirements Traceability Matrix](docs/requirements-traceability.md).

### Hardware and Verification Evidence

#### Physical Hardware Setup

![Hardware Setup](docs/images/hardware-setup.jpg)

*ESP32 Baby Monitor with INMP441 microphone.*

#### Edge Impulse Model Validation

![Model Validation](docs/images/model-validation.png)

*Model validation accuracy: 96.2%.*

#### Edge Impulse Model Testing

![Model Testing](docs/images/model-testing.png)

*Model testing accuracy: 93.50%.*

#### Firmware Build

![Firmware Build](docs/images/build-success.png)

*Successful firmware build with 28.6% RAM and 48.5% flash utilization.*

#### Unit Testing

![Unit Testing](docs/images/unit-testing.png)

*All eight implemented unit tests passed.*

#### Static Code Analysis

![Static Analysis](docs/images/static-analysis.png)

*Cppcheck analysis completed with no high or medium severity findings in the application source.*

## Video Demonstration

### Baby Crying Detection

The video demonstrates the ESP32 Baby Monitor detecting baby crying using an I2S microphone and a trained Edge Impulse model.

A recorded baby crying sound is played as the audio input. When crying is recognized, the serial monitor displays "CRYING DETECTED".


https://github.com/user-attachments/assets/1c05568b-3159-419c-b79e-58b51c97ee38


## Engineering Decisions

### Machine Learning

On-device classification was selected to allow audio processing directly on the ESP32 without requiring cloud-based audio inference.

### Cry Confirmation

An 85% confidence threshold and three consecutive qualifying predictions were selected to reduce false detections.

### Memory Management

The application monitors available heap, the largest
free memory block, and minimum free heap.

| System Stage | Free Heap |
|---|---:|
| System startup | 176656 bytes |
| Network initialized | 136700 bytes |

Startup memory diagnostics passed verification.
Periodic monitoring and long-duration memory
stability remain pending.

See [Memory Verification](docs/memory-verification.md).

### Cloud Communication

ESP RainMaker provides remote monitoring and mobile notifications. Local audio classification is separated from cloud reporting.

## Limitations

- Environmental sounds may cause false-positive or false-negative classifications.
- Cloud reporting requires network connectivity.
- Automatic Alexa voice announcements have not been successfully demonstrated.
- Runtime memory stability requires final verification.
- A complete Wokwi simulation has not been verified.
- The system is an educational prototype and is not a replacement for adult supervision.

## Future Improvements

- Improve the diversity of the audio training dataset.
- Reduce false detections caused by environmental noise.
- Improve notification reliability.
- Resolve Alexa routine compatibility.
- Complete long-duration memory and reliability testing.
- Improve audio buffering and processing efficiency.
- Add further unit tests and controlled fault experiments.

## References and Acknowledgments

- BCA152 Laboratory Activity No. 6 â€” ESP32 IoT Baby-Cry Monitoring System.
- Laboratory Activity No. 1 â€” Incremental Development and Documentation Guidelines.
- Espressif ESP-IDF Documentation: https://docs.espressif.com/
- ESP RainMaker: https://rainmaker.espressif.com/
- Edge Impulse: https://edgeimpulse.com/
- PlatformIO: https://docs.platformio.org/
- FreeRTOS: https://www.freertos.org/

Acknowledgment is given to Asst. Prof. Paul Rodolf P. Castor, M.Sc., for the laboratory instructions and technical guidance.







