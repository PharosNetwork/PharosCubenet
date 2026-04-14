// (C) 2016-2026 Ant Digital Technologies Co.,Ltd.
// SPDX-License-Identifier: Apache-2.0

#ifndef CUBE_NET_UTILS_TIMER_H_
#define CUBE_NET_UTILS_TIMER_H_

#include <cstddef>

#include <functional>

#include <boost/asio.hpp>
#include <boost/system/error_code.hpp>

#include "include/cubenet/common/type_define.h"

namespace cubenet {

class Timer {
public:
    Timer() = delete;
    ~Timer() = default;
    explicit Timer(IoContext& io_context);
    Timer(IoContext& io_context, const Duration& expiry_time);

    /******************************************************************
     * Function    : Wait
     * Description : Perform a blocking wait on the timer.  Blocks and
     *               does not return until the timer has expired.
     * Input       : None.
     * Output      : None.
     * Return      : None.
     * Exception   : boost::system::system_error, thrown on failure.
     * Usage       :
     ******************************************************************/
    void Wait();

    /******************************************************************
     * Function    : AsyncWait
     * Description : Start an asynchronous wait on the timer.
     *               The function prototype the wait handler required is:
     *
     *               using WaitHandler =
     *                   void (*)(const boost::system::error_code&);
     *
     * Input       : @handler       - See description above.
     * Output      : None.
     * Return      : None.
     * Exception   : None.
     * Usage       :
     ******************************************************************/
    void AsyncWait(std::function<void(const boost::system::error_code&)> handler);

    /******************************************************************
     * Function    : ExpiresAfter
     * Description : Set the timer's expiry time relative to now.  Any
     *               pending asynchronous wait operation will be
     *               cancelled.
     * Input       : @expiry_time       - The expiry time to be used
     *                                    for the timer.
     * Output      : None.
     * Return      : The number of asynchronous operations that were
     *               cancelled.
     * Exception   : boost::system::system_error, thrown on failure.
     * Usage       :
     ******************************************************************/
    std::size_t ExpiresAfter(const Duration& expiry_time);

    /******************************************************************
     * Function    : ExpiresAt
     * Description : Set the timer's expiry time as an absolute time.
     *               Any pending asynchronous wait operation will be
     *               cancelled.
     * Input       : @expiry_time       - The expiry time to be used
     *                                    for the timer.
     * Output      : None.
     * Return      : The number of asynchronous operations that were
     *               cancelled.
     * Exception   : boost::system::system_error, thrown on failure.
     * Usage       :
     ******************************************************************/
    std::size_t ExpiresAt(const TimePoint& expiry_time);

    /******************************************************************
     * Function    : Expiry
     * Description : Get the timer's expiry time as an absolute time.
     * Input       : None.
     * Output      : None.
     * Return      : The timer's expiry time as an absolute time.
     * Exception   : None.
     * Usage       :
     ******************************************************************/
    TimePoint Expiry() const;

    /******************************************************************
     * Function    : GetIoContext
     * Description : Get the IoContext object associated with the
     *               timer.
     * Input       : None.
     * Output      : None.
     * Return      : A reference to the IoContext object associated
     *               with the timer.
     * Exception   : None.
     * Usage       :
     ******************************************************************/
    IoContext& GetIoContext();

    /******************************************************************
     * Function    : Cancel
     * Description : Forces the completion of any pending asynchronous
     *               wait operation against the timer.
     * Input       : None.
     * Output      : None.
     * Return      : The number of asynchronous operations that were
     *               cancelled.
     * Exception   : boost::system::system_error, thrown on failure.
     * Usage       :
     ******************************************************************/
    std::size_t Cancel();

    /******************************************************************
     * Function    : CancelOne
     * Description : Forces the completion of one pending asynchronous
     *               wait operation against the timer.  Handlers are
     *               cancelled in FIFO order.
     * Input       : None.
     * Output      : None.
     * Return      : The number of asynchronous operations that were
     *               cancelled, either 0 or 1.
     * Exception   : boost::system::system_error, thrown on failure.
     * Usage       :
     ******************************************************************/
    std::size_t CancelOne();

private:
    boost::asio::steady_timer timer_;
    boost::asio::io_context& io_ctx_;
};

}  // namespace cubenet

#endif  // CUBE_NET_UTILS_TIMER_H_
