/*
 * SPDX-FileCopyrightText: The halogenOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <memory>
#include <vector>

#include <AudioOutputDescriptor.h>
#include <AudioPolicyMix.h>
#include <DeviceDescriptor.h>
#include <media/AudioContainers.h>
#include <system/audio.h>

namespace android {

/**
 * A group of outputs whose device can switch to the format of a media track that plays alone on
 * it, so that the device plays the track unchanged.
 */
class LoneTrackFollower {
public:
    virtual ~LoneTrackFollower() = default;

    /** The device types that this group of outputs handles. */
    virtual const DeviceTypeSet& deviceTypes() const = 0;

    /**
     * Switches {@code device} to {@code trackConfig} where the device takes that format. Called
     * when a media track of linear PCM {@code trackConfig} becomes the only track playing on
     * {@code device}.
     */
    virtual void follow(const sp<DeviceDescriptor>& device,
                        const audio_config_base_t& trackConfig) = 0;
};

/**
 * Recognises a media track that plays alone on a device, and passes its format to the group of
 * outputs that handles that device.
 */
class LoneTrackFollowers {
public:
    /** Adds a group of outputs. A device type belongs to one group at most. */
    void add(std::unique_ptr<LoneTrackFollower> follower);

    /** Called once a track started or stopped on {@code output}, one of {@code outputs}. */
    void onActiveTracksChanged(const SwAudioOutputCollection& outputs,
                               const sp<SwAudioOutputDescriptor>& output) const;

private:
    LoneTrackFollower* findFollower(audio_devices_t deviceType) const;

    std::vector<std::unique_ptr<LoneTrackFollower>> mFollowers;
};

} // namespace android
