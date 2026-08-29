#include <string>
#include <thread>
#include <iostream>

#include <pans/utils/thread_utils.h>

#if defined(__linux__)
#include <pthread.h>
#endif

int main() {
    std::cout << "1: main thread id: " << pans::GetThreadId() << std::endl;
    std::cout << "2: main thread name: " << pans::GetThreadName() << std::endl;
    sleep(30); // top -H -p <pid>
    pans::SetThreadName("main_thread");
    std::cout << "3: main thread name: " << pans::GetThreadName() << std::endl;
    sleep(10);
    pans::SetThreadName("我是Maverick");
    std::cout << "4: main thread name: " << pans::GetThreadName() << std::endl;
    sleep(10);
    pans::SetThreadName("吃葡萄不吐葡萄皮不吃葡萄倒吐葡萄皮");
    std::cout << "5: main thread name: " << pans::GetThreadName() << std::endl;
    sleep(10);
    std::thread worker([]() {
        std::cout << "6: child thread id: " << pans::GetThreadId() << std::endl;
        std::cout << "7: child thread name: " << pans::GetThreadName() << std::endl;
        sleep(10);
        pans::SetThreadName("child_thread_very_long_name");
        std::cout << "8: child thread name: " << pans::GetThreadName() << std::endl;
        sleep(10);
        pans::SetThreadName("");
        std::cout << "9: child thread name: " << pans::GetThreadName() << std::endl;
    });
    worker.join();
    return 0;
}