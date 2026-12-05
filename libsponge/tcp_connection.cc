#include "tcp_connection.hh"

#include <iostream>
#include <algorithm>

// Dummy implementation of a TCP connection

// For Lab 4, please replace with a real implementation that passes the
// automated checks run by `make check`.

template <typename... Targs>
void DUMMY_CODE(Targs &&... /* unused */) {}

using namespace std;

size_t TCPConnection::remaining_outbound_capacity() const {
    return _sender.stream_in().remaining_capacity();
}

//! \brief Shut down the outbound byte stream (still allows reading incoming data)
void TCPConnection::flush_sender_segments() {
    while(!_sender.segments_out().empty()){
        TCPSegment seg_out = _sender.segments_out().front();
        if(_receiver.ackno().has_value()){
            seg_out.header().ackno = *_receiver.ackno();
            seg_out.header().ack = true;
        }
        seg_out.header().win = _receiver.window_size();
        _segments_out.push(seg_out);
        _sender.segments_out().pop();
    }
}

size_t TCPConnection::bytes_in_flight() const {
    return _sender.bytes_in_flight();
}

size_t TCPConnection::unassembled_bytes() const { return _receiver.unassembled_bytes(); }

size_t TCPConnection::time_since_last_segment_received() const { return _time_since_last_segment_received; }

void TCPConnection::segment_received(const TCPSegment &seg) { 
    _time_since_last_segment_received = 0;
    //判断一下seg 
    bool need_send_ack = seg.length_in_sequence_space();
    // you code here.
    //你需要考虑到ACK包、RST包等多种情况
    auto &head = seg.header();

    //检查rst-将入站流和出站流都设置为错误状态，并永久终止连接。
    //暴力关闭
    if(head.rst) {
        _is_active = false;
        _sender.stream_in().set_error();
        _receiver.stream_out().set_error();
        return;
    }
    
    //2. 把这个段交给TCPReceiver，这样它就可以在传入的段上检查它关心的字段：seqno、SYN、负载以及FIN。
    _receiver.segment_received(seg);

    //如果设置了ACK标志，则告诉TCPSender它关心的传入段的字段：ackno和window_size。
    if(head.ack){
        _sender.ack_received(head.ackno, head.win);
        //updated window size after the call
    }

    const auto &ackno = _receiver.ackno();
    //状态变化(按照个人的情况可进行修改)
    // 如果是 LISEN 到了 SYN
    if(head.syn && ackno.has_value() && _sender.next_seqno_absolute() == 0){
        // 此时肯定是第一次调用 fill_window，因此会发送 SYN + ACK
        _sender.fill_window();
    }

    //上移keepalive
    const bool keep_alive = ackno.has_value() && seg.length_in_sequence_space() == 0 && head.seqno == *ackno - 1;

    //至少一个段去应答
    //如果传入的段包含一个有效的序列号，TCPConnection确保至少有一个段作为应答被发送，以反应ackno和window_size的更新。
    if(ackno.has_value() && (need_send_ack || keep_alive) && _sender.segments_out().empty()){
        _sender.send_empty_segment();
    }

    ///////// senderrrrr
    //设置一些ackno win ACK然后发出
    while(!_sender.segments_out().empty()){
        TCPSegment seg_out = _sender.segments_out().front();
        if(ackno.has_value()){
            seg_out.header().ackno = *ackno;
            seg_out.header().ack = true;
        }
        seg_out.header().win = _receiver.window_size();
        _segments_out.push(seg_out);
        _sender.segments_out().pop();
    }

    // 判断 TCP 断开连接时是否时需要等待
    // CLOSE_WAIT
    if (TCPState::state_summary(_receiver) == TCPReceiverStateSummary::FIN_RECV &&
        TCPState::state_summary(_sender) == TCPSenderStateSummary::SYN_ACKED)
        _linger_after_streams_finish = false;

    // 如果到了准备断开连接的时候。服务器端先断
    // CLOSED
    if (TCPState::state_summary(_receiver) == TCPReceiverStateSummary::FIN_RECV &&
        TCPState::state_summary(_sender) == TCPSenderStateSummary::FIN_ACKED && !_linger_after_streams_finish) {
        _is_active = false;
        return;
    }
}

bool TCPConnection::active() const {
    return _is_active;
}

//! \brief Write data to the outbound byte stream, and send it over TCP if possible
//! \returns the number of bytes from `data` that were actually written.
size_t TCPConnection::write(const string &data) {
    _sender.stream_in().write(data);
    _sender.fill_window();

    return data.size();
}

//! \param[in] ms_since_last_tick number of milliseconds since the last call to this method
void TCPConnection::tick(const size_t ms_since_last_tick) {
    //1. 告诉TCPSender时间的流逝。
    _sender.tick(ms_since_last_tick);

    //2. 如果连续重传的次数超过上限TCPConfig::MAX_RETX_ATTEMPTS
    if(_sender.consecutive_retransmissions() > TCPConfig::MAX_RETX_ATTEMPTS){
        //则终止连接，并发送一个重置段给对端
        _is_active = false;
        _sender.stream_in().set_error();
        _receiver.stream_out().set_error();

        TCPSegment seg_rst;
        seg_rst.header().rst = true;
        _segments_out.push(seg_rst);
        return;
    }

    flush_sender_segments();

    //3. 如有必要，结束连接。
//    	需要接收的数据（入站流）已经全部接收完毕。需要发送的数据（出站流）已经全部发送完毕。需要发送的数据对方已完全确认。
    if(_receiver.stream_out().input_ended() && _sender.stream_in().eof() && _sender.bytes_in_flight() == 0){
        if(_linger_after_streams_finish){
            //需要等待足够的时间（10 * _cfg.rt_timeout）后结束连接。
            _time_since_last_segment_received += ms_since_last_tick;
            if(_time_since_last_segment_received >= 10 * _cfg.rt_timeout){
                _is_active = false;
                return;
            }
        } else {
            _is_active = false;
            return;
        }
    }

}

//Shut down the outbound byte stream
void TCPConnection::end_input_stream() {
    _sender.stream_in().end_input();
    _sender.fill_window();
    flush_sender_segments();
}

//! \brief Initiate a connection by sending a SYN segment
void TCPConnection::connect() {
    //发送SYN段
    _sender.fill_window();
    TCPSegment seg_out = _sender.segments_out().front();

    seg_out.header().syn = true;
    _segments_out.push(seg_out);
    _sender.segments_out().pop();
}

TCPConnection::~TCPConnection() {
    try {
        if (active()) {
            cerr << "Warning: Unclean shutdown of TCPConnection\n";

            // Your code here: need to send a RST segment to the peer
            TCPSegment seg_rst;
            seg_rst.header().rst = true;
            _segments_out.push(seg_rst);
        }
    } catch (const exception &e) {
        std::cerr << "Exception destructing TCP FSM: " << e.what() << std::endl;
    }
}
