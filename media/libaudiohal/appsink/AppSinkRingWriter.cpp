/*
 * SPDX-FileCopyrightText: The halogenOS Project
 * SPDX-License-Identifier: Apache-2.0
 */

#define LOG_TAG "AppSinkRingWriter"

#include "AppSinkRingWriter.h"

#include <fcntl.h>
#include <sys/mman.h>

#include <algorithm>
#include <cinttypes>
#include <climits>
#include <cstring>
#include <new>
#include <utility>

#include <audio_utils/futex.h>
#include <utils/Log.h>

namespace android {

namespace {

void notifyWaiters(std::atomic<uint32_t>& futex) {
    futex.fetch_add(1, std::memory_order_release);
    sys_futex(&futex, FUTEX_WAKE, INT_MAX, nullptr, nullptr, 0);
}

}  // namespace

error::Result<std::unique_ptr<AppSinkRingWriter>> AppSinkRingWriter::create(
        const audio_config_base_t& config, size_t frameSize, uint64_t capacityFrames,
        AppSinkFrameSource frameSource) {
    size_t framesBytes = 0;
    size_t totalBytes = 0;
    if (frameSize == 0 || capacityFrames == 0 || !std::in_range<uint32_t>(frameSize) ||
        !std::in_range<uint32_t>(capacityFrames) ||
        __builtin_mul_overflow(capacityFrames, frameSize, &framesBytes) ||
        __builtin_add_overflow(sizeof(AppSinkRingHeader), framesBytes, &totalBytes)) {
        ALOGE("%s: no ring can hold %" PRIu64 " frames of %zu bytes", __func__, capacityFrames,
              frameSize);
        return base::unexpected(BAD_VALUE);
    }
    auto memory = sp<MemoryHeapBase>::make(totalBytes, 0, "app sink ring");
    if (memory->getHeapID() < 0 || memory->getBase() == MAP_FAILED) {
        ALOGE("%s: cannot create %zu bytes of shared memory", __func__, totalBytes);
        return base::unexpected(NO_MEMORY);
    }
    auto* const header = new (memory->getBase()) AppSinkRingHeader{
            .layoutVersion = kAppSinkRingLayoutVersion,
            .headerSize = sizeof(AppSinkRingHeader),
            .format = static_cast<uint32_t>(config.format),
            .sampleRate = config.sample_rate,
            .channelMask = static_cast<uint32_t>(config.channel_mask),
            .frameSize = static_cast<uint32_t>(frameSize),
            .capacityFrames = static_cast<uint32_t>(capacityFrames),
            .flags = frameSource == AppSinkFrameSource::kMixer ? kAppSinkRingFlagFromMixer : 0u,
    };
    return std::make_unique<AppSinkRingWriter>(std::move(memory), *header);
}

AppSinkRingWriter::AppSinkRingWriter(sp<MemoryHeapBase> memory, AppSinkRingHeader& header)
    : mMemory(std::move(memory)),
      mHeader(header),
      mFrames(static_cast<uint8_t*>(mMemory->getBase()) + header.headerSize),
      mFrameSize(header.frameSize),
      mCapacityFrames(header.capacityFrames) {}

AppSinkRingWriter::~AppSinkRingWriter() {
    close();
}

size_t AppSinkRingWriter::write(const uint8_t* frames, size_t frameCount) {
    size_t copied = 0;
    while (copied < frameCount) {
        const std::optional<uint64_t> freeFrames = waitForFreeFrames();
        if (!freeFrames.has_value()) {
            break;
        }
        const size_t count = std::min<uint64_t>(*freeFrames, frameCount - copied);
        copyIn(frames + copied * mFrameSize, count);
        copied += count;
    }
    return copied;
}

std::optional<uint64_t> AppSinkRingWriter::waitForFreeFrames() {
    bool invalidReadPositionLogged = false;
    for (;;) {
        const uint32_t wakeups = mHeader.writerFutex.load(std::memory_order_acquire);
        if (mHeader.closed.load(std::memory_order_acquire) != 0) {
            return std::nullopt;
        }
        const uint64_t consumed =
                std::max(mHeader.readPosition.load(std::memory_order_acquire),
                         mHeader.discardPosition.load(std::memory_order_relaxed));
        const uint64_t unread = mWritePosition.load(std::memory_order_relaxed) - consumed;
        if (unread < mCapacityFrames) {
            return mCapacityFrames - unread;
        }
        if (unread > mCapacityFrames && !invalidReadPositionLogged) {
            ALOGE("%s: the reader stored a read position outside the written frames, waiting "
                  "until it stores a valid one", __func__);
            invalidReadPositionLogged = true;
        }
        sys_futex(&mHeader.writerFutex, FUTEX_WAIT, wakeups, nullptr, nullptr, 0);
    }
}

void AppSinkRingWriter::copyIn(const uint8_t* frames, size_t frameCount) {
    const uint64_t position = mWritePosition.load(std::memory_order_relaxed);
    const size_t offset = position % mCapacityFrames;
    const size_t untilEnd = std::min<size_t>(frameCount, mCapacityFrames - offset);
    std::memcpy(mFrames + offset * mFrameSize, frames, untilEnd * mFrameSize);
    std::memcpy(mFrames, frames + untilEnd * mFrameSize, (frameCount - untilEnd) * mFrameSize);
    mWritePosition.store(position + frameCount, std::memory_order_relaxed);
    mHeader.writePosition.store(position + frameCount, std::memory_order_release);
    notifyWaiters(mHeader.readerFutex);
}

uint64_t AppSinkRingWriter::readPosition() const {
    const uint64_t consumed = std::max(mHeader.readPosition.load(std::memory_order_acquire),
                                       mHeader.discardPosition.load(std::memory_order_relaxed));
    return std::min(consumed, mWritePosition.load(std::memory_order_relaxed));
}

uint64_t AppSinkRingWriter::discardUnread() {
    const uint64_t position = mWritePosition.load(std::memory_order_relaxed);
    mHeader.discardPosition.store(position, std::memory_order_release);
    std::atomic_thread_fence(std::memory_order_release);
    notifyWaiters(mHeader.readerFutex);
    return position;
}

void AppSinkRingWriter::setGain(AppSinkGain gain) {
    mHeader.gain.store(gain, std::memory_order_release);
}

void AppSinkRingWriter::close() {
    mHeader.closed.store(1, std::memory_order_release);
    notifyWaiters(mHeader.readerFutex);
    notifyWaiters(mHeader.writerFutex);
}

error::Result<base::unique_fd> AppSinkRingWriter::duplicateFd() const {
    base::unique_fd fd(fcntl(mMemory->getHeapID(), F_DUPFD_CLOEXEC, 0));
    if (!fd.ok()) {
        const status_t status = -errno;
        ALOGE("%s: cannot duplicate the descriptor of the ring: %s", __func__, strerror(errno));
        return base::unexpected(status);
    }
    return fd;
}

}  // namespace android
