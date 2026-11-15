/*
 * SPDX-FileCopyrightText: The halogenOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <variant>
#include <vector>

#include <AudioOutputDescriptor.h>
#include <AudioPolicyMix.h>
#include <DeviceDescriptor.h>
#include <media/AudioContainers.h>
#include <media/AudioDeviceTypeAddr.h>
#include <system/audio.h>

namespace android {

/** A track that a client creates, and the output that audio policy picks for it. */
struct NewTrackRequest {
    audio_session_t session;
    audio_usage_t usage;
    audio_config_base_t config;
    /** The output flags that the client asks for. */
    audio_output_flags_t flags;
    /** Whether the track needs a mixed output. A track needs one after the app changes its rate. */
    bool needsMixedOutput;
    /** Whether audio policy spatializes the track for {@link #flags}. */
    bool isSpatialized;
    /**
     * The output that audio policy picks for {@link #flags}, or null where it finds none. A
     * follower gets only requests with a mixed output.
     */
    sp<SwAudioOutputDescriptor> output;
};

/** The new track plays on the output picked for it in its request. */
struct KeepPickedOutput {};

/** The new track plays on {@link #output}, opened by a group at the format of the track. */
struct PlayOnOutput {
    sp<SwAudioOutputDescriptor> output;
};

/** Audio policy picks the output for the new track again, with {@link #flags}. */
struct PickWithFlags {
    audio_output_flags_t flags;
};

/**
 * Audio policy picks the output for the new track again with the flags of the client, because a
 * group closed an output that audio policy can have picked first.
 */
struct PickAgain {};

/** Where audio policy plays a new track after a group of outputs prepares outputs for it. */
using OutputForNewTrack = std::variant<KeepPickedOutput, PlayOnOutput, PickWithFlags, PickAgain>;

/** One handler for each alternative of OutputForNewTrack, for std::visit. */
template <typename... Handlers>
struct OutputForNewTrackHandlers : Handlers... {
    using Handlers::operator()...;
};
template <typename... Handlers>
OutputForNewTrackHandlers(Handlers...) -> OutputForNewTrackHandlers<Handlers...>;

/** The calls into audio policy that a group of outputs makes. */
class LoneTrackOutputControl {
  public:
    virtual ~LoneTrackOutputControl() = default;

    /** Returns whether an app has set preferred mixer attributes for {@code device}. */
    virtual bool hasPreferredMixerAttributes(const sp<DeviceDescriptor>& device) const = 0;

    /**
     * Returns whether {@code session} has a haptic generator effect. Audio policy plays the
     * tracks of such a session on the output of that effect.
     */
    virtual bool hasHapticGenerator(audio_session_t session) const = 0;

    /**
     * Reopens {@code output} at {@code config}, or at the default format where the HAL fails to
     * open {@code config}. Closing {@code output} invalidates the tracks on it. Returns the
     * reopened output, or null where the HAL opens neither.
     */
    virtual sp<SwAudioOutputDescriptor> reopenOutputForLoneTrack(
            const sp<SwAudioOutputDescriptor>& output, const audio_config_base_t& config) = 0;

    /**
     * Reopens {@code output} at the default format. Closing {@code output} invalidates the tracks
     * on it. Returns an error where the HAL fails to open it again.
     */
    virtual status_t reopenOutputAtDefaultFormat(const sp<SwAudioOutputDescriptor>& output) = 0;

    /** Closes every output that {@code matches}, which invalidates the tracks on them. */
    virtual void closeOutputsWhere(
            const std::function<bool(const sp<SwAudioOutputDescriptor>&)>& matches) = 0;

    /**
     * Returns whether a track of {@code session} and {@code config} sounds the same on a direct
     * output for {@code devices} as on a mixed output. That needs a direct output profile
     * reported by the HAL for {@code devices} that lists {@code config} and that another session
     * does not use, mono audio turned off, and an output mix and {@code session} without effects
     * that process audio.
     */
    virtual bool canMoveTrackToDirectOutput(const DeviceVector& devices, audio_session_t session,
                                            const audio_config_base_t& config) const = 0;

    /**
     * Sets the sample rate that {@code output} reports to apps, or the rate at which
     * {@code output} runs for nullopt.
     */
    virtual status_t setSampleRateReportedToApps(const sp<SwAudioOutputDescriptor>& output,
                                                 std::optional<uint32_t> sampleRate) = 0;

    /** Called when the start of one or more tracks stops waiting for the format of its device. */
    virtual void onTrackStartWaitsEnded() = 0;
};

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
     * Switches {@code device} to the format of {@code track} where the device supports that format
     * while {@code track} plays on {@code output}. Called when {@code track}, a media track of
     * linear PCM, is the only track playing on {@code device}. Returns whether a start of
     * {@code track} waits until the request for that format is done, which
     * LoneTrackFollowers#onDeviceFormatRequestDone reports, so that the track starts on the output
     * reopened at that format.
     */
    virtual bool follow(const sp<DeviceDescriptor>& /*device*/,
                        const sp<SwAudioOutputDescriptor>& /*output*/,
                        const sp<TrackClientDescriptor>& /*track*/) {
        return false;
    }

    /**
     * Returns whether {@code track} moves to an output that plays the format of {@code track},
     * where the device attached to {@code output} supports that format. Called when
     * {@code track}, a media track of linear PCM that a group may move, has started on
     * {@code output}, one of {@code outputs}, as the only track playing on the device attached to
     * {@code output}, before {@link #follow}. Audio policy then invalidates {@code track}, and the
     * client creates it again, which calls {@link #prepareOutputForNewTrack} with the session and
     * format of {@code track}.
     */
    virtual bool switchStartingTrackToItsFormat(const SwAudioOutputCollection& /*outputs*/,
                                                const sp<SwAudioOutputDescriptor>& /*output*/,
                                                const sp<TrackClientDescriptor>& /*track*/) {
        return false;
    }

    /**
     * Prepares {@code outputs} for {@code track}, a new track on {@code device}, and returns
     * where audio policy plays {@code track}. Called for a media track of linear PCM that a group
     * may move, on a mixed output, while only tracks of its session play on {@code device}.
     */
    virtual OutputForNewTrack prepareOutputForNewTrack(const SwAudioOutputCollection& /*outputs*/,
                                                       const sp<DeviceDescriptor>& /*device*/,
                                                       const NewTrackRequest& /*track*/) {
        return {};
    }

    /**
     * Called when audio policy fails to open an output with the flags returned by
     * {@link #prepareOutputForNewTrack} for a new track of {@code config} on {@code device}, and
     * opens the output chosen for the flags requested by the client.
     */
    virtual void onOutputFlagsRefused(const sp<DeviceDescriptor>& /*device*/,
                                      const audio_config_base_t& /*config*/) {}

    /** Called when audio policy closes {@code output}. */
    virtual void onOutputClosed(audio_io_handle_t /*output*/) {}

    /**
     * Returns {@code device} from the format of a lone track to its default format. Called when
     * {@code device} stops switching format while it is connected, after the outputs playing a
     * moved track on it are closed.
     */
    virtual status_t returnToDefaultFormat(const SwAudioOutputCollection& /*outputs*/,
                                           const sp<DeviceDescriptor>& /*device*/) {
        return NO_ERROR;
    }

    /**
     * Returns the sample rate that {@code output}, a mixed output routed to one device of this
     * group, reports to apps, so that a player that converts the source it plays makes that
     * rate. Returns nullopt where {@code output} reports the rate at which it runs.
     */
    virtual std::optional<uint32_t> findSampleRateReportedToApps(
            const sp<SwAudioOutputDescriptor>& /*output*/) const {
        return std::nullopt;
    }
};

/**
 * Recognises a media track that plays alone on a device, and passes that track to the group of
 * outputs that handles that device.
 */
class LoneTrackFollowers {
  public:
    explicit LoneTrackFollowers(LoneTrackOutputControl* outputControl)
        : mOutputControl(outputControl) {}

    /** Adds a group of outputs. A device type belongs to one group at most. */
    void add(std::unique_ptr<LoneTrackFollower> follower);

    /** The device types handled by the groups. */
    DeviceTypeSet deviceTypes() const;

    /**
     * Sets whether the group that handles {@code device} switches it to the format of a lone
     * track. The setting applies whether {@code device} is connected or not. A device that was
     * never set switches.
     */
    void setFormatSwitchingEnabled(const AudioDeviceTypeAddr& device, bool enabled);

    /**
     * Returns the connected {@code device} from the format of a lone track to its default format:
     * closes the outputs playing a moved track on it, then lets the group that handles it reopen
     * its outputs. Returns an error where an output fails to open again.
     */
    status_t returnToDefaultFormat(const SwAudioOutputCollection& outputs,
                                   const sp<DeviceDescriptor>& device);

    /**
     * Called once a track started on {@code output}, one of {@code outputs}. Returns whether
     * that track moves to an output that plays its format, which needs the track invalidated so
     * that the client creates it again. Only a track that {@link #mayMoveTrack} accepts moves.
     * The start of a track that is still on {@code output} waits where the group asks for it.
     */
    bool onTrackStarted(const SwAudioOutputCollection& outputs,
                        const sp<SwAudioOutputDescriptor>& output);

    /**
     * Whether the start of the track {@code portId} waits until the format request for the track
     * is done, or until the output of the track closes.
     */
    bool isTrackStartWaiting(audio_port_handle_t portId) const;

    /** Ends the wait of the start of the track {@code portId}, whose format request is done. */
    void onDeviceFormatRequestDone(audio_port_handle_t portId);

    /** Called once a track stopped on {@code output}, one of {@code outputs}. */
    void onTrackStopped(const SwAudioOutputCollection& outputs,
                        const sp<SwAudioOutputDescriptor>& output) const;

    /**
     * Prepares {@code outputs} for {@code track}, a new track on {@code devices}, and returns
     * where audio policy plays {@code track}. A track for which audio policy picks no output or a
     * direct output uses that pick.
     */
    OutputForNewTrack prepareOutputForNewTrack(const SwAudioOutputCollection& outputs,
                                               const DeviceVector& devices,
                                               const NewTrackRequest& track) const;

    /**
     * Called when audio policy fails to open an output with the flags returned by
     * {@link #prepareOutputForNewTrack} for a new track of {@code config} on {@code devices}.
     */
    void onOutputFlagsRefused(const DeviceVector& devices, const audio_config_base_t& config) const;

    /**
     * Called when audio policy picks {@code output} with the flags returned by
     * {@link #prepareOutputForNewTrack}, where they differ from the flags of the client.
     */
    void onOutputPickedForMovedTrack(audio_io_handle_t output);

    /**
     * Called when audio policy closes {@code output}. Ends the wait of the start of each track on
     * {@code output}.
     */
    void onOutputClosed(audio_io_handle_t output);

    /**
     * Whether {@code output} plays a track that a group moved there. Closing such an output
     * restarts the track on a mixed output, where mono audio and effects of the output mix apply.
     */
    bool playsMovedTrack(const sp<SwAudioOutputDescriptor>& output) const;

    /**
     * Sends AudioFlinger the sample rate that {@code output} reports to apps: the rate that the
     * group handling the device of {@code output} finds, or the rate at which {@code output}
     * runs. Skips an output from which apps do not read the rate of a stream type. Called
     * whenever the devices of {@code output} change.
     */
    status_t updateSampleRateReportedToApps(const sp<SwAudioOutputDescriptor>& output) const;

    /**
     * Calls {@link #updateSampleRateReportedToApps} for each of {@code outputs}. Called whenever
     * the profiles of a device or the switching setting of a device change. Returns the first
     * error.
     */
    status_t updateSampleRatesReportedToApps(const SwAudioOutputCollection& outputs) const;

  private:
    /**
     * A media track of linear PCM that plays alone on a device, the output it plays on, and the
     * group that handles the device.
     */
    struct LoneMediaTrack {
        LoneTrackFollower* follower;
        sp<DeviceDescriptor> device;
        sp<SwAudioOutputDescriptor> output;
        sp<TrackClientDescriptor> track;
    };

    /**
     * Ends the wait of the start of each track whose port ID and output {@code matches}, and
     * notifies audio policy where a wait ends.
     */
    void endTrackStartWaitsWhere(
            const std::function<bool(audio_port_handle_t, audio_io_handle_t)>& matches);

    std::optional<LoneMediaTrack> findLoneMediaTrack(
            const SwAudioOutputCollection& outputs,
            const sp<SwAudioOutputDescriptor>& output) const;

    /**
     * Whether a group may move a track of {@code session} on {@code device} that asks for
     * {@code flags}: the track asks for the default mixed output and is not spatialized, an app
     * has not set preferred mixer attributes for {@code device}, and {@code session} does not
     * have a haptic generator effect.
     */
    bool mayMoveTrack(const sp<DeviceDescriptor>& device, audio_session_t session,
                      audio_output_flags_t flags, bool isSpatialized) const;

    LoneTrackFollower* findFollower(audio_devices_t deviceType) const;

    /**
     * The group that handles {@code devices}, or null unless {@code devices} is one device that
     * switches format.
     */
    LoneTrackFollower* findFollower(const DeviceVector& devices) const;

    LoneTrackOutputControl* const mOutputControl;
    std::vector<std::unique_ptr<LoneTrackFollower>> mFollowers;
    /** The open outputs picked for tracks with the flags returned by a group. */
    std::set<audio_io_handle_t> mOutputsOfMovedTracks;
    /** Devices that are not switched to the format of a lone track by the group handling them. */
    std::set<AudioDeviceTypeAddr> mDevicesWithSwitchingOff;
    /**
     * The output of each track whose start waits until the format request for the track is done,
     * by port ID of the track.
     */
    std::map<audio_port_handle_t, audio_io_handle_t> mOutputsOfWaitingTrackStarts;
};

}  // namespace android
