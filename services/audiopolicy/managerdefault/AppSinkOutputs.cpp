/*
 * SPDX-FileCopyrightText: The halogenOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#define LOG_TAG "APM_AppSinkOutputs"

#include <algorithm>
#include <iterator>
#include <string>
#include <utility>

#include <error/expected_utils.h>
#include <media/AppSinkModule.h>
#include <system/audio.h>
#include <utils/Log.h>

#include "AudioPolicyManager.h"

namespace android {
namespace {

// The engine routes to a remote submix device only at address "0", and every other address
// belongs to a dynamic policy mix, so no audio reaches an app sink device by other routing. The
// stable audio HAL types offer no device type of its own.
constexpr audio_devices_t kAppSinkDeviceType = AUDIO_DEVICE_OUT_REMOTE_SUBMIX;

const std::string kAppSinkAddressPrefix = std::string(kAppSinkModuleName) + ":";

// An offloaded track waits for a drain that a sink stream never reports, and a track with hardware
// A/V sync writes a sync header before each buffer, which a sink stream would pass on as audio.
constexpr audio_output_flags_t kTrackFlagsAppSinkCannotPlay = static_cast<audio_output_flags_t>(
        AUDIO_OUTPUT_FLAG_COMPRESS_OFFLOAD | AUDIO_OUTPUT_FLAG_HW_AV_SYNC);

audio_config_t makeDirectOutputConfig(const audio_config_t& trackConfig,
                                      uint32_t mixSampleRate) {
    audio_config_t config = trackConfig;
    if (config.sample_rate == 0) {
        config.sample_rate = mixSampleRate;
    }
    return config;
}

sp<IOProfile> findOutputProfile(const HwModule& module, const std::string& name) {
    for (const sp<IOProfile>& profile : module.getOutputProfiles()) {
        if (profile->getName() == name) {
            return profile;
        }
    }
    return nullptr;
}

}  // namespace

bool AudioPolicyManager::isAppSinkDevice(audio_devices_t type, std::string_view address) const {
    const sp<DeviceDescriptor> device = mAvailableOutputDevices.getDevice(
            type, String8(address.data(), address.size()), AUDIO_FORMAT_DEFAULT);
    if (device != nullptr && device->address() == address) {
        return std::string_view(device->getModuleName()) == kAppSinkModuleName;
    }
    return audio_is_remote_submix_device(type) && address.starts_with(kAppSinkAddressPrefix);
}

bool AudioPolicyManager::isAppSinkDevicePort(
        const android::media::audio::common::AudioPort& port) const {
    audio_devices_t type;
    std::string address;
    using media::audio::common::AudioPortExt;
    return port.ext.getTag() == AudioPortExt::device &&
           aidl2legacy_AudioDevice_audio_device(port.ext.get<AudioPortExt::device>().device,
                                                &type, &address) == NO_ERROR &&
           isAppSinkDevice(type, address);
}

error::Result<AudioDeviceTypeAddrVector> AudioPolicyManager::excludeAppSinkDevices(
        const AudioDeviceTypeAddrVector& requestedDevices) const {
    AudioDeviceTypeAddrVector devices;
    std::copy_if(requestedDevices.begin(), requestedDevices.end(), std::back_inserter(devices),
                 [this](const AudioDeviceTypeAddr& device) {
                     return !isAppSinkDevice(device.mType, device.address());
                 });
    if (devices.empty() && !requestedDevices.empty()) {
        ALOGE("%s: the request names only app sink devices, which only the policy routes to",
              __func__);
        return base::unexpected(BAD_VALUE);
    }
    return devices;
}

status_t AudioPolicyManager::registerPerAppDirectOutputsMix(AudioMix mix) {
    if (mix.mMixType != MIX_TYPE_PLAYERS ||
        (mix.mRouteFlags & MIX_ROUTE_FLAG_LOOP_BACK_AND_RENDER) != MIX_ROUTE_FLAG_LOOP_BACK ||
        mix.mIsPersistent || mix.mFormat.sample_rate == 0 ||
        !audio_is_linear_pcm(mix.mFormat.format) ||
        !audio_is_output_channel(mix.mFormat.channel_mask)) {
        ALOGE("%s: per-app direct outputs need a loop-back mix of players that is not persistent, "
              "with a linear PCM format, sample rate and output channel mask, mix %s", __func__,
              mix.mDeviceAddress.c_str());
        return INVALID_OPERATION;
    }
    RETURN_STATUS_IF_ERROR(loadAppSinkModule());
    mix.mDeviceType = kAppSinkDeviceType;
    return mPolicyMixes.registerMix(mix, nullptr /*desc*/);
}

status_t AudioPolicyManager::unregisterPerAppDirectOutputsMix(const AudioMix& mix) {
    sp<AudioPolicyMix> policyMix;
    RETURN_STATUS_IF_ERROR(
            mPolicyMixes.getAudioPolicyMix(mix.mDeviceType, mix.mDeviceAddress, policyMix));
    closeOutputsWhere([&policyMix](const sp<SwAudioOutputDescriptor>& output) {
        return findAppSinkMix(output) == policyMix;
    });
    return mPolicyMixes.unregisterMix(mix);
}

status_t AudioPolicyManager::loadAppSinkModule() {
    if (mHwModules.getModuleFromName(kAppSinkModuleName) != nullptr) {
        return NO_ERROR;
    }
    const audio_module_handle_t handle = mpClientInterface->loadHwModule(kAppSinkModuleName);
    if (handle == AUDIO_MODULE_HANDLE_NONE) {
        ALOGE("%s: could not load module %s", __func__, kAppSinkModuleName);
        return NO_INIT;
    }
    const auto module = sp<HwModule>::make(kAppSinkModuleName);
    module->setHandle(handle);
    mHwModules.push_back(module);
    return NO_ERROR;
}

status_t AudioPolicyManager::openAppSinkOutput(const sp<AudioPolicyMix>& mix, uid_t uid,
                                               audio_stream_type_t stream,
                                               audio_session_t session,
                                               const audio_attributes_t& attributes,
                                               const audio_config_t& trackConfig,
                                               bool needsMixedOutput, audio_io_handle_t* output,
                                               audio_output_flags_t* flags,
                                               DeviceIdVector* selectedDeviceIds) {
    if (!audio_is_linear_pcm(trackConfig.format) || (*flags & kTrackFlagsAppSinkCannotPlay) != 0) {
        ALOGW("%s: app sink devices play plain linear PCM only, not format %#x with flags %#x",
              __func__, trackConfig.format, *flags);
        return BAD_VALUE;
    }
    // A track that changed its speed or rate needs the mixer. So does a track with haptic
    // channels: a direct output drops them from its own channel mask, and then refuses the track
    // for the mask that differs.
    const bool mixedOutput =
            needsMixedOutput || (trackConfig.channel_mask & AUDIO_CHANNEL_HAPTIC_ALL) != 0;
    const audio_output_flags_t outputFlags =
            mixedOutput ? AUDIO_OUTPUT_FLAG_NONE : AUDIO_OUTPUT_FLAG_DIRECT;
    // The mixed output plays in the format the owner registered for the mix, as the output of
    // any other loop-back mix does.
    const audio_config_t config =
            mixedOutput ? mix->mFormat
                        : makeDirectOutputConfig(trackConfig, mix->mFormat.sample_rate);
    const sp<IOProfile> profile = VALUE_OR_RETURN_STATUS(connectAppSinkDevice(config, outputFlags));
    const sp<DeviceDescriptor> device = profile->getSupportedDevices().itemAt(0);

    status_t status = NO_ERROR;
    if (mixedOutput) {
        const sp<SwAudioOutputDescriptor> outputDesc =
                openOutputWithProfileAndDevice(profile, DeviceVector(device));
        *output = outputDesc != nullptr ? outputDesc->mIoHandle : AUDIO_IO_HANDLE_NONE;
        status = outputDesc != nullptr ? NO_ERROR : INVALID_OPERATION;
    } else {
        status = openDirectOutput(stream, session, &config, outputFlags, DeviceVector(device),
                                  output, attributes);
    }
    media::AppSinkRing ring;
    if (status == NO_ERROR) {
        status = mpClientInterface->getAppSinkRing(*output, &ring);
        if (status != NO_ERROR) {
            closeOutput(*output);
        }
    }
    if (status != NO_ERROR) {
        ALOGE("%s: could not open an output on %s: %d", __func__, device->toString().c_str(),
              status);
        disconnectAppSinkDevice(device);
        return status;
    }

    mOutputs.valueFor(*output)->mPolicyMix = mix;
    *flags = static_cast<audio_output_flags_t>(*flags | outputFlags);
    selectedDeviceIds->push_back(device->getId());
    mpClientInterface->onAppSinkDeviceAdded(mix->mDeviceAddress, uid, device->getDeviceTypeAddr(),
                                            std::move(ring));
    return NO_ERROR;
}

error::Result<sp<IOProfile>> AudioPolicyManager::connectAppSinkDevice(
        const audio_config_t& config, audio_output_flags_t flags) {
    const sp<HwModule> module = mHwModules.getModuleFromName(kAppSinkModuleName);
    const std::string address =
            kAppSinkAddressPrefix + std::to_string(PolicyAudioPort::getNextUniqueId());
    if (const status_t status = module->addOutputProfile(address, &config, kAppSinkDeviceType,
                                                         String8(address.c_str()), flags);
        status != NO_ERROR) {
        ALOGE("%s: could not add a profile for %s: %d", __func__, address.c_str(), status);
        return base::unexpected(status);
    }
    const sp<IOProfile> profile = findOutputProfile(*module, address);
    const sp<DeviceDescriptor> device = profile->getSupportedDevices().itemAt(0);
    if (mAvailableOutputDevices.add(device) < 0 ||
        broadcastDeviceConnectionState(device, media::DeviceConnectedState::CONNECTED) !=
                NO_ERROR) {
        disconnectAppSinkDevice(device);
        return base::unexpected(INVALID_OPERATION);
    }
    setEngineDeviceConnectionState(device, AUDIO_POLICY_DEVICE_STATE_AVAILABLE);
    return profile;
}

void AudioPolicyManager::disconnectAppSinkDevice(const sp<DeviceDescriptor>& device) {
    mAvailableOutputDevices.remove(device);
    broadcastDeviceConnectionState(device, media::DeviceConnectedState::DISCONNECTED);
    setEngineDeviceConnectionState(device, AUDIO_POLICY_DEVICE_STATE_UNAVAILABLE);
    const status_t removeStatus = mHwModules.getModuleFromName(kAppSinkModuleName)
                                          ->removeOutputProfile(device->address());
    ALOGE_IF(removeStatus != NO_ERROR, "%s: could not remove the profile of %s: %d", __func__,
             device->toString().c_str(), removeStatus);
}

sp<SwAudioOutputDescriptor> AudioPolicyManager::findAppSinkOutput(
        const AudioDeviceTypeAddr& device) const {
    const String8 address(device.address().c_str());
    for (size_t i = 0; i < mOutputs.size(); ++i) {
        const sp<SwAudioOutputDescriptor>& output = mOutputs.valueAt(i);
        if (findAppSinkMix(output) != nullptr &&
            output->supportedDevices().getDevice(device.mType, address, AUDIO_FORMAT_DEFAULT) !=
                    nullptr) {
            return output;
        }
    }
    return nullptr;
}

status_t AudioPolicyManager::releaseAppSinkDevice(const AudioDeviceTypeAddr& device) {
    const sp<SwAudioOutputDescriptor> output = findAppSinkOutput(device);
    if (output == nullptr) {
        ALOGE("%s: no app sink output plays on %s", __func__, device.toString().c_str());
        return BAD_VALUE;
    }
    const sp<AudioPolicyMix> mix = findAppSinkMix(output);
    for (const sp<TrackClientDescriptor>& client : output->getClientIterable()) {
        if (mix->releaseUid(client->uid())) {
            ALOGW("%s: uid %d plays on its normal output from now on, its app sink device of "
                  "mix %s was released", __func__, client->uid(), mix->mDeviceAddress.c_str());
        }
    }
    closeOutputsWhere([&mix](const sp<SwAudioOutputDescriptor>& desc) {
        const auto clients = desc->getClientIterable();
        return findAppSinkMix(desc) == mix &&
               std::any_of(clients.begin(), clients.end(),
                           [&mix](const sp<TrackClientDescriptor>& client) {
                               return mix->hasReleasedUid(client->uid());
                           });
    });
    return NO_ERROR;
}

std::optional<String8> AudioPolicyManager::getAppSinkDeviceMixRegId(
        const AudioDeviceTypeAddr& device) const {
    const sp<SwAudioOutputDescriptor> output = findAppSinkOutput(device);
    if (output == nullptr) {
        return std::nullopt;
    }
    return findAppSinkMix(output)->mDeviceAddress;
}

void AudioPolicyManager::onAppSinkOutputClosed(const sp<SwAudioOutputDescriptor>& output) {
    const sp<AudioPolicyMix> mix = findAppSinkMix(output);
    if (mix == nullptr) {
        return;
    }
    mix->forgetOutput(output->getId());
    const sp<DeviceDescriptor> device =
            mPolicyMixes.getDeviceAndMixForOutput(output, mAvailableOutputDevices);
    disconnectAppSinkDevice(device);
    mpClientInterface->onAppSinkDeviceRemoved(mix->mDeviceAddress, device->getDeviceTypeAddr());
}

void AudioPolicyManager::closeAppSinkOutputWithoutClients(
        const sp<SwAudioOutputDescriptor>& output) {
    if (output->mIoHandle != AUDIO_IO_HANDLE_NONE && output->getClientCount() == 0 &&
        findAppSinkMix(output) != nullptr) {
        closeOutput(output->mIoHandle);
    }
}

}  // namespace android
