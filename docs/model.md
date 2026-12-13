## On-Device Model Verification

- Board: ESP32 Dev Module
- Framework: ESP-IDF 6.1.0
- Sample frequency: 16000 Hz
- Input frame size: 16000 samples
- Model labels: crying, noise
- Test input: Synthetic silence
- Crying confidence: 0.17969
- Noise confidence: 0.82031
- DSP processing time: 94 ms
- Inference time: 55 ms
- Total DSP and inference time: 149 ms
- Result: PASSED

## SDK Compatibility Corrections

- Added ESP-IDF early component registration.
- Configured GCC missing-field-initializers compatibility.
- Initialized registration_external in:
  - tree_ensemble_classifier.cc
  - batch_matmul.cc
  - complex_abs.cc
- Initialized output_size to nullptr in select.cc.
- Added a null-pointer check before freeing output_size.

These local SDK corrections must be reapplied after
extracting a fresh copy of the original model export.