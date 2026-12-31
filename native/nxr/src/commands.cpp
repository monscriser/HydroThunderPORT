// NativeXRenderer - see commands.h.

#include "commands.h"
#include "device.h"

#include <rex/logging.h>
#include <rex/thread.h>

#include <algorithm>
#include <chrono>

#if defined(_M_X64) || defined(__x86_64__)
#include <immintrin.h>
#endif

namespace native_x_renderer {
namespace {

using Clock = std::chrono::steady_clock;

void Pause() {
#if defined(_M_X64) || defined(__x86_64__)
  _mm_pause();
#else
  std::this_thread::yield();
#endif
}

// Waits on a condition variable are bounded: a missed wake-up costs at most this long.
constexpr auto kWaitSlice = std::chrono::milliseconds(5);
// WaitConsumed spins only when the thread is at most this many commands from the target (D135).
constexpr uint64_t kSpinWithin = 8;

}  // namespace

CommandQueue::CommandQueue() = default;

CommandQueue::~CommandQueue() { Stop(); }

void CommandQueue::Start(bool threaded, Executor execute, Poller poll) {
  slots_.resize(kSlots);
  execute_ = execute;
  poll_ = poll;
  threaded_ = threaded;
  if (!threaded) return;
  running_.store(true, std::memory_order_release);
  thread_ = std::thread([this] { Run(); });
}

void CommandQueue::Stop() {
  if (!thread_.joinable()) return;
  stop_.store(true, std::memory_order_seq_cst);
  bool finished;
  {
    std::unique_lock lock(mutex_);
    produced_cv_.notify_all();
    finished = consumed_cv_.wait_for(lock, std::chrono::seconds(1), [this] { return finished_; });
  }
  // A thread stuck in the driver at exit is left to the process's end.
  if (finished) {
    thread_.join();
  } else {
    thread_.detach();
  }
}

// Whether draws alone wake the renderer's thread: some at a time. It keeps up with the game, and was woken for one or two of them, 27
// times a frame: on a handheld two cores went to sleep and up again for each. A present, or its own wait's limit, wakes it for fewer.
bool CommandQueue::Worth(uint64_t produced) const { return produced - consumed_.load(std::memory_order_relaxed) >= kWakeFor; }

Command& CommandQueue::Next() {
  uint64_t produced = produced_.load(std::memory_order_relaxed);
  // The last publish had no fence: had the renderer's thread gone to sleep just then without seeing it, it sleeps
  // now (D140).
  if (unfenced_) {
    unfenced_ = false;
    if (threaded_ && consumer_sleeping_.load(std::memory_order_relaxed) && Worth(produced)) {
      std::lock_guard lock(mutex_);
      produced_cv_.notify_one();
    }
  }
  if (threaded_ && produced - consumed_seen_ >= kSlots) {
    consumed_seen_ = consumed_.load(std::memory_order_acquire);
    if (produced - consumed_seen_ >= kSlots) {
      WaitConsumed(produced - kSlots + 1, producer_waits_, producer_wait_ns_);
      consumed_seen_ = consumed_.load(std::memory_order_acquire);
    }
  }
  Command& command = slots_[produced % kSlots];
  command.Reset();
  return command;
}

uint8_t* CommandQueue::Allocate(uint32_t size) {
  const uint64_t command = produced_.load(std::memory_order_relaxed);
  if (blocks_.empty() || kBlockSize - blocks_[block_].used < size) {
    const uint64_t consumed = consumed_.load(std::memory_order_acquire);
    auto free = [&](size_t i) { return blocks_[i].last < consumed; };
    size_t next = blocks_.empty() ? 0 : (block_ + 1) % blocks_.size();
    if (blocks_.empty() || !free(next)) {
      next = blocks_.empty() ? 0 : block_ + 1;
      blocks_.insert(blocks_.begin() + next, Block{std::make_unique_for_overwrite<uint8_t[]>(kBlockSize)});
    } else if (blocks_.size() > kKeptBlocks && free((next + 1) % blocks_.size())) {
      blocks_.erase(blocks_.begin() + next);
      next %= blocks_.size();
    }
    block_ = next;
    blocks_[block_].used = 0;
  }
  Block& block = blocks_[block_];
  uint8_t* bytes = block.bytes.get() + block.used;
  block.used += std::min((size + 15) & ~15u, kBlockSize - block.used);
  block.last = command;
  return bytes;
}

void CommandQueue::Publish(bool urgent) {
  uint64_t produced = produced_.load(std::memory_order_relaxed);
  if (!threaded_) {
    execute_(slots_[produced % kSlots]);
    produced_.store(produced + 1, std::memory_order_relaxed);
    consumed_.store(produced + 1, std::memory_order_relaxed);
    return;
  }
  if (urgent) {
    // Sequentially consistent with the renderer's thread going to sleep (Run): one of the two sees the other.
    produced_.store(produced + 1, std::memory_order_seq_cst);
  } else {
    // A draw (D140): a fence here waits for the line of produced_, which the renderer's thread reads after every
    // command, to come back from its core (with the stores before it); a plain store does not.
    produced_.store(produced + 1, std::memory_order_release);
  }
  unfenced_ = !urgent;
  if (consumer_sleeping_.load(std::memory_order_seq_cst) && (urgent || Worth(produced + 1))) {
    std::lock_guard lock(mutex_);
    produced_cv_.notify_one();
  }
#if defined(_M_X64) || defined(__x86_64__)
  // The next command's slot was last touched by the renderer's thread, a full queue ago: on its way while the game
  // runs until its next draw (D140).
  const char* next = reinterpret_cast<const char*>(&slots_[(produced + 1) % kSlots]);
  for (size_t i = 0; i < sizeof(Command); i += 64) _mm_prefetch(next + i, _MM_HINT_T0);
#endif
}

void CommandQueue::Wake() {
  if (!threaded_) return;
  wake_requested_.store(true, std::memory_order_seq_cst);
  if (consumer_sleeping_.load(std::memory_order_seq_cst)) {
    std::lock_guard lock(mutex_);
    produced_cv_.notify_one();
  }
}

const Command* CommandQueue::Peek(uint32_t ahead) const {
  if (!threaded_ || ahead >= kSlots) return nullptr;
  uint64_t index = running_index_ + ahead;
  if (index >= produced_.load(std::memory_order_acquire)) return nullptr;
  return &slots_[index % kSlots];
}

void CommandQueue::WaitIdle() {
  if (!threaded_) return;
  WaitConsumed(produced_.load(std::memory_order_seq_cst), gate_waits_, gate_wait_ns_);
}

void CommandQueue::WaitConsumed(uint64_t target, std::atomic<uint64_t>& waits, std::atomic<uint64_t>& wait_ns) {
  if (consumed_.load(std::memory_order_acquire) >= target || !running_.load(std::memory_order_acquire)) return;
  auto start = Clock::now();
  // A few commands away (the queue full, waiting for one slot): spin briefly before sleeping. Further behind (the
  // command processor's gate, WaitIdle, while the thread still has a frame's draws to run) the spin, about 0.1 ms,
  // ended in the sleep anyway: 13 % of the command processor's thread in Kameo (D135). Sleep at once then.
  const uint64_t behind = target - std::min(target, consumed_.load(std::memory_order_acquire));
  const uint32_t spins = behind <= kSpinWithin ? 4096 : 0;
  for (uint32_t i = 0; i < spins && consumed_.load(std::memory_order_acquire) < target; ++i) Pause();
  if (consumed_.load(std::memory_order_acquire) < target) {
    std::unique_lock lock(mutex_);
    while (running_.load(std::memory_order_acquire)) {
      // Ask the thread to wake us at `target`, then check: sequentially consistent with its store of
      // `consumed_` and its load of `wake_at_` (Run), so one of the two sees the other.
      uint64_t wake_at = wake_at_.load(std::memory_order_seq_cst);
      while (target < wake_at && !wake_at_.compare_exchange_weak(wake_at, target, std::memory_order_seq_cst)) {
      }
      if (consumed_.load(std::memory_order_seq_cst) >= target) break;
      consumed_cv_.wait_for(lock, kWaitSlice);
    }
  }
  waits.fetch_add(1, std::memory_order_relaxed);
  wait_ns.fetch_add(uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start).count()),
                    std::memory_order_relaxed);
}

CommandQueue::Waits CommandQueue::Take(std::atomic<uint64_t>& waits, std::atomic<uint64_t>& wait_ns) {
  Waits result;
  result.count = waits.exchange(0, std::memory_order_relaxed);
  result.ms = double(wait_ns.exchange(0, std::memory_order_relaxed)) / 1e6;
  return result;
}

void CommandQueue::Run() {
  rex::thread::set_current_thread_name("NativeXRenderer");
  SetThreadRole(false);
  uint64_t consumed = consumed_.load(std::memory_order_relaxed);
  uint64_t available = consumed;  // the last reading of produced_: its line stays with the game's thread meanwhile
  while (!stop_.load(std::memory_order_acquire)) {
    if (available == consumed) available = produced_.load(std::memory_order_acquire);
    if (available == consumed) {
      // Empty: spin briefly (the game's thread is usually inside its next call), then sleep.
      for (uint32_t i = 0; i < 1024 && produced_.load(std::memory_order_acquire) == consumed; ++i) Pause();
      if (produced_.load(std::memory_order_acquire) == consumed) {
        std::unique_lock lock(mutex_);
        consumer_sleeping_.store(true, std::memory_order_seq_cst);
        // Sequentially consistent with Wake: one of the two sees the other.
        while (produced_.load(std::memory_order_seq_cst) == consumed && !stop_.load(std::memory_order_acquire) &&
               !wake_requested_.load(std::memory_order_seq_cst)) {
          produced_cv_.wait_for(lock, kWaitSlice);
          if (poll_) break;  // the poller also runs every slice
        }
        consumer_sleeping_.store(false, std::memory_order_relaxed);
      }
      if (poll_) {
        wake_requested_.store(false, std::memory_order_relaxed);
        poll_();
      }
      continue;
    }
    running_index_ = consumed;
    execute_(slots_[consumed % kSlots]);
    ++consumed;
    // The full fence only every eighth command and at the queue's end: it waits for everything the draw wrote to
    // write-combined memory. A waiter that asks to be woken between two (WaitConsumed) is seen at the next.
    const bool fence = !g_lean_draws.load(std::memory_order_relaxed) || !(consumed & 7) || available == consumed;
    consumed_.store(consumed, fence ? std::memory_order_seq_cst : std::memory_order_release);
    if (consumed >= wake_at_.load(std::memory_order_seq_cst)) {
      std::lock_guard lock(mutex_);
      wake_at_.store(UINT64_MAX, std::memory_order_seq_cst);
      consumed_cv_.notify_all();
    }
  }
  std::lock_guard lock(mutex_);
  running_.store(false, std::memory_order_release);
  finished_ = true;
  consumed_cv_.notify_all();
}

}  // namespace native_x_renderer
