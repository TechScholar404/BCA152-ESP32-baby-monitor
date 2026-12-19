# Runtime Memory Management

## Objective

Verify memory monitoring and resource management
of the ESP32 Baby Monitor.

## Recorded Results

| System Stage | Free Heap | Largest Free Block | Minimum Free Heap |
|---|---:|---:|---:|
| System startup | 176656 bytes | 110592 bytes | 176656 bytes |
| Network initialized | 136700 bytes | 110592 bytes | 136700 bytes |

## Memory Management Strategy

- Quantized Edge Impulse model.
- Configured application flash partitions.
- Available heap checks before audio uploading.
- On-demand allocation of the uploader task.
- Free heap and minimum free heap monitoring.

## Verification Status

| Test | Result |
|---|---|
| Startup heap monitoring | PASS |
| Network initialization monitoring | PASS |
| Largest free block reporting | PASS |
| Minimum free heap reporting | PASS |
| Five-second periodic monitoring | Pending |
| Long-duration memory stability | Pending |

## Observation

Available heap decreased by 39956 bytes during
system and network initialization.

Repeated Wi-Fi reconnection attempts prevented
complete runtime verification during the recorded test.

## Conclusion

Startup memory diagnostics are functional.
Further testing is required to verify periodic
monitoring and long-duration memory stability.
