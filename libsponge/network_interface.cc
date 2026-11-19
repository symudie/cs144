#include "network_interface.hh"

#include "arp_message.hh"
#include "ethernet_frame.hh"

#include <iostream>

// Dummy implementation of a network interface
// Translates from {IP datagram, next hop address} to link-layer frame, and from link-layer frame to IP datagram

// For Lab 5, please replace with a real implementation that passes the
// automated checks run by `make check_lab5`.

// You will need to add private members to the class declaration in `network_interface.hh`

template <typename... Targs>
void DUMMY_CODE(Targs &&... /* unused */) {}

using namespace std;

//! \param[in] ethernet_address Ethernet (what ARP calls "hardware") address of the interface
//! \param[in] ip_address IP (what ARP calls "protocol") address of the interface
NetworkInterface::NetworkInterface(const EthernetAddress &ethernet_address, const Address &ip_address)
    : _ethernet_address(ethernet_address), _ip_address(ip_address) {
    cerr << "DEBUG: Network interface has Ethernet address " << to_string(_ethernet_address) << " and IP address "
         << ip_address.ip() << "\n";
}

//! \param[in] dgram the IPv4 datagram to be sent
//! \param[in] next_hop the IP address of the interface to send it to (typically a router or default gateway, but may also be another host if directly connected to the same network as the destination)
//! (Note: the Address type can be converted to a uint32_t (raw 32-bit IP address) with the Address::ipv4_numeric() method.)
//如果dst已知 直接发送 不知则广播
void NetworkInterface::send_datagram(const InternetDatagram &dgram, const Address &next_hop) {
    // convert IP address of next hop to raw 32-bit representation (used in ARP header)
    const uint32_t next_hop_ip = next_hop.ipv4_numeric();
    //用ARP查询缓存 
    const auto it = _arp_cache.find(next_hop_ip);
    if (it != _arp_cache.end()) {
        //直接发送
        EthernetFrame framenew{};
        framenew.header().dst = it->second.ethernet_address;
        framenew.header().src = _ethernet_address;
        framenew.header().type = EthernetHeader::TYPE_IPv4;
        framenew.payload() = dgram.serialize();
        _frames_out.push(framenew);
    } else {
        //测试里有一个五秒钟内不再重复进行
        _pending_datagrams[next_hop_ip].push(dgram);
        const auto last = _last_request_time.find(next_hop_ip);
        if(last != _last_request_time.end() && _t - last->second < 5000)
            return;

        
        //广播ARP请求
        ARPMessage arp_request{};
        arp_request.opcode = ARPMessage::OPCODE_REQUEST;
        arp_request.sender_ethernet_address = _ethernet_address;
        arp_request.sender_ip_address = _ip_address.ipv4_numeric();
        arp_request.target_ethernet_address = {};
        arp_request.target_ip_address = next_hop_ip;
        
        //排队ip数据
        EthernetFrame framenew{};
        framenew.header().dst = ETHERNET_BROADCAST;
        framenew.header().src = _ethernet_address;
        framenew.header().type = EthernetHeader::TYPE_ARP;
        framenew.payload() = arp_request.serialize();
        _frames_out.push(framenew);
        _last_request_time[next_hop_ip] = _t;
        //我们还要保存dgram 
        //recv
        //接下来应该等待回复
    }
}

//! \param[in] frame the incoming Ethernet frame
optional<InternetDatagram> NetworkInterface::recv_frame(const EthernetFrame &frame) {
    //接受发给自己的内容
    if(frame.header().dst != _ethernet_address && frame.header().dst != ETHERNET_BROADCAST){
        return {};
    }

    //ipv4
    if(frame.header().type == EthernetHeader::TYPE_IPv4){
        InternetDatagram dgram{};
        if(dgram.parse(frame.payload()) == ParseResult::NoError){
            return dgram;
        } else {
            return {};
        }
    } 
    else if(frame.header().type == EthernetHeader::TYPE_ARP){
        ARPMessage arp{};
        if(arp.parse(frame.payload()) == ParseResult::NoError){
            //若成功，记住发送者的IP地址和以太网地址之间的映射关系30秒
            _arp_cache[arp.sender_ip_address] = {arp.sender_ethernet_address, _t};
            //接下来我们先处理一下暂存的数据
            auto pending = _pending_datagrams.find(arp.sender_ip_address);
            if(pending != _pending_datagrams.end()){
                const Address next_hop = Address::from_ipv4_numeric(arp.sender_ip_address);
                auto &data = pending->second;

                while(!data.empty()){
                    send_datagram(data.front(), next_hop);
                    data.pop();
                }

                _pending_datagrams.erase(pending);
            }
            
            if(arp.opcode == ARPMessage::OPCODE_REQUEST && arp.target_ip_address == _ip_address.ipv4_numeric()){
                //我们需要发送我们的ARP请求 里面就是我们的ip
                ARPMessage send{};
                send.opcode = ARPMessage::OPCODE_REPLY;
                send.sender_ip_address = _ip_address.ipv4_numeric();
                send.sender_ethernet_address = _ethernet_address;
                send.target_ethernet_address = arp.sender_ethernet_address;
                send.target_ip_address = arp.sender_ip_address;

                //封装到Ethernet里面 发送
                EthernetFrame reply{};
                reply.payload() = send.serialize();
                reply.header().dst = send.target_ethernet_address;
                reply.header().src = _ethernet_address;
                reply.header().type = EthernetHeader::TYPE_ARP;
                _frames_out.push(reply);
            }
        }
    }
    return {};
}

//! \param[in] ms_since_last_tick the number of milliseconds since the last call to this method
void NetworkInterface::tick(const size_t ms_since_lasti_tick) {
    _t += ms_since_lasti_tick;
    //遍历一遍我们的哈希
    for(auto it = _arp_cache.begin(); it != _arp_cache.end() ;){
        if(_t - it->second.last_updated_ms >= 30000){
            it = _arp_cache.erase(it);
        } else{
            ++it;
        }
    }
}
