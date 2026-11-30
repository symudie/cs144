#include "tcp_sender.hh"

#include "tcp_config.hh"

#include <random>
#include <algorithm>

// Dummy implementation of a TCP sender

// For Lab 3, please replace with a real implementation that passes the
// automated checks run by `make check_lab3`.

using namespace std;

//! \param[in] capacity the capacity of the outgoing byte stream
//! \param[in] retx_timeout the initial amount of time to wait before retransmitting the oldest outstanding segment
//! \param[in] fixed_isn the Initial Sequence Number to use, if set (otherwise uses a random ISN)
TCPSender::TCPSender(const size_t capacity, const uint16_t retx_timeout, const std::optional<WrappingInt32> fixed_isn)
    : _isn(fixed_isn.value_or(WrappingInt32{random_device()()}))
    , _initial_retransmission_timeout{retx_timeout}
    , _stream(capacity) {}

size_t TCPSender::bytes_in_flight() const {
    return _next_seqno - _last_ack;
}

void TCPSender::fill_window() {
    //如果远程窗口大小为 0, 则把其视为 1 进行操作
    const size_t window = _receiver_window == 0 ? 1 : _receiver_window;

    //in a loop
    while(!_fin_sent && bytes_in_flight() < window){
        size_t window_size = window - bytes_in_flight();

        //如果尚未发送SYN数据包，则设置header的syn位
        TCPSegment seg{};
        if(!_syn_sent){
            seg.header().syn = true;
            _syn_sent = true;
        }
        //设置seqno和payload
        seg.header().seqno = next_seqno();

        //设置payload - 扣除SYN
        size_t room = window_size - seg.length_in_sequence_space();
        size_t len = std::min({room, TCPConfig::MAX_PAYLOAD_SIZE, _stream.buffer_size()});
        if(len > 0){
            seg.payload() = Buffer(_stream.read(len));
        }

        if(!_fin_sent && _stream.eof() && window_size > seg.length_in_sequence_space()){
            seg.header().fin = true;
            _fin_sent = true;
        }

        //如果没有任何数据可以发送，则直接返回-没有设置syn，没有fin，没有payload
        const size_t length = seg.length_in_sequence_space();
        if (length == 0)
            return;

        //如果没有正在等待的数据包，则重设更新时间
        if (_outstanding.empty())
            _time_since_last_retransmission = 0;

        //发送数据包并追踪
        _segments_out.push(seg);
        _outstanding.push({seg, _next_seqno + length});
        _next_seqno += length;

        //如果设置了 fin，则break
        if(seg.header().fin){
            break;
        }
    }

}

//! \param ackno The remote receiver's ackno (acknowledgment number)
//! \param window_size The remote receiver's advertised window size
void TCPSender::ack_received(const WrappingInt32 ackno, const uint16_t window_size) {
    const uint64_t abs_ack = unwrap(ackno, _isn, _next_seqno);
    //如果传入的 ack 是不可靠的，则直接丢弃
    if (abs_ack > _next_seqno || abs_ack < _last_ack)
        return;

    //更新窗口大小
    _receiver_window = window_size;
    //遍历数据结构（用来存储发送的segment），如果一个发送的segment已经被成功接收
    if (abs_ack > _last_ack) {
        _last_ack = abs_ack;
        //判断是否接受成功
        while (!_outstanding.empty() && _outstanding.front().end_seqno <= abs_ack)
            _outstanding.pop();

        //重置重传计时器
        _time_since_last_retransmission = 0;
        _retransmission_timeout = _initial_retransmission_timeout;
        //重置连续重传计数器
        _consecutive_retransmissions = 0;
    }

    //调用fill_window继续发送数据
    fill_window();
}

//! \param[in] ms_since_last_tick the number of milliseconds since the last call to this method
void TCPSender::tick(const size_t ms_since_last_tick) {
    //遍历追踪列表，如果存在发送中的数据包，并且重传计时器超时
    if (_outstanding.empty())
        return;

    _time_since_last_retransmission += ms_since_last_tick;
    if (_time_since_last_retransmission < _retransmission_timeout)
        return;

    //重传尚未被 TCP 接收方完全确认的序列号最小的段
    _segments_out.push(_outstanding.front().segment);
    //重置重传定时器
    _time_since_last_retransmission = 0;
    //如果对方接收窗口大小不为0
    if (_receiver_window != 0) {
        //超时重传时间 RTO 的值加倍，即*2
        _retransmission_timeout *= 2;
        //连续重传计时器增加
        ++_consecutive_retransmissions;
    }
}

unsigned int TCPSender::consecutive_retransmissions() const {
    return _consecutive_retransmissions;
}

void TCPSender::send_empty_segment() {
    //生成并发送一个payload长度为零的TCPSegment，并且序列号设置正确，即设置完序列号直接发送即可，无需其他操作。
    TCPSegment seg{};
    seg.header().seqno = next_seqno();
    _segments_out.push(seg);
}
