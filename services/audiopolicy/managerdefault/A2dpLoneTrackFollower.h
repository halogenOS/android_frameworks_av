/*
 * SPDX-FileCopyrightText: The halogenOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <cstring>

#include <AudioProfileVectorHelper.h>
#include <HwModule.h>

#include "AudioPolicyInterface.h"
#include "LoneTrackFollowers.h"

namespace android {

/**
 * Bluetooth A2DP headsets. The Bluetooth stack sets the format of the A2DP codec, so the format of
 * the lone track goes to AudioService, which connects the headset and asks the Bluetooth stack for
 * that format.
 */
class A2dpLoneTrackFollower : public LoneTrackFollower {
  public:
    explicit A2dpLoneTrackFollower(AudioPolicyClientInterface* client) : mClient(client) {}

    const DeviceTypeSet& deviceTypes() const override { return getAudioDeviceOutAllA2dpSet(); }

    /**
     * Sends the request on every start, so that the Bluetooth stack decides the format. Only a
     * track whose format differs from the format of its output waits, since the output reopens
     * at the new format of the codec.
     */
    bool follow(const sp<DeviceDescriptor>& device, const sp<SwAudioOutputDescriptor>& output,
                const sp<TrackClientDescriptor>& track) override {
        mClient->onDeviceFormatRequested(device->getDeviceTypeAddr(), track->config(),
                                         track->portId());
        return output->getSamplingRate() != track->config().sample_rate ||
               output->getFormat() != track->config().format;
    }

    /**
     * Returns the highest PCM rate offered by the codec. An output of a Bluetooth audio module
     * opens again at the rate of the codec once the headset switches to that rate. Where the
     * primary module encodes A2DP in hardware offload, the output runs at the rate set by the
     * primary module, so it reports the rate at which it runs.
     */
    std::optional<uint32_t> findSampleRateReportedToApps(
            const sp<SwAudioOutputDescriptor>& output) const override {
        if (strcmp(output->mProfile->getModule()->getName(), AUDIO_HARDWARE_MODULE_ID_PRIMARY) ==
            0) {
            return std::nullopt;
        }
        return findHighestPcmSampleRate(output->devices()[0]->getAudioProfiles());
    }

  private:
    AudioPolicyClientInterface* const mClient;
};

}  // namespace android
