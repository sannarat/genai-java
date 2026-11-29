# OpenVINO GenAI Java / JNI Bindings

Zero-dependency Java/JNI bridge (`org.intel.openvino.genai`) for running OpenVINO GenAI pipelines on JVM backends and Android (`arm64-v8a`, API 30+).

## Repository Layout

- `cpp/` — Native C++17 JNI bridge (`libopenvino_genai_jni.so`)
- `java/` — Pure Java API (`org.intel.openvino.genai`, zero external dependencies) and JUnit 5 tests
- `samples/` — Standalone Java and Kotlin CLI usage examples
- `scripts/` — Helper scripts for running JUnit 5 tests on Android via `d8` and `app_process`

## Build

### Android (`arm64-v8a`, API 30+)

```bash
cmake -S . -B build-android \
  -DCMAKE_TOOLCHAIN_FILE=/home/sannarat/openvino-android/android-ndk/build/cmake/android.toolchain.cmake \
  -DANDROID_ABI=arm64-v8a \
  -DANDROID_PLATFORM=android-30 \
  -DCMAKE_BUILD_TYPE=Release
cmake --build build-android --parallel
```
