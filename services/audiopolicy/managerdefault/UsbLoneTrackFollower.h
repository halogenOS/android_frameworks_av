/*
 * SPDX-FileCopyrightText: The halogenOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <map>

#include "LoneTrackFollowers.h"

namespace android {

/**
 * USB audio devices. When a media track starts alone on a mixed output of the device, the output
 * is reopened at the format of the track if the mix port lists that format among the formats the
 * HAL reports for the device. Preferred mixer attributes set by an app for the device come first.
 */
class UsbLoneTrackFollower : public LoneTrackFollower {
public:
    explicit UsbLoneTrackFollower(LoneTrackOutputControl* outputControl)
        : mOutputControl(outputControl) {}

    const DeviceTypeSet& deviceTypes() const override { return getAudioDeviceOutAllUsbSet(); }

    bool reopenForStartingTrack(const sp<SwAudioOutputDescriptor>& output,
                                const sp<TrackClientDescriptor>& track) override;

private:
    LoneTrackOutputControl* const mOutputControl;
    /**
     * The format asked for when each output was opened for a lone track. The HAL can open an
     * output at another format, and a track of that format then starts without another reopen.
     */
    std::map<audio_io_handle_t, audio_config_base_t> mConfigAskedForOutput;
};

}  // namespace android
