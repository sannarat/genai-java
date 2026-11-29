# Copyright (C) 2018-2026 Intel Corporation
# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.20)

project(openvino_genai_jni VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

option(BUILD_JAVA_BINDINGS "Build pure Java JAR (zero external dependencies)" ON)
option(BUILD_SAMPLES "Build Java and Kotlin CLI sample targets" ON)
option(BUILD_TESTS "Build JUnit 5 test suite" ON)

set(OPENVINO_INSTALL_DIR "/home/sannarat/openvino-android/openvino-install"
        CACHE PATH "Path to OpenVINO installation root containing runtime/include")
set(OPENVINO_ANDROID_JNILIBS_DIR "/home/sannarat/openvino-android/jniLibs/arm64-v8a"
        CACHE PATH "Path to prebuilt Android arm64-v8a OpenVINO .so libraries")
set(JUNIT_PLATFORM_JAR ""
        CACHE FILEPATH "Path to junit-platform-console-standalone.jar for JUnit 5 tests")

file(GLOB JNI_CPP_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/cpp/*.cpp")

add_library(openvino_genai_jni SHARED ${JNI_CPP_SOURCES})

target_include_directories(openvino_genai_jni
        PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/cpp"
        "${OPENVINO_INSTALL_DIR}/runtime/include"
)

if(ANDROID)
    if(NOT ANDROID_ABI STREQUAL "arm64-v8a")
        message(WARNING "Target ANDROID_ABI is '${ANDROID_ABI}', expected 'arm64-v8a'.")
    endif()

    if(DEFINED ANDROID_NATIVE_API_LEVEL AND ANDROID_NATIVE_API_LEVEL LESS 30)
        message(FATAL_ERROR
                "ANDROID_PLATFORM must be android-30 or higher (got ${ANDROID_NATIVE_API_LEVEL}). "
                "OpenVINO prebuilt binaries require pthread_cond_clockwait@LIBC_R from API 30."
        )
    endif()

    set(OV_ANDROID_LIBS
            openvino_genai
            openvino
            openvino_tokenizers
            tbb
    )

    foreach(lib_name IN LISTS OV_ANDROID_LIBS)
        set(lib_path "${OPENVINO_ANDROID_JNILIBS_DIR}/lib${lib_name}.so")
        if(NOT EXISTS "${lib_path}")
            message(FATAL_ERROR "Missing required Android library: ${lib_path}")
        endif()
        add_library(ov_prebuilt_${lib_name} SHARED IMPORTED)
        set_target_properties(ov_prebuilt_${lib_name} PROPERTIES
                IMPORTED_LOCATION "${lib_path}"
                IMPORTED_NO_SONAME TRUE
        )
        target_link_libraries(openvino_genai_jni PRIVATE ov_prebuilt_${lib_name})
    endforeach()

    find_library(ANDROID_LOG_LIB log)
    if(ANDROID_LOG_LIB)
        target_link_libraries(openvino_genai_jni PRIVATE ${ANDROID_LOG_LIB})
    endif()
else()
    find_package(JNI REQUIRED)
    target_include_directories(openvino_genai_jni PRIVATE ${JNI_INCLUDE_DIRS})

    find_package(OpenVINOGenAI QUIET PATHS "${OPENVINO_INSTALL_DIR}/runtime/cmake")
    if(OpenVINOGenAI_FOUND)
        target_link_libraries(openvino_genai_jni PRIVATE openvino::genai)
    else()
        find_library(OV_GENAI_LIB openvino_genai
                HINTS "${OPENVINO_INSTALL_DIR}/runtime/lib/intel64" "${OPENVINO_INSTALL_DIR}/lib"
                REQUIRED
        )
        find_library(OV_RUNTIME_LIB openvino
                HINTS "${OPENVINO_INSTALL_DIR}/runtime/lib/intel64" "${OPENVINO_INSTALL_DIR}/lib"
                REQUIRED
        )
        target_link_libraries(openvino_genai_jni PRIVATE "${OV_GENAI_LIB}" "${OV_RUNTIME_LIB}")
    endif()

    set_target_properties(openvino_genai_jni PROPERTIES
            BUILD_RPATH "$ORIGIN;${OPENVINO_INSTALL_DIR}/runtime/lib/intel64"
            INSTALL_RPATH "$ORIGIN"
    )
endif()

if(BUILD_JAVA_BINDINGS AND NOT ANDROID)
    find_package(Java 11 COMPONENTS Development REQUIRED)
    include(UseJava)

    file(GLOB_RECURSE JAVA_MAIN_SOURCES CONFIGURE_DEPENDS
            "${CMAKE_CURRENT_SOURCE_DIR}/java/src/main/java/*.java"
    )

    set(JAVA_MAIN_CLASSES_DIR "${CMAKE_CURRENT_BINARY_DIR}/java/classes/main")
    set(OPENVINO_GENAI_JAR "${CMAKE_CURRENT_BINARY_DIR}/openvino-genai.jar")

    if(JAVA_MAIN_SOURCES)
        add_custom_command(
                OUTPUT "${OPENVINO_GENAI_JAR}"
                COMMAND "${CMAKE_COMMAND}" -E remove_directory "${JAVA_MAIN_CLASSES_DIR}"
                COMMAND "${CMAKE_COMMAND}" -E make_directory "${JAVA_MAIN_CLASSES_DIR}"
                COMMAND "${Java_JAVAC_EXECUTABLE}"
                --release 11
                -encoding UTF-8
                -d "${JAVA_MAIN_CLASSES_DIR}"
                ${JAVA_MAIN_SOURCES}
                COMMAND "${Java_JAR_EXECUTABLE}"
                --create
                --file "${OPENVINO_GENAI_JAR}"
                -C "${JAVA_MAIN_CLASSES_DIR}" .
                DEPENDS ${JAVA_MAIN_SOURCES}
                COMMENT "Compiling pure Java bindings (0 external dependencies) into openvino-genai.jar"
                VERBATIM
        )
    else()
        add_custom_command(
                OUTPUT "${OPENVINO_GENAI_JAR}"
                COMMAND "${CMAKE_COMMAND}" -E make_directory "${JAVA_MAIN_CLASSES_DIR}"
                COMMAND "${Java_JAR_EXECUTABLE}"
                --create
                --file "${OPENVINO_GENAI_JAR}"
                -C "${JAVA_MAIN_CLASSES_DIR}" .
                COMMENT "Packaging skeleton openvino-genai.jar (PR #0)"
                VERBATIM
        )
    endif()

    add_custom_target(openvino_genai_jar ALL DEPENDS "${OPENVINO_GENAI_JAR}")

    if(BUILD_SAMPLES)
        file(GLOB_RECURSE JAVA_SAMPLE_SOURCES CONFIGURE_DEPENDS
                "${CMAKE_CURRENT_SOURCE_DIR}/samples/java_example/src/main/java/*.java"
        )
        if(JAVA_SAMPLE_SOURCES)
            set(JAVA_SAMPLE_CLASSES_DIR "${CMAKE_CURRENT_BINARY_DIR}/samples/java_example/classes")
            set(JAVA_SAMPLE_JAR "${CMAKE_CURRENT_BINARY_DIR}/samples/java_example.jar")
            add_custom_command(
                    OUTPUT "${JAVA_SAMPLE_JAR}"
                    COMMAND "${CMAKE_COMMAND}" -E make_directory "${JAVA_SAMPLE_CLASSES_DIR}"
                    COMMAND "${Java_JAVAC_EXECUTABLE}"
                    --release 11
                    -encoding UTF-8
                    -cp "${OPENVINO_GENAI_JAR}"
                    -d "${JAVA_SAMPLE_CLASSES_DIR}"
                    ${JAVA_SAMPLE_SOURCES}
                    COMMAND "${Java_JAR_EXECUTABLE}"
                    --create
                    --file "${JAVA_SAMPLE_JAR}"
                    -C "${JAVA_SAMPLE_CLASSES_DIR}" .
                    DEPENDS "${OPENVINO_GENAI_JAR}" ${JAVA_SAMPLE_SOURCES}
                    COMMENT "Building Java sample (samples/java_example)"
                    VERBATIM
            )
            add_custom_target(sample_java_example ALL DEPENDS "${JAVA_SAMPLE_JAR}")
        endif()

        find_program(KOTLINC_EXECUTABLE kotlinc)
        file(GLOB_RECURSE KOTLIN_SAMPLE_SOURCES CONFIGURE_DEPENDS
                "${CMAKE_CURRENT_SOURCE_DIR}/samples/kotlin_cli/src/main/kotlin/*.kt"
        )
        if(KOTLINC_EXECUTABLE AND KOTLIN_SAMPLE_SOURCES)
            set(KOTLIN_SAMPLE_JAR "${CMAKE_CURRENT_BINARY_DIR}/samples/kotlin_cli.jar")
            add_custom_command(
                    OUTPUT "${KOTLIN_SAMPLE_JAR}"
                    COMMAND "${KOTLINC_EXECUTABLE}"
                    -jvm-target 11
                    -cp "${OPENVINO_GENAI_JAR}"
                    -include-runtime
                    -d "${KOTLIN_SAMPLE_JAR}"
                    ${KOTLIN_SAMPLE_SOURCES}
                    DEPENDS "${OPENVINO_GENAI_JAR}" ${KOTLIN_SAMPLE_SOURCES}
                    COMMENT "Building Kotlin CLI sample (isolated kotlin-stdlib)"
                    VERBATIM
            )
            add_custom_target(sample_kotlin_cli ALL DEPENDS "${KOTLIN_SAMPLE_JAR}")
        endif()
    endif()

    if(BUILD_TESTS)
        enable_testing()
        file(GLOB_RECURSE JAVA_TEST_SOURCES CONFIGURE_DEPENDS
                "${CMAKE_CURRENT_SOURCE_DIR}/java/src/test/java/*.java"
        )
        if(JAVA_TEST_SOURCES AND EXISTS "${JUNIT_PLATFORM_JAR}")
            set(JAVA_TEST_CLASSES_DIR "${CMAKE_CURRENT_BINARY_DIR}/java/classes/test")
            set(JAVA_TEST_STAMP "${CMAKE_CURRENT_BINARY_DIR}/java/tests.compiled")

            add_custom_command(
                    OUTPUT "${JAVA_TEST_STAMP}"
                    COMMAND "${CMAKE_COMMAND}" -E remove_directory "${JAVA_TEST_CLASSES_DIR}"
                    COMMAND "${CMAKE_COMMAND}" -E make_directory "${JAVA_TEST_CLASSES_DIR}"
                    COMMAND "${Java_JAVAC_EXECUTABLE}"
                    --release 11
                    -encoding UTF-8
                    -cp "${OPENVINO_GENAI_JAR}:${JUNIT_PLATFORM_JAR}"
                    -d "${JAVA_TEST_CLASSES_DIR}"
                    ${JAVA_TEST_SOURCES}
                    COMMAND "${CMAKE_COMMAND}" -E touch "${JAVA_TEST_STAMP}"
                    DEPENDS "${OPENVINO_GENAI_JAR}" ${JAVA_TEST_SOURCES}
                    COMMENT "Compiling JUnit 5 test suite"
                    VERBATIM
            )
            add_custom_target(openvino_genai_tests ALL DEPENDS "${JAVA_TEST_STAMP}")

            add_test(
                    NAME junit5_suite
                    COMMAND "${Java_JAVA_EXECUTABLE}"
                    "-Djava.library.path=$<TARGET_FILE_DIR:openvino_genai_jni>"
                    -jar "${JUNIT_PLATFORM_JAR}"
                    execute
                    --class-path "${OPENVINO_GENAI_JAR}:${JAVA_TEST_CLASSES_DIR}"
                    --scan-class-path "${JAVA_TEST_CLASSES_DIR}"
            )
        endif()
    endif()
endif()