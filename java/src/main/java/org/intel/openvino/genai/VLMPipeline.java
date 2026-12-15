// Copyright (C) 2018-2026 Intel Corporation
// SPDX-License-Identifier: Apache-2.0

package org.intel.openvino.genai;

public final class VLMPipeline implements AutoCloseable {
    static {
        System.loadLibrary("openvino_genai_jni");
    }

    private static final int DEFAULT_MAX_NEW_TOKENS = 256;

    private static final int RGB_CHANNELS = 3;

    private final Object lock = new Object();

    private long nativeHandle;

    private VLMPipeline(long nativeHandle) {
        this.nativeHandle = nativeHandle;
    }

    public static VLMPipeline open(String modelDir) {
        return open(modelDir, "CPU");
    }

    public static VLMPipeline open(String modelDir, String device) {
        if (modelDir == null || modelDir.isBlank()) {
            throw new IllegalArgumentException("modelDir must not be null or blank");
        }

        if (device == null || device.isBlank()) {
            throw new IllegalArgumentException("device must not be null or blank");
        }

        long handle = nativeOpen(modelDir, device);

        if (handle == 0L) {
            throw new IllegalStateException("Failed to initialize native VLMPipeline");
        }

        return new VLMPipeline(handle);
    }

    public boolean isClosed() {
        synchronized (lock) {
            return nativeHandle == 0L;
        }
    }

    @Override
    public void close() {
        long handleToClose;

        synchronized (lock) {
            if (nativeHandle == 0L) {
                return;
            }

            handleToClose = nativeHandle;
            nativeHandle = 0L;
        }

        nativeClose(handleToClose);
    }

    public String generate(String prompt, byte[] imageBytes, long[] shape) {
        return generate(prompt, imageBytes, shape, DEFAULT_MAX_NEW_TOKENS);
    }

    public String generate(String prompt, byte[] imageBytes, long[] shape, int maxNewTokens) {
        validateGenerateInputs(prompt, imageBytes, shape, maxNewTokens);

        synchronized (lock) {
            ensureOpen();
            return nativeGenerate(nativeHandle, prompt, imageBytes, shape, maxNewTokens);
        }
    }

    private void ensureOpen() {
        if (nativeHandle == 0L) {
            throw new IllegalStateException("VLMPipeline is already closed");
        }
    }

    static void validateGenerateInputs(String prompt, byte[] imageBytes, long[] shape, int maxNewTokens) {
        if (prompt == null) {
            throw new IllegalArgumentException("prompt must not be null");
        }

        if (imageBytes == null) {
            throw new IllegalArgumentException("imageBytes must not be null");
        }

        if (shape == null) {
            throw new IllegalArgumentException("shape must not be null");
        }

        if (maxNewTokens <= 0) {
            throw new IllegalArgumentException("maxNewTokens must be positive, got: " + maxNewTokens);
        }

        if (shape.length != 3 && shape.length != 4) {
            throw new IllegalArgumentException(
                    "shape must have rank 3 ([H, W, 3]) or 4 ([1, H, W, 3]), got rank: " + shape.length);
        }

        long batch = (shape.length == 4) ? shape[0] : 1L;
        long height = (shape.length == 4) ? shape[1] : shape[0];
        long width = (shape.length == 4) ? shape[2] : shape[1];
        long channels = (shape.length == 4) ? shape[3] : shape[2];

        if (batch != 1L) {
            throw new IllegalArgumentException(
                    "Batch dimension must be 1, got: " + batch);
        }

        if (height <= 0L) {
            throw new IllegalArgumentException(
                    "Image height must be positive, got: " + height);
        }

        if (width <= 0L) {
            throw new IllegalArgumentException(
                    "Image width must be positive, got: " + width);
        }

        if (channels != RGB_CHANNELS) {
            throw new IllegalArgumentException(
                    "Image channels must be 3 (RGB), got: " + channels);
        }

        final long expectedBytes;

        try {
            long pixels = Math.multiplyExact(height, width);
            expectedBytes = Math.multiplyExact(pixels, channels);
        } catch (ArithmeticException e) {
            throw new IllegalArgumentException("Image shape dimensions overflow 64-bit integer", e);
        }

        if (expectedBytes > Integer.MAX_VALUE) {
            throw new IllegalArgumentException("Image byte size exceeds maximum JVM array size: " + expectedBytes);
        }

        if (imageBytes.length != expectedBytes) {
            throw new IllegalArgumentException(
                    "imageBytes length (" + imageBytes.length + ") does not match shape (" + expectedBytes + ")");
        }
    }

    public static long getCopiedBytes() {
        return nativeGetCopiedBytes();
    }

    public static long getLiveInputBuffers() {
        return nativeGetLiveInputBuffers();
    }

    public static long getLivePipelines() {
        return nativeGetLivePipelines();
    }

    public static void resetCounters() {
        nativeResetCounters();
    }

    static void setFailAfterAllocForTesting(boolean fail) {
        nativeSetFailAfterAlloc(fail);
    }

    static void setPauseAfterCopyMsForTesting(long pauseMs) {
        if (pauseMs < 0L) {
            throw new IllegalArgumentException("pauseMs must be non-negative");
        }
        nativeSetPauseAfterCopyMs(pauseMs);
    }

    private static native long nativeOpen(String modelDir, String device);

    private static native String nativeGenerate(
            long handle, String prompt, byte[] imageBytes, long[] shape, int maxNewTokens);

    private static native void nativeClose(long handle);

    private static native long nativeGetCopiedBytes();

    private static native long nativeGetLiveInputBuffers();

    private static native long nativeGetLivePipelines();

    private static native void nativeResetCounters();

    private static native void nativeSetFailAfterAlloc(boolean fail);

    private static native void nativeSetPauseAfterCopyMs(long pauseMs);
}