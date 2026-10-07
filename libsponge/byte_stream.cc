#include "byte_stream.hh"

// Dummy implementation of a flow-controlled in-memory byte stream.

// For Lab 0, please replace with a real implementation that passes the
// automated checks run by `make check_lab0`.

// You will need to add private members to the class declaration in `byte_stream.hh`

template <typename... Targs>
void DUMMY_CODE(Targs &&... /* unused */) {}

using namespace std;

ByteStream::ByteStream(const size_t capacity) 
    : size(capacity), buffer(""), input(true), read_bytes(0), write_bytes(0) {}

size_t ByteStream::write(const string &data) {
    size_t len = data.length();
    //如果超出了限制
    if(len > (this->size - this->buffer.length())) {
        //需要提前hold住t 后续更新用旧的t就行
        size_t t = this->size - this->buffer.length();
        buffer += data.substr(0, this->size - this->buffer.length());
        this->write_bytes += t;
        return t;
    }
    this->buffer += data;
    this->write_bytes += len;
    return len;
}

//! \param[in] len bytes will be copied from the output side of the buffer
//len字节的内容复制到输出
string ByteStream::peek_output(const size_t len) const {
    return this->buffer.substr(0, len);
}

//! \param[in] len bytes will be removed from the output side of the buffer 移除
void ByteStream::pop_output(const size_t len) {
    this->buffer = this->buffer.substr(len);
    this->read_bytes += len;
}

//! Read (i.e., copy and then pop) the next "len" bytes of the stream
//! \param[in] len bytes will be popped and returned
//! \returns a string
std::string ByteStream::read(const size_t len) {
    std::string result = this->peek_output(len);
    this->pop_output(len);
    this->read_bytes += result.length();
    return result;
}

//暂停输入把flag给停了
void ByteStream::end_input() {
    this->input = false;
}

bool ByteStream::input_ended() const {
    return !this->input;
}

size_t ByteStream::buffer_size() const {
    return this->buffer.length();
}

bool ByteStream::buffer_empty() const {
    return this->buffer.empty();
}

bool ByteStream::eof() const {
    return this->buffer.empty() && !this->input;
}

size_t ByteStream::bytes_written() const {
    return this->write_bytes;
}

size_t ByteStream::bytes_read() const {
    return this->read_bytes;
}

size_t ByteStream::remaining_capacity() const {
    return this->size - this->buffer.length();
}
