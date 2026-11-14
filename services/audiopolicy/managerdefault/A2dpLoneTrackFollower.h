/*
 * SPDX-FileCopyrightText: The halogenOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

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

    void follow(const sp<DeviceDescriptor>& device,
                const sp<TrackClientDescriptor>& track) override {
        mClient->onDeviceFormatRequested(device->getDeviceTypeAddr(), track->config());
    }

  private:
    AudioPolicyClientInterface* const mClient;
};

}  // namespace android
