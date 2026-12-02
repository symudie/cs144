#include "tcp_receiver.hh"

// Dummy implementation of a TCP receiver

// For Lab 2, please replace with a real implementation that passes the
// automated checks run by `make check_lab2`.

template <typename... Targs>
void DUMMY_CODE(Targs &&... /* unused */) {}

using namespace std;

void TCPReceiver::segment_received(const TCPSegment &seg) {
    //拿取到段的头部和负载
    const auto &header = seg.header();
    const auto &payload = seg.payload();

    //是，判断当前包是否为SYN包
    if(!ackno().has_value()){
        if(!header.syn){
            return;
        }
        //是，获得初始序列号ISN，设置状态为SYN_RECV
        else{
            _isn = header.seqno;
        }
    }

    //把这段内容放入到我们的重组流中
    const uint64_t checkpoint = _reassembler.stream_out().bytes_written() + 1;
    uint64_t abs_seqno = unwrap(header.seqno, *_isn, checkpoint);

    const uint64_t index = header.syn ? abs_seqno : abs_seqno - 1;
    _reassembler.push_substring(payload.copy(), index, header.fin);
}

optional<WrappingInt32> TCPReceiver::ackno() const {
    //LISTEN
    if(!_isn){
        return std::nullopt;
    }

    //查询尚未获取到的第一个字节的流索引，将流索引转换为序列号（32位的）返回
    const uint64_t index = _reassembler.stream_out().bytes_written() + 1;

    //：如果当前处于 FIN_RECV 状态，则还需要加上 FIN 标志长度
    if(_reassembler.stream_out().input_ended()){ 
        return wrap(index + 1, *_isn);
    }

    return wrap(index, *_isn);
}

size_t TCPReceiver::window_size() const {
    //计算总容量_capacity与流重组器_reassembler中已存数据量( _out_put )的差值
    return _capacity - _reassembler.stream_out().buffer_size();
}
