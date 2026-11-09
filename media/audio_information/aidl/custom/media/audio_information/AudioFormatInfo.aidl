/*
 * SPDX-FileCopyrightText: The halogenOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

package custom.media.audio_information;

import custom.media.audio_information.PcmSampleInfo;

/** @hide */
parcelable AudioFormatInfo {
    int sampleRateHz;
    int channelCount;
    /** The audio_format_t name without its AUDIO_FORMAT_ prefix, e.g. "AAC_LC". */
    @utf8InCpp String encoding;
    /** Absent for encodings other than linear PCM. */
    @nullable PcmSampleInfo pcm;
}
