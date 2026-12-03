// Copyright (C) 2018-2026 Intel Corporation
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <jni.h>

#include <atomic>
#include <cstdint>
#include <exception>
#include <memory>
#include <new>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "openvino/core/except.hpp"

namespace ov::genai::jni {

inline std::string jstring_to_utf8(JNIEnv* env, jstring jstr) {
    if (jstr == nullptr) {
        return {};
    }
    const jsize len = env->GetStringLength(jstr);
    if (len <= 0) {
        return {};
    }
    const jchar* chars = env->GetStringChars(jstr, nullptr);
    if (chars == nullptr) {
        return {};
    }

    std::string utf8;
    utf8.reserve(static_cast<size_t>(len) * 3);

    for (jsize i = 0; i < len; ++i) {
        const uint32_t wc = chars[i];
        if (wc < 0x80) {
            utf8.push_back(static_cast<char>(wc));
        } else if (wc < 0x800) {
            utf8.push_back(static_cast<char>(0xC0 | (wc >> 6)));
            utf8.push_back(static_cast<char>(0x80 | (wc & 0x3F)));
        } else if (wc >= 0xD800 && wc <= 0xDBFF) {
            if (i + 1 < len) {
                const uint32_t low = chars[i + 1];
                if (low >= 0xDC00 && low <= 0xDFFF) {
                    const uint32_t cp = 0x10000 + (((wc - 0xD800) << 10) | (low - 0xDC00));
                    utf8.push_back(static_cast<char>(0xF0 | (cp >> 18)));
                    utf8.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
                    utf8.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
                    utf8.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
                    ++i;
                    continue;
                }
            }
            // Unpaired high surrogate -> U+FFFD
            utf8.append("\xEF\xBF\xBD", 3);
        } else if (wc >= 0xDC00 && wc <= 0xDFFF) {
            // Unpaired low surrogate -> U+FFFD
            utf8.append("\xEF\xBF\xBD", 3);
        } else {
            utf8.push_back(static_cast<char>(0xE0 | (wc >> 12)));
            utf8.push_back(static_cast<char>(0x80 | ((wc >> 6) & 0x3F)));
            utf8.push_back(static_cast<char>(0x80 | (wc & 0x3F)));
        }
    }

    env->ReleaseStringChars(jstr, chars);
    return utf8;
}

inline jstring utf8_to_jstring(JNIEnv* env, const std::string& utf8) {
    if (utf8.empty()) {
        return env->NewString(nullptr, 0);
    }

    std::vector<jchar> utf16;
    utf16.reserve(utf8.size());

    const auto* bytes = reinterpret_cast<const uint8_t*>(utf8.data());
    const size_t n = utf8.size();
    size_t i = 0;

    while (i < n) {
        const uint8_t b0 = bytes[i];
        if (b0 < 0x80) {
            utf16.push_back(static_cast<jchar>(b0));
            ++i;
        } else if ((b0 & 0xE0) == 0xC0 && i + 1 < n && (bytes[i + 1] & 0xC0) == 0x80) {
            const uint32_t cp = ((b0 & 0x1F) << 6) | (bytes[i + 1] & 0x3F);
            utf16.push_back(static_cast<jchar>(cp >= 0x80 ? cp : 0xFFFD));
            i += 2;
        } else if ((b0 & 0xF0) == 0xE0 && i + 2 < n && (bytes[i + 1] & 0xC0) == 0x80 && (bytes[i + 2] & 0xC0) == 0x80) {
            const uint32_t cp = ((b0 & 0x0F) << 12) | ((bytes[i + 1] & 0x3F) << 6) | (bytes[i + 2] & 0x3F);
            if (cp >= 0x800 && !(cp >= 0xD800 && cp <= 0xDFFF)) {
                utf16.push_back(static_cast<jchar>(cp));
            } else {
                utf16.push_back(0xFFFD);
            }
            i += 3;
        } else if ((b0 & 0xF8) == 0xF0 && i + 3 < n && (bytes[i + 1] & 0xC0) == 0x80 && (bytes[i + 2] & 0xC0) == 0x80 &&
                   (bytes[i + 3] & 0xC0) == 0x80) {
            const uint32_t cp = ((b0 & 0x07) << 18) | ((bytes[i + 1] & 0x3F) << 12) | ((bytes[i + 2] & 0x3F) << 6) |
                                (bytes[i + 3] & 0x3F);
            if (cp >= 0x10000 && cp <= 0x10FFFF) {
                const uint32_t adjusted = cp - 0x10000;
                utf16.push_back(static_cast<jchar>(0xD800 + (adjusted >> 10)));
                utf16.push_back(static_cast<jchar>(0xDC00 + (adjusted & 0x3FF)));
            } else {
                utf16.push_back(0xFFFD);
            }
            i += 4;
        } else {
            utf16.push_back(0xFFFD);
            ++i;
        }
    }

    return env->NewString(utf16.data(), static_cast<jsize>(utf16.size()));
}

inline void throw_java_exception(JNIEnv* env, const char* class_name, const char* message) {
    if (env == nullptr || env->ExceptionCheck()) {
        return;
    }
    jclass exception_class = env->FindClass(class_name);
    if (exception_class == nullptr) {
        env->ExceptionClear();
        exception_class = env->FindClass("java/lang/RuntimeException");
    }
    if (exception_class != nullptr) {
        env->ThrowNew(exception_class, message != nullptr ? message : "Native OpenVINO GenAI error");
        env->DeleteLocalRef(exception_class);
    }
}

inline void translate_cpp_exception_to_java(JNIEnv* env) {
    try {
        throw;
    } catch (const std::invalid_argument& e) {
        throw_java_exception(env, "java/lang/IllegalArgumentException", e.what());
    } catch (const std::out_of_range& e) {
        throw_java_exception(env, "java/lang/IndexOutOfBoundsException", e.what());
    } catch (const std::bad_alloc& e) {
        throw_java_exception(env, "java/lang/OutOfMemoryError", e.what());
    } catch (const ov::Exception& e) {
        throw_java_exception(env, "java/lang/RuntimeException", e.what());
    } catch (const std::exception& e) {
        throw_java_exception(env, "java/lang/RuntimeException", e.what());
    } catch (...) {
        throw_java_exception(env, "java/lang/RuntimeException", "Unknown native C++ exception");
    }
}

template <typename Func, typename DefaultReturn>
auto jni_guard(JNIEnv* env, DefaultReturn default_ret, Func&& func) -> decltype(func()) {
    try {
        return func();
    } catch (...) {
        translate_cpp_exception_to_java(env);
        return default_ret;
    }
}

template <typename Func>
void jni_guard_void(JNIEnv* env, Func&& func) {
    try {
        func();
    } catch (...) {
        translate_cpp_exception_to_java(env);
    }
}

template <typename T>
inline jlong to_native_handle(T* ptr) noexcept {
    return static_cast<jlong>(reinterpret_cast<uintptr_t>(ptr));
}

template <typename T>
inline T* from_native_handle(JNIEnv* env,
                             jlong handle,
                             const char* closed_message = "Native object is already closed") {
    if (handle == 0) {
        throw_java_exception(env, "java/lang/IllegalStateException", closed_message);
        return nullptr;
    }
    return reinterpret_cast<T*>(static_cast<uintptr_t>(handle));
}

template <typename T, typename... Args>
inline jlong create_tracked_handle(std::atomic<int64_t>& created_counter, Args&&... args) {
    auto instance = std::make_unique<T>(std::forward<Args>(args)...);
    created_counter.fetch_add(1, std::memory_order_relaxed);
    return to_native_handle(instance.release());
}

template <typename T>
inline void destroy_tracked_handle(jlong handle, std::atomic<int64_t>& destroyed_counter) noexcept {
    if (handle == 0) {
        return;
    }
    T* ptr = reinterpret_cast<T*>(static_cast<uintptr_t>(handle));
    delete ptr;
    destroyed_counter.fetch_add(1, std::memory_order_relaxed);
}

inline jlongArray vector_to_jlong_array(JNIEnv* env, const std::vector<int64_t>& values) {
    const jsize count = static_cast<jsize>(values.size());
    jlongArray result = env->NewLongArray(count);
    if (result == nullptr) {
        return nullptr;
    }
    if (count > 0) {
        static_assert(sizeof(jlong) == sizeof(int64_t), "jlong must be 64-bit signed integer");
        env->SetLongArrayRegion(result, 0, count, reinterpret_cast<const jlong*>(values.data()));
    }
    return result;
}

inline std::vector<int64_t> jlong_array_to_vector(JNIEnv* env, jlongArray array) {
    if (array == nullptr) {
        return {};
    }
    const jsize count = env->GetArrayLength(array);
    if (count <= 0) {
        return {};
    }
    std::vector<int64_t> values(static_cast<size_t>(count));
    static_assert(sizeof(jlong) == sizeof(int64_t), "jlong must be 64-bit signed integer");
    env->GetLongArrayRegion(array, 0, count, reinterpret_cast<jlong*>(values.data()));
    return values;
}

}  // namespace ov::genai::jni