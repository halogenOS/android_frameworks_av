/*
 * SPDX-FileCopyrightText: The halogenOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

package custom.media.audio_information;

/**
 * Why an output path does not deliver its source samples unchanged.
 *
 * @hide
 */
@Backing(type="int")
enum BitPerfectReason {
    /** The thread sums its tracks in a mixer. */
    MIXER_STAGE,
    /** More than one track is audible. */
    MULTIPLE_TRACKS,
    /** An audible track plays at a rate other than the output rate. */
    RESAMPLING,
}
