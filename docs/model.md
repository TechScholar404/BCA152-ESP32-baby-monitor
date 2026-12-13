# Edge Impulse Model Verification

## Model Information

- Project: Baby-cry-detector Mandy Madongyi
- Project ID: 1191186
- Target: Espressif ESP-EYE
- Deployment: C++ library
- Inference engine: EON Compiler
- Optimization: Quantized (int8)

## Model Performance Estimates

| Metric | Result |
|---|---|
| Accuracy | 93.01% |
| Latency | 279 ms |
| RAM | 30.7 KB |
| Classifier flash | 62.2 KB |

## Verification Results

- [x] Project successfully cloned
- [x] Target device configured
- [x] C++ library selected
- [x] EON Compiler selected
- [x] Quantized int8 selected
- [x] Model deployment build successful
- [ ] SDK downloaded and extracted
- [ ] SDK integrated into PlatformIO
- [ ] Physical ESP32 inference verified

## Hardware Adaptation

The original Baby Monitor project uses ESP32-S3 Box Lite.
This implementation uses ESP32 DevKit V1 and INMP441.

The reported performance values are Edge Impulse estimates.
Physical ESP32 testing is required.
