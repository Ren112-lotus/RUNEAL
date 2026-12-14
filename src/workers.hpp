#pragma once

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <exception>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace runeal::detail {

// A batch of independent jobs with a single producer. The producer also
// consumes jobs. Each job writes to its own slot and the caller merges the
// slots in asset order, independent of the execution order on the workers.
class Workers {
public:
    explicit Workers(unsigned limit=8) {
        unsigned count=std::clamp(std::thread::hardware_concurrency(),1u,std::max(1u,limit));
        try {
            for(unsigned i=1;i<count;i++) threads.emplace_back([this]{worker();});
        } catch(...) {
            shutdown();
            throw;
        }
    }
    ~Workers() {shutdown();}
    Workers(const Workers&)=delete;
    Workers& operator=(const Workers&)=delete;
    void run(size_t count,std::function<void(size_t)> fn) {
        if(threads.empty() || count<2) {
            for(size_t i=0;i<count;i++) fn(i);
            return;
        }
        {
            std::lock_guard lock(mutex);
            task=std::move(fn);
            error=nullptr;
            next=0;
            end=count;
            pending=threads.size();
            ++epoch;
        }
        available.notify_all();
        consume();
        std::unique_lock lock(mutex);
        finished.wait(lock,[&]{return pending==0;});
        task={};
        if(error) std::rethrow_exception(error);
    }
private:
    std::vector<std::thread> threads;
    std::mutex mutex;
    std::condition_variable available,finished;
    std::atomic<size_t> next{0};
    size_t end=0,pending=0,epoch=0;
    bool closing=false;
    std::function<void(size_t)> task;
    std::exception_ptr error;

    void shutdown() {
        {
            std::lock_guard lock(mutex);
            closing=true;
        }
        available.notify_all();
        for(auto& t:threads) t.join();
    }
    void consume() {
        try {
            for(;;) {
                auto i=next.fetch_add(1,std::memory_order_relaxed);
                if(i>=end) break;
                task(i);
            }
        } catch(...) {
            next=end;
            std::lock_guard lock(mutex);
            if(!error) error=std::current_exception();
        }
    }
    void worker() {
        size_t seen=0;
        std::unique_lock lock(mutex);
        for(;;) {
            available.wait(lock,[&]{return closing || seen!=epoch;});
            if(closing) break;
            seen=epoch;
            lock.unlock();
            consume();
            lock.lock();
            if(--pending==0) finished.notify_one();
        }
    }
};

} // namespace runeal::detail
