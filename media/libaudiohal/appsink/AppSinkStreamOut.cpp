/*
 * SPDX-FileCopyrightText: The halogenOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#define LOG_TAG "AppSinkStreamOut"

#include "AppSinkStreamOut.h"

#include <time.h>

#include <algorithm>
#include <chrono>
#include <cinttypes>
#include <utility>

#include <utils/Log.h>

namespace android {

namespace {

// The playback thread writes one buffer per period. It is the period of a normal mixer output of
// AudioFlinger (kNormalPlaybackPeriodMs in services/audioflinger/Threads.cpp), as the client paces
// this stream the way a sound card paces a mixer output.
constexpr std::chrono::milliseconds kWritePeriod{20};
// The ring holds the buffer the playback thread writes while the client reads the one before.
constexpr uint64_t kBuffersInRing = 2;
// AudioMixer works on multiples of 16 frames (PlaybackThread::readOutputParameters_l).
constexpr uint64_t kMixerFrameMultiple = 16;

bool isLinearPcmConfig(const audio_config_base_t& config) {
    return audio_is_linear_pcm(config.format) && config.sample_rate > 0 &&
           audio_is_output_channel(config.channel_mask) &&
           audio_channel_count_from_out_mask(config.channel_mask) > 0;
}

uint64_t findBufferFrames(uint32_t sampleRate) {
    const uint64_t periodFrames =
            std::max<uint64_t>(sampleRate * kWritePeriod / std::chrono::seconds(1), 1);
    return (periodFrames + kMixerFrameMultiple - 1) / kMixerFrameMultiple * kMixerFrameMultiple;
}

}  // namespace

error::Result<sp<AppSinkStreamOut>> AppSinkStreamOut::open(const audio_config_base_t& config,
                                                         AppSinkFrameSource frameSource,
                                                         AppSinkPositionOrigin positionOrigin) {
    if (!isLinearPcmConfig(config)) {
        ALOGE("%s: not linear PCM: format %#x, rate %u, channel mask %#x", __func__, config.format,
              config.sample_rate, config.channel_mask);
        return base::unexpected(BAD_VALUE);
    }
    const size_t frameSize = audio_bytes_per_frame(
            audio_channel_count_from_out_mask(config.channel_mask), config.format);
    std::unique_ptr<AppSinkRingWriter> ring = VALUE_OR_RETURN(AppSinkRingWriter::create(
            config, frameSize, findBufferFrames(config.sample_rate) * kBuffersInRing,
            frameSource));
    return sp<AppSinkStreamOut>::make(config, frameSize, std::move(ring), positionOrigin);
}

AppSinkStreamOut::AppSinkStreamOut(const audio_config_base_t& config, size_t frameSize,
                                   std::unique_ptr<AppSinkRingWriter> ring,
                                   AppSinkPositionOrigin positionOrigin)
    : mConfig(config),
      mFrameSize(frameSize),
      mRing(std::move(ring)),
      mPositionOrigin(positionOrigin) {}

error::Result<AppSinkRingMemory> AppSinkStreamOut::duplicateRingMemory() const {
    return AppSinkRingMemory{.fd = VALUE_OR_RETURN(mRing->duplicateFd()), .config = mConfig};
}

status_t AppSinkStreamOut::close() {
    mRing->close();
    return OK;
}

status_t AppSinkStreamOut::getBufferSize(size_t* size) {
    *size = mRing->capacityFrames() / kBuffersInRing * mFrameSize;
    return OK;
}

status_t AppSinkStreamOut::getAudioProperties(audio_config_base_t* configBase) {
    *configBase = mConfig;
    return OK;
}

status_t AppSinkStreamOut::setParameters(const String8& /*kvPairs*/) {
    return OK;
}

status_t AppSinkStreamOut::getParameters(const String8& /*keys*/, String8* values) {
    values->clear();
    return OK;
}

status_t AppSinkStreamOut::getFrameSize(size_t* size) {
    *size = mFrameSize;
    return OK;
}

status_t AppSinkStreamOut::addEffect(sp<EffectHalInterface> /*effect*/) {
    return INVALID_OPERATION;
}

status_t AppSinkStreamOut::removeEffect(sp<EffectHalInterface> /*effect*/) {
    return INVALID_OPERATION;
}

status_t AppSinkStreamOut::standby() {
    mReadPositionAtStandbyOrFlush.store(mRing->discardUnread());
    return OK;
}

status_t AppSinkStreamOut::dump(int fd, const Vector<String16>& /*args*/) {
    dprintf(fd, "  App sink ring: %u frames, %" PRIu64 " consumed by the reader\n",
            mRing->capacityFrames(), mRing->readPosition());
    return OK;
}

status_t AppSinkStreamOut::start() {
    return INVALID_OPERATION;
}

status_t AppSinkStreamOut::stop() {
    return INVALID_OPERATION;
}

status_t AppSinkStreamOut::createMmapBuffer(int32_t /*minSizeFrames*/,
                                            struct audio_mmap_buffer_info* /*info*/) {
    return INVALID_OPERATION;
}

status_t AppSinkStreamOut::getMmapPosition(struct audio_mmap_position* /*position*/) {
    return INVALID_OPERATION;
}

status_t AppSinkStreamOut::setHalThreadPriority(int /*priority*/) {
    return OK;
}

status_t AppSinkStreamOut::legacyCreateAudioPatch(const struct audio_port_config& /*port*/,
                                                  std::optional<audio_source_t> /*source*/,
                                                  audio_devices_t /*type*/) {
    return OK;
}

status_t AppSinkStreamOut::legacyReleaseAudioPatch() {
    return OK;
}

status_t AppSinkStreamOut::getLatency(uint32_t* latency) {
    const std::chrono::duration<double> ringDuration(
            static_cast<double>(mRing->capacityFrames()) / mConfig.sample_rate);
    *latency = static_cast<uint32_t>(
            std::chrono::ceil<std::chrono::milliseconds>(ringDuration).count());
    return OK;
}

status_t AppSinkStreamOut::setVolume(float left, float right) {
    mRing->setGain({.left = left, .right = right});
    return OK;
}

status_t AppSinkStreamOut::selectPresentation(int /*presentationId*/, int /*programId*/) {
    return INVALID_OPERATION;
}

status_t AppSinkStreamOut::write(const void* buffer, size_t bytes, size_t* written) {
    const size_t requestedFrames = bytes / mFrameSize;
    const size_t writtenFrames =
            mRing->write(static_cast<const uint8_t*>(buffer), requestedFrames);
    *written = writtenFrames * mFrameSize;
    const bool ringClosedBeforeAnyFrame = writtenFrames == 0 && requestedFrames > 0;
    return ringClosedBeforeAnyFrame ? INVALID_OPERATION : OK;
}

status_t AppSinkStreamOut::getRenderPosition(uint64_t* dspFrames) {
    *dspFrames = mRing->readPosition() - mReadPositionAtStandbyOrFlush.load();
    return OK;
}

status_t AppSinkStreamOut::setCallback(wp<StreamOutHalInterfaceCallback> /*callback*/) {
    return INVALID_OPERATION;
}

status_t AppSinkStreamOut::supportsPauseAndResume(bool* supportsPause, bool* supportsResume) {
    *supportsPause = false;
    *supportsResume = false;
    return OK;
}

status_t AppSinkStreamOut::pause() {
    return INVALID_OPERATION;
}

status_t AppSinkStreamOut::resume() {
    return INVALID_OPERATION;
}

status_t AppSinkStreamOut::supportsDrain(bool* supportsDrain) {
    *supportsDrain = false;
    return OK;
}

status_t AppSinkStreamOut::drain(bool /*earlyNotify*/) {
    return INVALID_OPERATION;
}

status_t AppSinkStreamOut::flush() {
    const uint64_t position = mRing->discardUnread();
    mReadPositionAtFlush.store(position);
    mReadPositionAtStandbyOrFlush.store(position);
    return OK;
}

status_t AppSinkStreamOut::getPresentationPosition(uint64_t* frames, struct timespec* timestamp) {
    *frames = mRing->readPosition() - presentationPositionOrigin();
    clock_gettime(CLOCK_MONOTONIC, timestamp);
    return OK;
}

uint64_t AppSinkStreamOut::presentationPositionOrigin() const {
    switch (mPositionOrigin) {
        case AppSinkPositionOrigin::kLastFlush:
            return mReadPositionAtFlush.load();
        case AppSinkPositionOrigin::kLastStandbyOrFlush:
            return mReadPositionAtStandbyOrFlush.load();
    }
}

status_t AppSinkStreamOut::presentationComplete() {
    return OK;
}

status_t AppSinkStreamOut::updateSourceMetadata(const SourceMetadata& /*sourceMetadata*/) {
    return OK;
}

status_t AppSinkStreamOut::getDualMonoMode(audio_dual_mono_mode_t* /*mode*/) {
    return INVALID_OPERATION;
}

status_t AppSinkStreamOut::setDualMonoMode(audio_dual_mono_mode_t /*mode*/) {
    return INVALID_OPERATION;
}

status_t AppSinkStreamOut::getAudioDescriptionMixLevel(float* /*leveldB*/) {
    return INVALID_OPERATION;
}

status_t AppSinkStreamOut::setAudioDescriptionMixLevel(float /*leveldB*/) {
    return INVALID_OPERATION;
}

status_t AppSinkStreamOut::getPlaybackRateParameters(audio_playback_rate_t* /*playbackRate*/) {
    return INVALID_OPERATION;
}

status_t AppSinkStreamOut::setPlaybackRateParameters(
        const audio_playback_rate_t& /*playbackRate*/) {
    return INVALID_OPERATION;
}

status_t AppSinkStreamOut::setEventCallback(
        const sp<StreamOutHalInterfaceEventCallback>& /*callback*/) {
    return INVALID_OPERATION;
}

status_t AppSinkStreamOut::setLatencyMode(audio_latency_mode_t /*mode*/) {
    return INVALID_OPERATION;
}

status_t AppSinkStreamOut::getRecommendedLatencyModes(
        std::vector<audio_latency_mode_t>* /*modes*/) {
    return INVALID_OPERATION;
}

status_t AppSinkStreamOut::setLatencyModeCallback(
        const sp<StreamOutHalInterfaceLatencyModeCallback>& /*callback*/) {
    return INVALID_OPERATION;
}

status_t AppSinkStreamOut::exit() {
    mRing->close();
    return OK;
}

}  // namespace android
