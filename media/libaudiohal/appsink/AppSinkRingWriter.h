/*
 * SPDX-FileCopyrightText: The halogenOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <type_traits>

#include <android-base/unique_fd.h>
#include <binder/MemoryHeapBase.h>
#include <error/Result.h>
#include <system/audio.h>

namespace android {

inline constexpr uint32_t kAppSinkRingLayoutVersion = 1;

// Bit of AppSinkRingHeader::flags: the frames come from the AudioFlinger mixer.
inline constexpr uint32_t kAppSinkRingFlagFromMixer = 1u << 0;

// Where the frames in a ring come from.
enum class AppSinkFrameSource {
    // The app's own bytes, unchanged.
    kApp,
    // The AudioFlinger mixer, which writes the app's track in the format of the output.
    kMixer,
};

struct AppSinkGain {
    float left;
    float right;
};

/**
 * Start of the shared memory of an app sink ring. The frames follow at byte `headerSize`:
 * `capacityFrames` frames of `frameSize` bytes each, in the format, sample rate and channel mask
 * below. `flags` says whether they are the app's own bytes or come from the mixer.
 *
 * Byte layout, little-endian as the device:
 *   0  u32 layoutVersion    kAppSinkRingLayoutVersion
 *   4  u32 headerSize       byte offset of the first frame
 *   8  u32 format           audio_format_t, linear PCM
 *  12  u32 sampleRate       Hz
 *  16  u32 channelMask      audio_channel_mask_t
 *  20  u32 frameSize        bytes per frame
 *  24  u32 capacityFrames   frames the ring holds
 *  28  u32 closed           0 while the stream is open, 1 once it closed; never back to 0
 *  32  u64 writePosition    frames written since the stream opened; only the writer stores it
 *  40  u64 readPosition     frames consumed since the stream opened; only the reader stores it
 *  48  u32 readerFutex      futex word the reader waits on
 *  52  u32 writerFutex      futex word the writer waits on
 *  56  u64 discardPosition  frames below it are dropped unread; only the writer stores it
 *  64  f32 leftGain         gain for what plays now; only the writer stores it
 *  68  f32 rightGain        stored together with leftGain as one 64-bit value
 *  72  u32 flags            bit 0 (kAppSinkRingFlagFromMixer): the frames come from the mixer
 *
 * Positions count frames and never wrap. Frame n lives at byte
 * headerSize + (n % capacityFrames) * frameSize. Positions are stored with release order and
 * loaded with acquire order.
 *
 * When the app seeks or the stream goes to standby, the frames the reader has not consumed yet
 * are dropped: the writer moves discardPosition to writePosition. The reader treats
 * max(readPosition, discardPosition) as consumed; writePosition minus that is the number of
 * frames still to play, never more than capacityFrames. The writer issues a release fence after
 * it stores discardPosition and may then overwrite dropped frames at once. So after copying frames
 * out, the reader issues an acquire fence (std::atomic_thread_fence(std::memory_order_acquire),
 * in Rust fence(Ordering::Acquire)), loads discardPosition again and does not play the copied
 * frames below it.
 *
 * The writer never scales the frames. The reader applies the latest gain where it mixes, as a
 * sound card applies its hardware volume to what plays now, mapped to the channels as
 * StreamOutHalAidl::setVolume maps it: a single channel takes the mean of both, otherwise channel
 * 0 takes leftGain, channel 1 rightGain and every further channel the mean. The gain holds the
 * app's own volume, volume shapers such as ducking and fades, playback restriction, master
 * volume, master mute and balance. It is 1 for both until the stream first gets a volume, and
 * stays 1 when the frames come from the mixer, which has applied the volume to them.
 *
 * Without kAppSinkRingFlagFromMixer the frames are the bytes the app wrote, in the app's own
 * format. With it, they come from the AudioFlinger mixer in the format the owner of the mix
 * registered: the app's track resampled, converted and mixed with its volume, and silence where
 * the app gave no frames in time and during the standby delay after the app stops.
 *
 * Waiting uses FUTEX_WAIT and FUTEX_WAKE without FUTEX_PRIVATE_FLAG, as the memory is shared
 * between processes. The writer adds 1 to readerFutex and wakes it after it stores writePosition
 * or discardPosition and when the ring closes. The reader adds 1 to writerFutex and wakes it
 * after it stores readPosition. To wait, a side loads its futex word, then checks closed and the
 * positions, and waits only while the futex word still holds the value it loaded. A full ring
 * makes the writer wait until the reader consumes frames, so the reader paces the app.
 */
struct alignas(64) AppSinkRingHeader {
    uint32_t layoutVersion;
    uint32_t headerSize;
    uint32_t format;
    uint32_t sampleRate;
    uint32_t channelMask;
    uint32_t frameSize;
    uint32_t capacityFrames;
    std::atomic<uint32_t> closed{0};
    std::atomic<uint64_t> writePosition{0};
    std::atomic<uint64_t> readPosition{0};
    std::atomic<uint32_t> readerFutex{0};
    std::atomic<uint32_t> writerFutex{0};
    std::atomic<uint64_t> discardPosition{0};
    std::atomic<AppSinkGain> gain{AppSinkGain{.left = 1.0f, .right = 1.0f}};
    uint32_t flags;
};

static_assert(std::atomic<uint32_t>::is_always_lock_free &&
                      std::atomic<uint64_t>::is_always_lock_free &&
                      std::atomic<AppSinkGain>::is_always_lock_free,
              "processes share the ring, so its atomics cannot use process-local locks");
static_assert(std::is_standard_layout_v<AppSinkRingHeader>);
static_assert(offsetof(AppSinkRingHeader, closed) == 28);
static_assert(offsetof(AppSinkRingHeader, writePosition) == 32);
static_assert(offsetof(AppSinkRingHeader, readPosition) == 40);
static_assert(offsetof(AppSinkRingHeader, readerFutex) == 48);
static_assert(offsetof(AppSinkRingHeader, writerFutex) == 52);
static_assert(offsetof(AppSinkRingHeader, discardPosition) == 56);
static_assert(offsetof(AppSinkRingHeader, gain) == 64 && offsetof(AppSinkGain, right) == 4);
static_assert(offsetof(AppSinkRingHeader, flags) == 72);
static_assert(sizeof(AppSinkRingHeader) == 128);

/**
 * The writing side of an app sink ring. It owns the shared memory, which one client process maps
 * through a duplicate of its file descriptor, and closes the ring when it is destroyed.
 */
class AppSinkRingWriter {
  public:
    static error::Result<std::unique_ptr<AppSinkRingWriter>> create(
            const audio_config_base_t& config, size_t frameSize, uint64_t capacityFrames,
            AppSinkFrameSource frameSource);

    AppSinkRingWriter(sp<MemoryHeapBase> memory, AppSinkRingHeader& header);
    AppSinkRingWriter(const AppSinkRingWriter&) = delete;
    AppSinkRingWriter& operator=(const AppSinkRingWriter&) = delete;
    ~AppSinkRingWriter();

    // Copies the frames into the ring, waiting while it is full until the reader consumes
    // frames. Returns the number of frames copied: all of them, or fewer once the ring closed.
    size_t write(const uint8_t* frames, size_t frameCount);

    // Frames the reader consumed or that were dropped, never more than were written.
    uint64_t readPosition() const;

    // Drops the frames the reader has not consumed yet. Returns the read position after the drop.
    uint64_t discardUnread();

    void setGain(AppSinkGain gain);

    uint32_t capacityFrames() const { return mCapacityFrames; }

    void close();

    error::Result<base::unique_fd> duplicateFd() const;

  private:
    std::optional<uint64_t> waitForFreeFrames();
    void copyIn(const uint8_t* frames, size_t frameCount);

    const sp<MemoryHeapBase> mMemory;
    AppSinkRingHeader& mHeader;
    uint8_t* const mFrames;
    const size_t mFrameSize;
    const uint32_t mCapacityFrames;
    // The writer's own count, as the reader can write to the shared one.
    std::atomic<uint64_t> mWritePosition{0};
};

}  // namespace android
