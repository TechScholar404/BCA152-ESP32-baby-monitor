# Controlled Fault Experiments

## Objective

Evaluate the reliability and error-handling
capabilities of the ESP32 Baby Monitor.

## Experiment Results

| ID | Experiment | Result |
|---|---|---|
| FE-01 | Wi-Fi interruption | Reconnection attempts observed |
| FE-02 | Wi-Fi recovery | Pending |
| FE-03 | Loud background noise | Previously observed false positives |
| FE-04 | Intermittent crying | Pending physical verification |
| FE-05 | Classifier failure | Pending |
| FE-06 | Audio processing delay | Pending |
| FE-07 | Reporting queue overflow | Pending |

## Existing Error-Handling Mechanisms

- I2S read error checking.
- Incomplete audio read detection.
- Consecutive prediction confirmation.
- Wi-Fi reconnection attempts.
- Available heap checking before uploading.
- Audio gap detection.
- HTTPS upload error handling.

## Engineering Observations

The application includes mechanisms intended
to handle audio, memory and network failures.

Previous testing identified false crying
detections caused by environmental sounds.

Wi-Fi reconnection attempts were observed,
but successful recovery requires verification.

## Conclusion

Error-handling mechanisms are implemented.
Additional controlled experiments are required
to establish complete system reliability.
