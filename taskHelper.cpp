#include <iostream>
#include <boost/asio/detached.hpp>
#include <boost/asio/spawn.hpp>
#include <boost/asio/steady_timer.hpp>
#include <boost/asio/thread_pool.hpp>
#include <chrono>
#include <utility>

/**
 * schedule one of more tasks on a schedule.
 * this allows tasks to be stopped, and does
 * not leave dangling threads.
 */
class TaskExecutor {
  public:
    explicit TaskExecutor() = default;
    void stop() { m_context.stop(); }
    void wait() { m_context.wait(); }

    /**
     * Runs func on the pool, then again every interval for as long as it
     * returns true. The wait between runs is a timer awaited by the
     * coroutine, so no pool thread is held while it waits.
     */
    template <typename Func>
    void schedule_service_interval(Func &&func, std::chrono::milliseconds interval) {
        boost::asio::spawn(m_context,
                           [this, func = std::forward<Func>(func), interval](const boost::asio::yield_context &yield) {
            boost::asio::steady_timer timer(m_context);
            while (func()) {
                timer.expires_after(interval);
                timer.async_wait(yield);
            }
            std::cout << "inside yield token" << std::endl;
        }, boost::asio::detached);
    }

  private:
    // this is where asio runs
    boost::asio::thread_pool m_context{};
};

int main() {
    TaskExecutor my_task{};
    std::cout << "starting" << std::endl;
    int count = 0;
    my_task.schedule_service_interval([&count]() {
        count++;
        return count < 200;
    }, std::chrono::milliseconds(0));
    my_task.wait();
    my_task.stop();
}
