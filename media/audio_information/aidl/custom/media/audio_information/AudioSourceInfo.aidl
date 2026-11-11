/*
 * SPDX-FileCopyrightText: The halogenOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

package custom.media.audio_information;

import custom.media.audio_information.AudioFormatInfo;

/** @hide */
parcelable AudioSourceInfo {
    AudioFormatInfo format;
    /** The track plays at a rate other than the output rate. */
    boolean resampling;
    /** The track plays at a volume above zero. */
    boolean audible;
    /** audio_output_flags_t names of the track, without their AUDIO_OUTPUT_FLAG_ prefix. */
    @utf8InCpp String[] outputFlags;
}
