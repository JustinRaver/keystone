// Threads that wait actively while a step is computed, because one step has several hundred short parallel parts.
#pragma once
#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <pthread.h>
#include <thread>
#include <vector>
class Pool {
 public:
  explicit Pool(int n) : N(n) {
    for (int i = 1; i < N; i++)
      T.emplace_back([this] {
        pthread_set_qos_class_self_np(QOS_CLASS_USER_INITIATED, 0);
        work();
      });
  }
  ~Pool() {
    {
      std::lock_guard<std::mutex> l(m);
      quit = true;
      awake = true;
    }
    cv.notify_all();
    round.fetch_add(1);
    for (auto& t : T) t.join();
  }
  void wake() {
    {
      std::lock_guard<std::mutex> l(m);
      awake = true;
    }
    cv.notify_all();
  }
  void rest() {
    std::lock_guard<std::mutex> l(m);
    awake = false;
  }
  template <class F>
  void run(int count, int grain, const F& f) {
    // f(from, to); every piece starts at a multiple of the grain, whatever the number of threads
    if (count <= grain * 2 || N == 1) {
      if (count) call<F>(&f, 0, count);
      return;
    }
    // from here on a late thread finds nothing to take while the values below change
    next.exchange(~0ull, std::memory_order_seq_cst);
    std::atomic_thread_fence(std::memory_order_seq_cst);
    fn = call<F>;
    arg = &f;
    size = count;
    piece = std::max(1, (count / (N * 4) + grain / 2) / grain) * grain;
    left.store((count + piece - 1) / piece, std::memory_order_relaxed);
    uint64_t r = (round.load(std::memory_order_relaxed) + 1) & 0x7fffffff;
    next.store(r << 32, std::memory_order_release);
    round.store(r, std::memory_order_release);
    take(r);
    while (left.load(std::memory_order_acquire) > 0) __builtin_arm_yield();
  }
  int threads() const { return N; }

 private:
  // one machine code for one thread and for many: a second copy could round in another way
  template <class F>
  __attribute__((noinline)) static void call(const void* f, int a, int b) {
    (*(const F*)f)(a, b);
  }
  void take(uint64_t r) {
    // the round number is part of the counter, so that a late thread cannot take work from the next round
    for (;;) {
      uint64_t c = next.load(std::memory_order_acquire);
      if (c >> 32 != r) return;
      int i = (int)(c & 0xffffffff);
      int a = i * piece;
      if (a >= size) return;
      if (!next.compare_exchange_weak(c, c + 1, std::memory_order_acq_rel)) continue;
      fn(arg, a, std::min<int>(size, a + piece));
      left.fetch_sub(1, std::memory_order_acq_rel);
    }
  }
  void work() {
    uint64_t seen = round.load();
    for (;;) {
      if (!awake.load(std::memory_order_acquire)) {
        std::unique_lock<std::mutex> l(m);
        cv.wait(l, [this] { return awake.load(); });
      }
      if (quit) return;
      uint64_t r = round.load(std::memory_order_acquire);
      if (r != seen) {
        seen = r;
        take(r);
      } else __builtin_arm_yield();
    }
  }
  int N;
  std::vector<std::thread> T;
  std::mutex m;
  std::condition_variable cv;
  std::atomic<bool> awake{false};
  bool quit = false;
  void (*fn)(const void*, int, int) = nullptr;
  const void* arg = nullptr;
  std::atomic<int> size{0}, piece{1};
  std::atomic<uint64_t> next{0}, round{0};
  std::atomic<int> left{0};
};
