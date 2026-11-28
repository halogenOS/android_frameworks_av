/*
 * SPDX-FileCopyrightText: The halogenOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <atomic>
#include <memory>

#include <error/Result.h>
#include <media/audiohal/AppSinkDevicesFactoryHal.h>
#include <media/audiohal/StreamHalInterface.h>

#include "AppSinkRingWriter.h"

namespace android {

/**
 * The last event from which getPresentationPosition counts, as AudioStreamOut expects it of a
 * stream (the table in StreamHalInterface.h). For a direct output beside a HIDL audio HAL,
 * AudioStreamOut::getPresentationPosition takes off the frames written before the last standby
 * itself; beside an AIDL audio HAL, StreamOutHalAidl::getPresentationPosition has done so already.
 */
enum class AppSinkPositionOrigin { kLastFlush, kLastStandbyOrFlush };

/**
 * An output stream of the app sink module. It takes any linear PCM configuration it is opened
 * with and writes the frames it is given unchanged into its ring, without conversion. The volume it is given
 * goes into the ring beside the frames.
 */
class AppSinkStreamOut final : public StreamOutHalInterface {
  public:
    static error::Result<sp<AppSinkStreamOut>> open(const audio_config_base_t& config,
                                                    AppSinkFrameSource frameSource,
                                                    AppSinkPositionOrigin positionOrigin);

    AppSinkStreamOut(const audio_config_base_t& config, size_t frameSize,
                     std::unique_ptr<AppSinkRingWriter> ring,
                     AppSinkPositionOrigin positionOrigin);

    error::Result<AppSinkRingMemory> duplicateRingMemory() const;

    status_t close() override;
    status_t getBufferSize(size_t* size) override;
    status_t getAudioProperties(audio_config_base_t* configBase) override;
    status_t setParameters(const String8& kvPairs) override;
    status_t getParameters(const String8& keys, String8* values) override;
    status_t getFrameSize(size_t* size) override;
    status_t addEffect(sp<EffectHalInterface> effect) override;
    status_t removeEffect(sp<EffectHalInterface> effect) override;
    status_t standby() override;
    status_t dump(int fd, const Vector<String16>& args) override;
    status_t start() override;
    status_t stop() override;
    status_t createMmapBuffer(int32_t minSizeFrames, struct audio_mmap_buffer_info* info) override;
    status_t getMmapPosition(struct audio_mmap_position* position) override;
    status_t setHalThreadPriority(int priority) override;
    status_t legacyCreateAudioPatch(const struct audio_port_config& port,
                                    std::optional<audio_source_t> source,
                                    audio_devices_t type) override;
    status_t legacyReleaseAudioPatch() override;

    status_t getLatency(uint32_t* latency) override;
    status_t setVolume(float left, float right) override;
    status_t selectPresentation(int presentationId, int programId) override;
    status_t write(const void* buffer, size_t bytes, size_t* written) override;
    status_t getRenderPosition(uint64_t* dspFrames) override;
    status_t setCallback(wp<StreamOutHalInterfaceCallback> callback) override;
    status_t supportsPauseAndResume(bool* supportsPause, bool* supportsResume) override;
    status_t pause() override;
    status_t resume() override;
    status_t supportsDrain(bool* supportsDrain) override;
    status_t drain(bool earlyNotify) override;
    status_t flush() override;
    status_t getPresentationPosition(uint64_t* frames, struct timespec* timestamp) override;
    status_t presentationComplete() override;
    status_t updateSourceMetadata(const SourceMetadata& sourceMetadata) override;
    status_t getDualMonoMode(audio_dual_mono_mode_t* mode) override;
    status_t setDualMonoMode(audio_dual_mono_mode_t mode) override;
    status_t getAudioDescriptionMixLevel(float* leveldB) override;
    status_t setAudioDescriptionMixLevel(float leveldB) override;
    status_t getPlaybackRateParameters(audio_playback_rate_t* playbackRate) override;
    status_t setPlaybackRateParameters(const audio_playback_rate_t& playbackRate) override;
    status_t setEventCallback(const sp<StreamOutHalInterfaceEventCallback>& callback) override;
    status_t setLatencyMode(audio_latency_mode_t mode) override;
    status_t getRecommendedLatencyModes(std::vector<audio_latency_mode_t>* modes) override;
    status_t setLatencyModeCallback(
            const sp<StreamOutHalInterfaceLatencyModeCallback>& callback) override;
    status_t exit() override;

  private:
    uint64_t presentationPositionOrigin() const;

    const audio_config_base_t mConfig;
    const size_t mFrameSize;
    const std::unique_ptr<AppSinkRingWriter> mRing;
    const AppSinkPositionOrigin mPositionOrigin;
    std::atomic<uint64_t> mReadPositionAtFlush{0};
    std::atomic<uint64_t> mReadPositionAtStandbyOrFlush{0};
};

}  // namespace android
