/*
 * SPDX-FileCopyrightText: The halogenOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

package custom.media.audio_information;

import custom.media.audio_information.AudioFormatInfo;

/** @hide */
parcelable MixerStage {
    /** The format the mixer writes for the output stream. */
    AudioFormatInfo output;
    /** The format the mixer sums the tracks in. */
    AudioFormatInfo accumulation;
}
