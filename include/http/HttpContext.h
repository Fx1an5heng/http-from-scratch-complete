// 完成对字节流报文的切割和处理分批到达(状态机)
#pragma once
#include "http/HttpRequest.h"
#include <cstddef>
#include <muduo/net/Buffer.h>
#include <string>
#include <string_view>
#include <utility>

namespace http
{
class HttpContext
{
public:
    static constexpr std::size_t kMaxRequestLineBytes = 8 * 1024;

    static constexpr std::size_t kMaxHeaderBytes = 32 * 1024;

    static constexpr std::size_t kMaxBodyBytes = 1024 * 1024;

    static constexpr std::size_t kMaxChunkMetadataBytes = 32 * 1024;

    enum class ParseError
    {
        kNone,
        kBadRequest,
        kRequestLineTooLong,
        kHeadersTooLarge,
        kBodyTooLarge,
        kExpectationFailed
    };

    enum ParseState
    {
        kExpectRequestLine,
        kExpectHeaders,
        kExpectBody,
        kExpectChunkSize,
        kExpectChunkData,
        kExpectChunkEnd,
        kExpectTrailers,
        kGotAll
    };

    // 解析Buffer中的HTTP数据
    bool parseRequest(muduo::net::Buffer *buf);

    // 是否已经解析完整
    bool gotAll() const
    {
        return state_ == kGotAll;
    }

    // 获取解析出来的请求对象
    const HttpRequest &request() const
    {
        return request_;
    }

    HttpRequest takeRequest()
    {
        return std::move(request_);
    }

    bool takeContinueRequest() noexcept
    {
        return std::exchange(sendContinue_, false);
    }

    bool finished() const noexcept
    {
        return finished_;
    }

    void markFinished() noexcept
    {
        finished_ = true;
    }

    ParseError parseError() const noexcept
    {
        return error_;
    }

private:
    // 解析HTTP请求行
    bool processRequestLine(const char *begin, const char *end);

    bool finishHeaders();
    bool readChunkSize(std::string_view line);
    bool readTrailer(std::string_view line);

    bool fail(ParseError error) noexcept
    {
        error_ = error;
        return false;
    }

    ParseState state_ = kExpectRequestLine;

    HttpRequest request_;

    bool finished_ = false;

    std::size_t headerBytes_ = 0;
    std::size_t chunkMetadataBytes_ = 0;
    std::size_t chunkRemaining_ = 0;
    std::string decodedBody_;
    bool sendContinue_ = false;

    ParseError error_ = ParseError::kNone;
};
} // namespace http
