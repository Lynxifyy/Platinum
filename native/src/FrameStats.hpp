#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace platinum {

struct FrameSnapshot {
  double fps = 0.0;
  double ms = 0.0;
  double low1 = 0.0;
  double low01 = 0.0;
  double minFps = 0.0;
  double maxFps = 0.0;
  double avgFps = 0.0;
  double p50ms = 0.0;
  double p95ms = 0.0;
  double p99ms = 0.0;
  double jitterMs = 0.0;
  int hitchesPerMin = 0;
  std::uint64_t frames = 0;
  double sessionSeconds = 0.0;
};

/**
 * Render-thread-only frame-time ring. No locks: onFrame() and snapshot() are
 * called from the same render callback, and the launcher's HUD thread never
 * reads this object directly.
 */
class FrameStats {
public:
  static constexpr std::size_t kWindow = 240;
  static constexpr std::size_t kSortEvery = 30;

  void onFrame(long long nowUs) {
    if (mLastUs != 0 && nowUs > mLastUs) {
      const long long dt = nowUs - mLastUs;
      // A multi-second gap is a pause, not a frame; recording it would poison
      // the averages for the next four seconds.
      if (dt > 0 && dt < 2'000'000) {
        mRing[mNext] = dt;
        mNext = (mNext + 1) % kWindow;
        if (mCount < kWindow) ++mCount;
        ++mFrames;
        mLastDt = dt;
      }
    }
    if (mStartUs == 0) mStartUs = nowUs;
    mLastUs = nowUs;
    mNowUs = nowUs;
    if (++mSinceSort >= kSortEvery) {
      mSinceSort = 0;
      recompute();
    }
  }

  FrameSnapshot snapshot() const { return mSnap; }

  const std::array<long long, kWindow>& ring() const { return mRing; }
  std::size_t count() const { return mCount; }
  std::size_t next() const { return mNext; }
  long long lastDtUs() const { return mLastDt; }

  void reset() {
    mRing.fill(0);
    mCount = 0;
    mNext = 0;
    mLastUs = 0;
    mStartUs = 0;
    mNowUs = 0;
    mLastDt = 0;
    mFrames = 0;
    mSinceSort = 0;
    mSnap = {};
  }

private:
  std::size_t oldestIndex() const {
    return (mNext + kWindow - mCount) % kWindow;
  }

  void recompute() {
    if (mCount == 0) return;

    long long sum = 0;
    long long minUs = 0;
    long long maxUs = 0;
    for (std::size_t i = 0; i < mCount; ++i) {
      const long long dt = mRing[(oldestIndex() + i) % kWindow];
      sum += dt;
      if (i == 0 || dt < minUs) minUs = dt;
      if (dt > maxUs) maxUs = dt;
    }
    const long long avgUs = sum / static_cast<long long>(mCount);

    std::array<long long, kWindow> sorted{};
    for (std::size_t i = 0; i < mCount; ++i) {
      sorted[i] = mRing[(oldestIndex() + i) % kWindow];
    }
    std::sort(sorted.begin(), sorted.begin() + static_cast<std::ptrdiff_t>(mCount));

    const std::size_t p50 = mCount * 50 / 100;
    const std::size_t p95 = std::min(mCount - 1, mCount * 95 / 100);
    const std::size_t p99 = std::min(mCount - 1, mCount * 99 / 100);

    double variance = 0.0;
    for (std::size_t i = 0; i < mCount; ++i) {
      const double d = static_cast<double>(mRing[(oldestIndex() + i) % kWindow] - avgUs);
      variance += d * d;
    }
    variance /= static_cast<double>(mCount);

    std::size_t hitches = 0;
    const long long hitchThreshold = sorted[p50] * 2;
    for (std::size_t i = 0; i < mCount; ++i) {
      if (sorted[i] > hitchThreshold) ++hitches;
    }

    mSnap.frames = mFrames;
    mSnap.ms = static_cast<double>(avgUs) / 1000.0;
    mSnap.fps = avgUs > 0 ? 1'000'000.0 / static_cast<double>(avgUs) : 0.0;
    mSnap.avgFps = mSnap.fps;
    mSnap.minFps = maxUs > 0 ? 1'000'000.0 / static_cast<double>(maxUs) : 0.0;
    mSnap.maxFps = minUs > 0 ? 1'000'000.0 / static_cast<double>(minUs) : 0.0;
    mSnap.p50ms = static_cast<double>(sorted[p50]) / 1000.0;
    mSnap.p95ms = static_cast<double>(sorted[p95]) / 1000.0;
    mSnap.p99ms = static_cast<double>(sorted[p99]) / 1000.0;
    mSnap.low1 = sorted[p99] > 0 ? 1'000'000.0 / static_cast<double>(sorted[p99]) : 0.0;
    mSnap.low01 = maxUs > 0 ? 1'000'000.0 / static_cast<double>(maxUs) : 0.0;
    mSnap.jitterMs = std::sqrt(variance) / 1000.0;
    mSnap.hitchesPerMin =
        sum > 0 ? static_cast<int>((static_cast<double>(hitches) * 60'000'000.0) /
                                   static_cast<double>(sum))
                : 0;
    mSnap.sessionSeconds =
        mStartUs > 0 ? static_cast<double>(mNowUs - mStartUs) / 1'000'000.0 : 0.0;
  }

  std::array<long long, kWindow> mRing{};
  std::size_t mCount = 0;
  std::size_t mNext = 0;
  long long mLastUs = 0;
  long long mStartUs = 0;
  long long mNowUs = 0;
  long long mLastDt = 0;
  std::uint64_t mFrames = 0;
  std::size_t mSinceSort = 0;
  FrameSnapshot mSnap{};
};

} // namespace platinum
