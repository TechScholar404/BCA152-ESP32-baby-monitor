# ESP RainMaker Functional Verification

## Objective
Verify real-time baby cry detection and cloud event reporting.

## Test Environment
- ESP32 Dev Module
- INMP441 microphone
- Edge Impulse classification model
- ESP RainMaker mobile application

## Verification Results

| Test | Result |
|------|--------|
| Wi-Fi connection | PASS |
| MQTT connection | PASS |
| RainMaker device discovery | PASS |
| Baby crying detection | PASS |
| Crying status OFF to ON | PASS |
| Crying status ON to OFF | PASS |
| Mobile push notification | PASS |

## Outcome
The baby monitor detects crying and reports the event
to ESP RainMaker. The mobile application displays the
crying status and receives a notification.
