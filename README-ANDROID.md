# Plane Crash Survival — Android port

The Android build keeps the original C++ simulation and aircraft/cabin scene while replacing the Win32 desktop layer with SDL2 and OpenGL ES 1.1.

## Touch controls

- Left virtual joystick: walk in the cabin.
- Drag on the right half of the screen: look around.
- USE: pick up an oxygen mask or extinguisher, or open an exit.
- SPRAY: hold to discharge the extinguisher.
- BRACE: hold to brace for impact / crouch.
- JUMP: jump when grounded.
- RUN: sprint.
- CAM: toggle the exterior cinematic camera.
- PAUSE and RESET: pause or restart the scenario.

The game is locked to landscape and supports arm64-v8a and armeabi-v7a devices. It uses OpenGL ES 1.1 to retain the original fixed-function drawing style; devices that do not provide GLES 1.1 are not supported.

## Build

The GitHub Actions workflow builds an installable debug-signed APK. It checks out SDL2, generates the Android platform entry point from the original `PlaneCrashSurvival (1).zip`, runs Gradle, and uploads the APK as a workflow artifact.
