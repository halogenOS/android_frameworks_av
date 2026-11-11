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
    /** The audible track has a sample format other than the output format. */
    FORMAT_CONVERSION,
    /** The audible track has float samples, which the mixer clamps above +3 dB. */
    FLOAT_SAMPLES,
    /** The audible track plays at a speed or pitch other than normal. */
    TIME_STRETCH,
    /** The audible track has a channel layout other than the output layout. */
    CHANNEL_CONVERSION,
    /** The volume of the audible track is below maximum. */
    VOLUME_SCALING,
    /** An audio effect processes the output. */
    EFFECTS,
    /** An audio effect is attached to the output and none is enabled. */
    EFFECT_ATTACHED,
    /** Mono audio is on. */
    MONO_AUDIO,
    /** The left and right balance is not centered. */
    BALANCE,
}
