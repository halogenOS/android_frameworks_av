/*
 * SPDX-FileCopyrightText: The halogenOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <memory>
#include <optional>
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
     * Switches {@code device} to the format of {@code track} where the device takes that format
     * while {@code track} plays. Called when {@code track}, a media track of linear PCM, is the
     * only track playing on {@code device}.
     */
    virtual void follow(const sp<DeviceDescriptor>& /*device*/,
                        const sp<TrackClientDescriptor>& /*track*/) {}

    /**
     * Reopens {@code output} at the format of {@code track} where the device of {@code output}
     * takes that format. Called when {@code track}, a media track of linear PCM, starts on
     * {@code output} as the only track playing on its device, before {@link #follow}. Returns
     * whether {@code output} was closed for that, so that {@code track} starts again on the
     * reopened output.
     */
    virtual bool reopenForStartingTrack(const sp<SwAudioOutputDescriptor>& /*output*/,
                                        const sp<TrackClientDescriptor>& /*track*/) {
        return false;
    }
};

/**
 * Recognises a media track that plays alone on a device, and passes that track to the group of
 * outputs that handles that device.
 */
class LoneTrackFollowers {
public:
    /** Adds a group of outputs. A device type belongs to one group at most. */
    void add(std::unique_ptr<LoneTrackFollower> follower);

    /**
     * Called once a track started on {@code output}, one of {@code outputs}. Returns whether
     * {@code output} was reopened at the format of that track, which then starts again on the
     * reopened output.
     */
    bool onTrackStarted(const SwAudioOutputCollection& outputs,
                        const sp<SwAudioOutputDescriptor>& output) const;

    /** Called once a track stopped on {@code output}, one of {@code outputs}. */
    void onTrackStopped(const SwAudioOutputCollection& outputs,
                        const sp<SwAudioOutputDescriptor>& output) const;

private:
    /** A media track of linear PCM that plays alone on a device, and the group that handles it. */
    struct LoneMediaTrack {
        LoneTrackFollower* follower;
        sp<DeviceDescriptor> device;
        sp<TrackClientDescriptor> track;
    };

    std::optional<LoneMediaTrack> findLoneMediaTrack(
            const SwAudioOutputCollection& outputs,
            const sp<SwAudioOutputDescriptor>& output) const;

    LoneTrackFollower* findFollower(audio_devices_t deviceType) const;

    std::vector<std::unique_ptr<LoneTrackFollower>> mFollowers;
};

} // namespace android
