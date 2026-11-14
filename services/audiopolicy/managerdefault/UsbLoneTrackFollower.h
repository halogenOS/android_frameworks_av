/*
 * SPDX-FileCopyrightText: The halogenOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <map>
#include <optional>

#include "LoneTrackFollowers.h"

namespace android {

/**
 * USB audio devices. A media track created while every track playing on the device belongs to the
 * same session gets the mixed output with formats reported by the HAL, opened at the sample rate
 * and format of the track if the HAL lists them for the device. The channel layout of the output
 * does not change. A media track that starts alone on that output at another format is created
 * again, and then gets that output at its own format.
 */
class UsbLoneTrackFollower : public LoneTrackFollower {
  public:
    explicit UsbLoneTrackFollower(LoneTrackOutputControl* outputControl)
        : mOutputControl(outputControl) {}

    const DeviceTypeSet& deviceTypes() const override { return getAudioDeviceOutAllUsbSet(); }

    bool switchStartingTrackToItsFormat(const SwAudioOutputCollection& outputs,
                                        const sp<SwAudioOutputDescriptor>& output,
                                        const sp<TrackClientDescriptor>& track) override;

    OutputForNewTrack prepareOutputForNewTrack(const SwAudioOutputCollection& outputs,
                                               const sp<DeviceDescriptor>& device,
                                               const NewTrackRequest& track) override;

    void onOutputClosed(audio_io_handle_t output) override;

    status_t returnToDefaultFormat(const SwAudioOutputCollection& outputs,
                                   const sp<DeviceDescriptor>& device) override;

  private:
    /** The output for a lone track at the sample rate and format of the track. */
    struct OutputForTrackFormat {
        sp<SwAudioOutputDescriptor> output;
        /** The config of {@link #output} at the sample rate and format of the track. */
        audio_config_base_t config;
        /** Whether {@link #output} is open at {@link #config}, or needs a reopen. */
        bool isOpenAtConfig;
    };

    /**
     * The first output by io handle among {@code outputs} routed to {@code device} that reopens
     * at the sample rate and format of a track of {@code session} and {@code trackConfig}, or
     * nothing where that output cannot play the track at that format. An output that needs a
     * reopen qualifies only while every track on it, playing or not, is of {@code session} and
     * {@code trackConfig}, as the old instance of a track created again is. It also does not
     * qualify where the HAL opened it at another format when asked for that format before.
     */
    std::optional<OutputForTrackFormat> findOutputForTrackFormat(
            const SwAudioOutputCollection& outputs, const sp<DeviceDescriptor>& device,
            audio_session_t session, const audio_config_base_t& trackConfig) const;

    LoneTrackOutputControl* const mOutputControl;
    /**
     * The format asked for when each open output was opened for a lone track. The HAL can open an
     * output at another format, and a track of that format then starts without another reopen.
     */
    std::map<audio_io_handle_t, audio_config_base_t> mConfigAskedForOutput;
};

}  // namespace android
