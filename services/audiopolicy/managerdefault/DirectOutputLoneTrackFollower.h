/*
 * SPDX-FileCopyrightText: The halogenOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <optional>
#include <vector>

#include <media/AudioCommonTypes.h>

#include "LoneTrackFollowers.h"

namespace android {

/**
 * Wired headphones, USB-C analog adapters and the speaker. A media track created while no track
 * of another session plays on the device gets a direct output that plays the format of the
 * track, if the direct output plays the track as the mixed output does. A media track created
 * while a track of another session played, and then started alone on a mixed output for the
 * device, starts again on such a direct output. Tracks that need a mixed output play on the
 * mixed outputs, and so do all other tracks.
 */
class DirectOutputLoneTrackFollower : public LoneTrackFollower {
  public:
    explicit DirectOutputLoneTrackFollower(LoneTrackOutputControl* outputControl)
        : mOutputControl(outputControl) {}

    const DeviceTypeSet& deviceTypes() const override;

    bool switchStartingTrackToItsFormat(const SwAudioOutputCollection& outputs,
                                        const sp<SwAudioOutputDescriptor>& output,
                                        const sp<TrackClientDescriptor>& track) override;

    OutputForNewTrack prepareOutputForNewTrack(const SwAudioOutputCollection& outputs,
                                               const sp<DeviceDescriptor>& device,
                                               const NewTrackRequest& track) override;

    void onOutputFlagsRefused(const sp<DeviceDescriptor>& device,
                              const audio_config_base_t& config) override;

  private:
    /** An app whose track moved to a direct output by an invalidation at start. */
    struct AppMovedAtStart {
        audio_devices_t deviceType;
        uid_t uid;
        audio_config_base_t config;

        bool operator==(const AppMovedAtStart&) const = default;
    };

    /** A format that the HAL failed to open on a direct output for a device type. */
    struct RefusedFormat {
        audio_devices_t deviceType;
        audio_config_base_t config;

        bool operator==(const RefusedFormat&) const = default;
    };

    /**
     * Whether a direct output for {@code device} plays a track of {@code session} and
     * {@code config} unchanged, where {@code mixedOutput} changes its sample rate or format.
     */
    bool directOutputAvoidsConversion(const sp<DeviceDescriptor>& device,
                                      const sp<SwAudioOutputDescriptor>& mixedOutput,
                                      audio_session_t session,
                                      const audio_config_base_t& config) const;

    LoneTrackOutputControl* const mOutputControl;
    /**
     * The app moved last at start. A track of the same app and format that starts on a mixed
     * output, as an AAudio stream opened again after the invalidation, is not moved again at
     * start. prepareOutputForNewTrack does not read this memory.
     */
    std::optional<AppMovedAtStart> mAppMovedAtStart;
    /** The formats refused by the HAL. The device types and formats form a small fixed set. */
    std::vector<RefusedFormat> mRefusedFormats;
};

}  // namespace android
