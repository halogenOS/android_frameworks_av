/*
 * SPDX-FileCopyrightText: The halogenOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <map>
#include <mutex>

#include <android-base/thread_annotations.h>
#include <error/Result.h>
#include <media/audiohal/AppSinkDevicesFactoryHal.h>
#include <media/audiohal/DeviceHalInterface.h>

#include "AppSinkStreamOut.h"

namespace android {

/**
 * The app sink module. It has no ports of its own: audio policy adds its devices and profiles at
 * runtime, and each output stream opened on it writes into a ring of its own. It has no inputs.
 */
class AppSinkDevice final : public DeviceHalInterface {
  public:
    explicit AppSinkDevice(AppSinkPositionOrigin directOutputPositionOrigin);

    error::Result<AppSinkRingMemory> duplicateRingMemory(audio_io_handle_t output);

    status_t getAudioPorts(std::vector<media::audio::common::AudioPort>* ports) override;
    status_t getAudioRoutes(std::vector<media::AudioRoute>* routes) override;
    status_t getSupportedModes(std::vector<media::audio::common::AudioMode>* modes) override;
    status_t getSupportedDevices(uint32_t* devices) override;
    status_t initCheck() override;
    status_t setVoiceVolume(float volume) override;
    status_t setMasterVolume(float volume) override;
    status_t getMasterVolume(float* volume) override;
    status_t setMode(audio_mode_t mode) override;
    status_t setMicMute(bool state) override;
    status_t getMicMute(bool* state) override;
    status_t setMasterMute(bool state) override;
    status_t getMasterMute(bool* state) override;
    status_t setParameters(const String8& kvPairs) override;
    status_t getParameters(const String8& keys, String8* values) override;
    status_t getInputBufferSize(struct audio_config* config, size_t* size) override;
    status_t openOutputStream(audio_io_handle_t handle, audio_devices_t deviceType,
                              audio_output_flags_t flags, struct audio_config* config,
                              const char* address, sp<StreamOutHalInterface>* outStream,
                              const std::vector<playback_track_metadata_v7_t>& sourceMetadata,
                              int32_t mixPortHalId) override;
    status_t openInputStream(audio_io_handle_t handle, audio_devices_t devices,
                             struct audio_config* config, audio_input_flags_t flags,
                             const char* address, audio_source_t source,
                             audio_devices_t outputDevice, const char* outputDeviceAddress,
                             sp<StreamInHalInterface>* inStream, int32_t mixPortHalId) override;
    status_t supportsAudioPatches(bool* supportsPatches) override;
    status_t createAudioPatch(unsigned int num_sources, const struct audio_port_config* sources,
                              unsigned int num_sinks, const struct audio_port_config* sinks,
                              audio_patch_handle_t* patch) override;
    status_t releaseAudioPatch(audio_patch_handle_t patch) override;
    status_t getAudioPort(struct audio_port* port) override;
    status_t getAudioPort(struct audio_port_v7* port) override;
    status_t setAudioPortConfig(const struct audio_port_config* config) override;
    status_t getMicrophones(std::vector<audio_microphone_characteristic_t>* microphones) override;
    status_t addDeviceEffect(const struct audio_port_config* device,
                             sp<EffectHalInterface> effect) override;
    status_t removeDeviceEffect(const struct audio_port_config* device,
                                sp<EffectHalInterface> effect) override;
    status_t getMmapPolicyInfos(
            media::audio::common::AudioMMapPolicyType policyType,
            std::vector<media::audio::common::AudioMMapPolicyInfo>* policyInfos) override;
    int32_t getAAudioMixerBurstCount() override;
    int32_t getAAudioHardwareBurstMinUsec() override;
    status_t supportsBluetoothVariableLatency(bool* supports) override;
    status_t setConnectedState(const struct audio_port_v7* port, bool connected) override;
    status_t setSimulateDeviceConnections(bool enabled) override;
    error::Result<audio_hw_sync_t> getHwAvSync() override;
    status_t dump(int fd, const Vector<String16>& args) override;
    status_t getSoundDoseInterface(const std::string& module,
                                   ::ndk::SpAIBinder* soundDoseBinder) override;
    status_t prepareToDisconnectExternalDevice(const struct audio_port_v7* port) override;
    status_t getAudioMixPort(const struct audio_port_v7* devicePort,
                             struct audio_port_v7* mixPort, int32_t mixPortHalId) override;
    status_t getFlushFromFrameSupport(
            const media::audio::common::AudioPortConfig& config,
            media::audio::common::FlushFromFrameSupport* support) const override;

  private:
    const AppSinkPositionOrigin mDirectOutputPositionOrigin;
    std::mutex mMutex;
    std::map<audio_io_handle_t, wp<AppSinkStreamOut>> mStreams GUARDED_BY(mMutex);
};

}  // namespace android
