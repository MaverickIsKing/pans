#include <pans/macros.h>
#include <pans/mutex.h>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <latch>
#include <mutex>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

constexpr int RUNS = 7;

uint64_t g_target = 0;
uint64_t g_Counter = 0;

class SpinLock {
private:
    std::atomic_flag m_mutex = ATOMIC_FLAG_INIT;
public:
    using Lock = std::lock_guard<SpinLock>;
    
    SpinLock() noexcept = default;
    ~SpinLock() noexcept = default;

    SpinLock(const SpinLock&) = delete;
    SpinLock& operator=(const SpinLock&) = delete;

    void lock() noexcept {
        while(m_mutex.test_and_set(std::memory_order_acquire)) {
            while(m_mutex.test(std::memory_order_relaxed)) {
                cpu_relax();
            }
        }
    }

    [[nodiscard]] bool try_lock() noexcept {
        return !m_mutex.test_and_set(std::memory_order_acquire);
    }

    void unlock() noexcept {
        m_mutex.clear(std::memory_order_release);
    }
};

class AtomicWaitLock {
private:
    std::atomic<bool> m_mutex{false};
public:
    using Lock = std::lock_guard<AtomicWaitLock>;

    AtomicWaitLock() noexcept = default;
    ~AtomicWaitLock() noexcept = default;    

    AtomicWaitLock(const AtomicWaitLock&) = delete;
    AtomicWaitLock& operator=(const AtomicWaitLock&) = delete;

    void lock() noexcept {
        bool expected = false;
        while(!m_mutex.compare_exchange_weak(expected, true, std::memory_order_acquire, std::memory_order_relaxed)) {
            std::atomic_wait_explicit(&m_mutex, true, std::memory_order_relaxed);
            expected = false;
        }
    }

    [[nodiscard]] bool try_lock() noexcept {
        bool expected = false;
        return m_mutex.compare_exchange_strong(expected, true, std::memory_order_acquire, std::memory_order_relaxed);
    }

    void unlock() noexcept {
        m_mutex.store(false, std::memory_order_release);
        std::atomic_notify_one(&m_mutex);
    }
};

uint64_t OperationsForThread(std::size_t thread_index, std::size_t thread_count)
{
    const uint64_t base = g_target / thread_count;
    const uint16_t remainder = g_target % thread_count;
    return base + (thread_index < remainder ? 1 : 0);
}


template <typename Operation>
std::chrono::nanoseconds BenchmarkThreads(std::size_t thread_count, Operation&& operation)
{
    std::latch ready(static_cast<std::ptrdiff_t>(thread_count));
    std::latch start_gate(1);
    std::latch finished(static_cast<std::ptrdiff_t>(thread_count));
    
    std::vector<std::thread> threads;
    threads.reserve(thread_count);
    for(std::size_t thread_index = 0; thread_index < thread_count; ++thread_index)
    {
        threads.emplace_back([&, thread_index](){
            ready.count_down();
            start_gate.wait();
            operation(OperationsForThread(thread_index, thread_count));
            finished.count_down();
        });
    }

    ready.wait();
    const auto begin = std::chrono::steady_clock::now();
    start_gate.count_down();
    finished.wait();
    const auto end = std::chrono::steady_clock::now();

    for(std::thread& thread : threads)
    {
        thread.join();
    }
    return std::chrono::duration_cast<std::chrono::nanoseconds>(end - begin); 
}

template <typename Mutex>
std::chrono::nanoseconds BenchmarkMutex(std::size_t thread_count) {
    Mutex mutex;
    g_Counter = 0;
    const auto elapsed = BenchmarkThreads(thread_count, [&mutex](uint64_t operations) {
        for(uint64_t index = 0; index < operations; ++index) {
            std::lock_guard<Mutex> lock(mutex);
            ++g_Counter;
        }    
    });

    if(g_Counter != g_target) {
        throw std::runtime_error("mutex correctness check failed.");
    }
    return elapsed;
}

template <typename Benchmark>
double Run(Benchmark&& benchmark)
{
    long double time_elapsed = 0.0L;
    for(int run = 0; run < RUNS; ++run)
    {
        time_elapsed += static_cast<long double>(benchmark().count());
    }
    return static_cast<double>(time_elapsed / RUNS);
}

void PrintResult(std::string_view name, double time_elapsed)
{
    const double nanosecond_per_operation = time_elapsed / static_cast<double>(g_target);
    std::cout << std::left << std::setw(30) << name << std::right
              << time_elapsed << " \tns total, "
              << nanosecond_per_operation << " \tns/op." << std::endl;
}

int main(int argc, char** argv)
{

    if(argc != 2)
    {
            std::cerr << "Usage: ./test_lock count" << std::endl;
            return EXIT_FAILURE;
    }
    g_target = std::stoull(argv[1]);

    std::cout << std::fixed << std::setprecision(3);
    std::cout << "# of operations: " << g_target << ", average of " << RUNS << " runs \n" << std::endl;
    const std::vector<std::size_t> thread_counts = {1, 2, 4, 8, 10};
    for(const std::size_t thread_count : thread_counts)
    {
        std::cout << "# of threads: " << thread_count << std::endl;
        PrintResult("pthread_spinlock::SpinLock",   Run([&]() {return BenchmarkMutex<pans::SpinLock>(thread_count);}));
        PrintResult("atomic_flag::SpinLock",        Run([&]() {return BenchmarkMutex<SpinLock>(thread_count);}));
        PrintResult("atomic_wait",                  Run([&]() {return BenchmarkMutex<AtomicWaitLock>(thread_count);}));
        PrintResult("std::mutex",                   Run([&]() {return BenchmarkMutex<std::mutex>(thread_count);}));
        std::cout << std::endl;
    }
    return EXIT_SUCCESS;
}