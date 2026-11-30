#include "wrapping_integers.hh"

// Dummy implementation of a 32-bit wrapping integer

// For Lab 2, please replace with a real implementation that passes the
// automated checks run by `make check_lab2`.

template <typename... Targs>
void DUMMY_CODE(Targs &&... /* unused */) {}

using namespace std;

//! Transform an "absolute" 64-bit sequence number (zero-indexed) into a WrappingInt32
//! \param n The input absolute 64-bit sequence number
//! \param isn The initial sequence number
WrappingInt32 wrap(uint64_t n, WrappingInt32 isn) {
    //绝对序列号n转换为相对序列号
    uint32_t n_low = static_cast<uint32_t>(n & 0xFFFFFFFF);
    return isn + n_low;
}

//! Transform a WrappingInt32 into an "absolute" 64-bit sequence number (zero-indexed)
//! \param n The relative sequence number
//! \param isn The initial sequence number
//! \param checkpoint A recent absolute 64-bit sequence number
//! \returns the 64-bit sequence number that wraps to `n` and is closest to `checkpoint`
//!
//! \note Each of the two streams of the TCP connection has its own ISN. One stream
//! runs from the local TCPSender to the remote TCPReceiver and has one ISN,
//! and the other stream runs from the remote TCPSender to the local TCPReceiver and
//! has a different ISN.
uint64_t unwrap(WrappingInt32 n, WrappingInt32 isn, uint64_t checkpoint) {
    uint64_t period = 1ULL << 32;
    uint32_t diff = static_cast<uint32_t>(n - isn);
    //计算圈数和相对序列号
    const uint64_t candidate = (checkpoint / period) * period + diff;

    //判断处于第几个circle内
    if (candidate > checkpoint && candidate - checkpoint > period / 2 && candidate >= period)
        return candidate - period;
    if (candidate < checkpoint && checkpoint - candidate > period / 2 && candidate <= UINT64_MAX - period)
        return candidate + period;

    return candidate;
}
