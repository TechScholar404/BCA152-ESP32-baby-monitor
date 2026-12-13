#pragma once

// Called by ActionTask only when a confirmed crying state changes.
using CryEventCallback = void (*)(bool crying);

// Register the callback before starting the audio tasks.
void startAudio(CryEventCallback callback = nullptr);
