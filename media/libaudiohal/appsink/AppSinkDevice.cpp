/*
 * SPDX-FileCopyrightText: The halogenOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#define LOG_TAG "AppSinkDevice"

#include "AppSinkDevice.h"

#include <utils/Log.h>

namespace android {

using media::audio::common::AudioMMapPolicyInfo;
using media::audio::common::AudioMMapPolicyType;
using media::audio::common::AudioMode;
using media::audio::common::AudioPort;
using media::audio::common::AudioPortConfig;
using media::audio::common::FlushFromFrameSupport;

AppSinkDevice::AppSinkDevice(AppSinkPositionOrigin directOutputPositionOrigin)
    : mDirectOutputPositionOrigin(directOutputPositionOrigin) {}

error::Result<AppSinkRingMemory> AppSinkDevice::duplicateRingMemory(audio_io_handle_t output) {
    sp<AppSinkStreamOut> stream;
    {
        std::lock_guard lock(mMutex);
        if (const auto it = mStreams.find(output); it != mStreams.end()) {
            stream = it->second.promote();
        }
    }
    if (stream == nullptr) {
        ALOGE("%s: no app sink stream is open as output %d", __func__, output);
        return base::unexpected(BAD_VALUE);
    }
    return stream->duplicateRingMemory();
}

status_t AppSinkDevice::getAudioPorts(std::vector<AudioPort>* /*ports*/) {
    return INVALID_OPERATION;
}

status_t AppSinkDevice::getAudioRoutes(std::vector<media::AudioRoute>* /*routes*/) {
    return INVALID_OPERATION;
}

status_t AppSinkDevice::getSupportedModes(std::vector<AudioMode>* /*modes*/) {
    return INVALID_OPERATION;
}

status_t AppSinkDevice::getSupportedDevices(uint32_t* /*devices*/) {
    return INVALID_OPERATION;
}

status_t AppSinkDevice::initCheck() {
    return OK;
}

status_t AppSinkDevice::setVoiceVolume(float /*volume*/) {
    return INVALID_OPERATION;
}

status_t AppSinkDevice::setMasterVolume(float /*volume*/) {
    return INVALID_OPERATION;
}

status_t AppSinkDevice::getMasterVolume(float* /*volume*/) {
    return INVALID_OPERATION;
}

status_t AppSinkDevice::setMode(audio_mode_t /*mode*/) {
    return INVALID_OPERATION;
}

status_t AppSinkDevice::setMicMute(bool /*state*/) {
    return INVALID_OPERATION;
}

status_t AppSinkDevice::getMicMute(bool* /*state*/) {
    return INVALID_OPERATION;
}

status_t AppSinkDevice::setMasterMute(bool /*state*/) {
    return INVALID_OPERATION;
}

status_t AppSinkDevice::getMasterMute(bool* /*state*/) {
    return INVALID_OPERATION;
}

status_t AppSinkDevice::setParameters(const String8& /*kvPairs*/) {
    return INVALID_OPERATION;
}

status_t AppSinkDevice::getParameters(const String8& /*keys*/, String8* values) {
    values->clear();
    return OK;
}

status_t AppSinkDevice::getInputBufferSize(struct audio_config* /*config*/, size_t* /*size*/) {
    return INVALID_OPERATION;
}

status_t AppSinkDevice::openOutputStream(
        audio_io_handle_t handle, audio_devices_t /*deviceType*/, audio_output_flags_t flags,
        struct audio_config* config, const char* /*address*/,
        sp<StreamOutHalInterface>* outStream,
        const std::vector<playback_track_metadata_v7_t>& /*sourceMetadata*/,
        int32_t /*mixPortHalId*/) {
    const audio_config_base_t configBase = {.sample_rate = config->sample_rate,
                                            .channel_mask = config->channel_mask,
                                            .format = config->format};
    const AppSinkFrameSource frameSource = (flags & AUDIO_OUTPUT_FLAG_DIRECT) != 0
                                                   ? AppSinkFrameSource::kApp
                                                   : AppSinkFrameSource::kMixer;
    // A mixed output is never flushed, so its position runs on.
    const AppSinkPositionOrigin positionOrigin = frameSource == AppSinkFrameSource::kApp
                                                         ? mDirectOutputPositionOrigin
                                                         : AppSinkPositionOrigin::kLastFlush;
    const sp<AppSinkStreamOut> stream = VALUE_OR_RETURN_STATUS(
            AppSinkStreamOut::open(configBase, frameSource, positionOrigin));
    std::lock_guard lock(mMutex);
    std::erase_if(mStreams, [](const auto& entry) { return entry.second.promote() == nullptr; });
    mStreams[handle] = stream;
    *outStream = stream;
    return OK;
}

status_t AppSinkDevice::openInputStream(
        audio_io_handle_t /*handle*/, audio_devices_t /*devices*/,
        struct audio_config* /*config*/, audio_input_flags_t /*flags*/,
        const char* /*address*/, audio_source_t /*source*/, audio_devices_t /*outputDevice*/,
        const char* /*outputDeviceAddress*/, sp<StreamInHalInterface>* /*inStream*/,
        int32_t /*mixPortHalId*/) {
    return INVALID_OPERATION;
}

status_t AppSinkDevice::supportsAudioPatches(bool* supportsPatches) {
    *supportsPatches = false;
    return OK;
}

status_t AppSinkDevice::createAudioPatch(unsigned int /*num_sources*/,
                                         const struct audio_port_config* /*sources*/,
                                         unsigned int /*num_sinks*/,
                                         const struct audio_port_config* /*sinks*/,
                                         audio_patch_handle_t* /*patch*/) {
    return INVALID_OPERATION;
}

status_t AppSinkDevice::releaseAudioPatch(audio_patch_handle_t /*patch*/) {
    return INVALID_OPERATION;
}

status_t AppSinkDevice::getAudioPort(struct audio_port* /*port*/) {
    return INVALID_OPERATION;
}

status_t AppSinkDevice::getAudioPort(struct audio_port_v7* /*port*/) {
    return INVALID_OPERATION;
}

status_t AppSinkDevice::setAudioPortConfig(const struct audio_port_config* /*config*/) {
    return INVALID_OPERATION;
}

status_t AppSinkDevice::getMicrophones(
        std::vector<audio_microphone_characteristic_t>* /*microphones*/) {
    return INVALID_OPERATION;
}

status_t AppSinkDevice::addDeviceEffect(const struct audio_port_config* /*device*/,
                                        sp<EffectHalInterface> /*effect*/) {
    return INVALID_OPERATION;
}

status_t AppSinkDevice::removeDeviceEffect(const struct audio_port_config* /*device*/,
                                           sp<EffectHalInterface> /*effect*/) {
    return INVALID_OPERATION;
}

status_t AppSinkDevice::getMmapPolicyInfos(AudioMMapPolicyType /*policyType*/,
                                           std::vector<AudioMMapPolicyInfo>* /*policyInfos*/) {
    return OK;
}

int32_t AppSinkDevice::getAAudioMixerBurstCount() {
    return 0;
}

int32_t AppSinkDevice::getAAudioHardwareBurstMinUsec() {
    return 0;
}

status_t AppSinkDevice::supportsBluetoothVariableLatency(bool* supports) {
    *supports = false;
    return OK;
}

status_t AppSinkDevice::setConnectedState(const struct audio_port_v7* /*port*/,
                                          bool /*connected*/) {
    return OK;
}

status_t AppSinkDevice::setSimulateDeviceConnections(bool /*enabled*/) {
    return INVALID_OPERATION;
}

error::Result<audio_hw_sync_t> AppSinkDevice::getHwAvSync() {
    return base::unexpected(INVALID_OPERATION);
}

status_t AppSinkDevice::dump(int /*fd*/, const Vector<String16>& /*args*/) {
    return OK;
}

status_t AppSinkDevice::getSoundDoseInterface(const std::string& /*module*/,
                                              ::ndk::SpAIBinder* /*soundDoseBinder*/) {
    return INVALID_OPERATION;
}

status_t AppSinkDevice::prepareToDisconnectExternalDevice(const struct audio_port_v7* /*port*/) {
    return OK;
}

status_t AppSinkDevice::getAudioMixPort(const struct audio_port_v7* /*devicePort*/,
                                        struct audio_port_v7* /*mixPort*/,
                                        int32_t /*mixPortHalId*/) {
    return INVALID_OPERATION;
}

status_t AppSinkDevice::getFlushFromFrameSupport(const AudioPortConfig& /*config*/,
                                                 FlushFromFrameSupport* /*support*/) const {
    return INVALID_OPERATION;
}

}  // namespace android
