/*
 * SPDX-FileCopyrightText: The halogenOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

package custom.media.audio_information;

import custom.media.audio_information.AudioEffectInfo;
import custom.media.audio_information.AudioFormatInfo;
import custom.media.audio_information.AudioPathType;
import custom.media.audio_information.AudioSourceInfo;
import custom.media.audio_information.BitPerfectReason;
import custom.media.audio_information.MixerStage;

/** @hide */
parcelable AudioPathInfo {
    int ioHandle;
    AudioPathType pathType;
    /** audio_output_flags_t names of the output stream, without their AUDIO_OUTPUT_FLAG_ prefix. */
    @utf8InCpp String[] outputFlags;
    /** Present for the path types that mix: MIXER, DUPLICATING, SPATIALIZER and BIT_PERFECT. */
    @nullable MixerStage mixer;
    AudioFormatInfo hardwareFormat;
    /** Not set for MMAP paths, which report no thread latency. */
    int latencyMs;
    AudioEffectInfo[] effects;
    /** The audio_port_handle_t of each sink in the thread's patch, the id of AudioDeviceInfo. */
    int[] sinkPortIds;
    /** The active client tracks, in no particular order. */
    AudioSourceInfo[] sources;
    boolean playing;
    /** AudioFlinger streams the samples of one track to the output unchanged. */
    boolean bitPerfect;
    int audibleTrackCount;
    /** Empty when bitPerfect is set. */
    BitPerfectReason[] bitPerfectReasons;
}
