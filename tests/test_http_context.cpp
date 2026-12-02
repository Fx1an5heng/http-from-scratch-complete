#include "http/HttpContext.h"

#include <cassert>
#include <iostream>
#include <string>

void testPostRequest()
{
    muduo::net::Buffer buf;
    http::HttpContext context;
    std::string body = R"({"name":"Tom"})";

    // 第一批：请求头完整，但请求体只有一部分
    std::string part1 = "POST /login HTTP/1.1\r\n"
                        "Host: localhost\r\n"
                        "Content-Length: " +
        std::to_string(body.size()) + "\r\n\r\n" + body.substr(0, 8);
    buf.append(part1);
    assert(context.parseRequest(&buf));
    assert(!context.gotAll());

    // 第二批：补齐剩余请求体
    buf.append(body.substr(8));
    assert(context.parseRequest(&buf));
    assert(context.gotAll());
    const auto &request = context.request();
    assert(request.method() == http::HttpRequest::kPost);
    assert(request.path() == "/login");
    assert(request.getBody() == body);
    assert(request.contentLength() == body.size());
    assert(buf.readableBytes() == 0);
    std::cout << "POST request parse test passed!\n";
}

void testBodyFraming()
{
    auto check = [](const std::string &raw, bool expectedOk, bool expectedComplete)
    {
        muduo::net::Buffer buf;
        http::HttpContext context;
        buf.append(raw);
        bool ok = context.parseRequest(&buf);
        assert(ok == expectedOk);
        if (ok)
        {
            assert(context.gotAll() == expectedComplete);
        }
    };
    const std::string head = "POST /users/100 HTTP/1.1\r\n"
                             "Host: localhost\r\n";

    // 1. 没有请求体长度字段
    check(head + "\r\n", true, true);

    // 2. 显式零长度，且字段名小写
    check(head + "content-length: 0\r\n\r\n", true, true);

    // 3. 非法数字
    check(head + "Content-Length: abc\r\n\r\n", false, false);

    // 4. 部分数字合法，但整体非法
    check(head + "Content-Length: 14abc\r\n\r\n", false, false);

    // 5. 不接受尚未实现的编码组合。
    check(head + "Transfer-Encoding: gzip, chunked\r\n\r\n", false, false);

    // 6. 重复的长度字段
    check(
        head +
            "Content-Length: 0\r\n"
            "content-length: 4\r\n\r\n",
        false,
        false
    );

    // 7. 确实有请求体，但暂未收够字节
    check(head + "Content-Length: 4\r\n\r\nab", true, false);
    std::cout << "HTTP body framing test passed!\n";
}

void testRequestLineLimit()
{
    using Context = http::HttpContext;
    using Error = Context::ParseError;
    const std::string prefix = "GET /";
    const std::string suffix = " HTTP/1.1\r\n";
    const std::string line = prefix +
        std::string(Context::kMaxRequestLineBytes - prefix.size() - suffix.size(), 'a') + suffix;
    {
        muduo::net::Buffer buf;
        Context context;

        // 最后一个 LF 暂时不发送
        buf.append(line.substr(0, line.size() - 1));
        assert(context.parseRequest(&buf));
        assert(!context.gotAll());

        // 补齐 LF 和请求头
        buf.append("\nHost: localhost\r\n\r\n");
        assert(context.parseRequest(&buf));
        assert(context.gotAll());
    }
    {
        muduo::net::Buffer buf;
        Context context;

        // 已经达到长度上限，但没有 CRLF
        buf.append(std::string(Context::kMaxRequestLineBytes, 'a'));
        assert(!context.parseRequest(&buf));
        assert(context.parseError() == Error::kRequestLineTooLong);
    }
    {
        muduo::net::Buffer buf;
        Context context;

        // 完整的一行，但超过上限
        buf.append("a" + line);
        assert(!context.parseRequest(&buf));
        assert(context.parseError() == Error::kRequestLineTooLong);
    }
    std::cout << "Request line limit test passed!\n";
}

void testHeaderLimit()
{
    using Context = http::HttpContext;
    using Error = Context::ParseError;
    const std::string requestLine = "GET / HTTP/1.1\r\n";
    const std::string prefix = "Host: localhost\r\n"
                               "X-Pad: ";
    const std::string suffix = "\r\n\r\n";
    const std::string headers = prefix +
        std::string(Context::kMaxHeaderBytes - prefix.size() - suffix.size(), 'a') + suffix;
    {
        muduo::net::Buffer buf;
        Context context;
        buf.append(requestLine + headers.substr(0, headers.size() - 1));
        assert(context.parseRequest(&buf));
        assert(!context.gotAll());
        buf.append("\n");
        assert(context.parseRequest(&buf));
        assert(context.gotAll());
    }
    {
        muduo::net::Buffer buf;
        Context context;
        buf.append(
            requestLine + "Host: localhost\r\n" +
            "X-A: " + std::string(Context::kMaxHeaderBytes / 2, 'a') + "\r\n"
        );
        assert(context.parseRequest(&buf));
        assert(!context.gotAll());

        // 第一批数据已全部消费
        assert(buf.readableBytes() == 0);

        // 第二批单独来看并没有超过上限
        buf.append("X-B: " + std::string(Context::kMaxHeaderBytes / 2, 'b') + "\r\n\r\n");

        // 但是累计请求头长度已经超限
        assert(!context.parseRequest(&buf));
        assert(context.parseError() == Error::kHeadersTooLarge);
    }
    std::cout << "Header limit test passed!\n";
}

void testBodyLimit()
{
    using Context = http::HttpContext;
    using Error = Context::ParseError;
    const std::string head = "POST /api/conversations HTTP/1.1\r\n"
                             "Host: localhost\r\n"
                             "Content-Length: ";
    {
        muduo::net::Buffer buf;
        Context context;
        const std::string body(Context::kMaxBodyBytes, 'a');
        buf.append(head + std::to_string(body.size()) + "\r\n\r\n");
        const std::size_t half = body.size() / 2;
        buf.append(body.substr(0, half));
        assert(context.parseRequest(&buf));
        assert(!context.gotAll());
        assert(context.request().getBody().empty());
        assert(buf.readableBytes() == half);
        buf.append(body.substr(half));
        assert(context.parseRequest(&buf));
        assert(context.gotAll());
        assert(context.request().getBody() == body);
        assert(buf.readableBytes() == 0);
    }
    {
        muduo::net::Buffer buf;
        Context context;

        // 只发送请求头，不发送正文
        buf.append(head + std::to_string(Context::kMaxBodyBytes + 1) + "\r\n\r\n");
        assert(!context.parseRequest(&buf));
        assert(context.parseError() == Error::kBodyTooLarge);
    }
    {
        muduo::net::Buffer buf;
        Context context;
        buf.append(head + "123abc\r\n\r\n");
        assert(!context.parseRequest(&buf));
        assert(context.parseError() == Error::kBadRequest);
    }
    std::cout << "Body limit test passed!\n";
}

void testHeaderValidation()
{
    using Context = http::HttpContext;
    auto check = [](const std::string &raw, bool expected)
    {
        muduo::net::Buffer buf;
        Context context;
        buf.append(raw);
        assert(context.parseRequest(&buf) == expected);
        if (expected)
        {
            assert(context.gotAll());
        }
        else
        {
            assert(context.parseError() == Context::ParseError::kBadRequest);
        }
    };
    const std::string line = "GET /users HTTP/1.1\r\n";

    // 正常 Host
    check(line + "Host: localhost\r\n\r\n", true);
    check(line + "Host: 127.0.0.1:8080\r\n\r\n", true);
    check(line + "Host: [::1]:8080\r\n\r\n", true);

    // 缺失、空值、重复 Host
    check(line + "\r\n", false);
    check(line + "Host: \r\n\r\n", false);
    check(
        line +
            "Host: localhost\r\n"
            "host: example.com\r\n\r\n",
        false
    );

    // 非法端口和非法主机名称
    check(line + "Host: localhost:99999\r\n\r\n", false);
    check(line + "Host: local host\r\n\r\n", false);

    // 字段名中存在空格
    check(line + "Host : localhost\r\n\r\n", false);

    // 非法控制字符
    check(
        line +
            "Host: localhost\r\n"
            "X-Test: abc\rdef\r\n\r\n",
        false
    );

    // 内嵌 NUL，不能依赖 C 字符串自动截断
    std::string bad = line + "Host: localhost\r\nX-Test: abc";
    bad.push_back('\0');
    bad += "def\r\n\r\n";
    check(bad, false);

    // 重复长度字段
    check(
        line +
            "Host: localhost\r\n"
            "Content-Length: 0\r\n"
            "content-length: 4\r\n\r\n",
        false
    );
    std::cout << "Header validation test passed!\n";
}

void testChunkedRequest()
{
    using Context = http::HttpContext;
    const std::string headers =
        "POST /echo HTTP/1.1\r\nHost: localhost\r\nTransfer-Encoding: Chunked\r\n";
    const std::string next = "HEAD /work/item HTTP/1.1\r\nHost: localhost\r\n\r\n";
    muduo::net::Buffer buffer;
    Context context;
    buffer.append(headers + "Expect: 100-continue\r\n\r\n");
    assert(context.parseRequest(&buffer) && !context.gotAll());
    assert(context.takeContinueRequest());
    assert(!context.takeContinueRequest());
    const std::string encoded = "2;id=\"x;y\"\r\nhe\r\n3\r\nllo\r\n0\r\nChecksum: ok\r\n\r\n";
    for (std::size_t i = 0; i + 1 < encoded.size(); ++i)
    {
        buffer.append(encoded.data() + i, 1);
        assert(context.parseRequest(&buffer) && !context.gotAll());
    }
    buffer.append(encoded.substr(encoded.size() - 1) + next);
    assert(context.parseRequest(&buffer) && context.gotAll());
    assert(context.request().getBody() == "hello");
    assert(context.request().contentLength() == 5);
    assert(!context.request().hasHeader("Checksum"));
    Context following;
    assert(following.parseRequest(&buffer) && following.gotAll());
    assert(following.request().method() == http::HttpRequest::kHead);
    assert(buffer.readableBytes() == 0);
    const auto reject = [](const std::string &wire, Context::ParseError expected)
    {
        muduo::net::Buffer buf;
        Context parsed;
        buf.append(wire);
        assert(!parsed.parseRequest(&buf));
        assert(parsed.parseError() == expected);
    };
    using Error = Context::ParseError;
    reject(headers + "Content-Length: 1\r\n\r\n", Error::kBadRequest);
    reject(headers + "Transfer-Encoding: chunked\r\n\r\n", Error::kBadRequest);
    reject(headers + "Expect: something-else\r\n\r\n", Error::kExpectationFailed);
    reject(headers + "\r\n-2\r\n", Error::kBadRequest);
    reject(headers + "\r\n1\r\nx!!", Error::kBadRequest);
    reject(headers + "\r\n1;wrong=\"unfinished\r\n", Error::kBadRequest);
    reject(headers + "\r\n0\r\nCookie: sessionId=value\r\n\r\n", Error::kBadRequest);
    reject(headers + "\r\n100001\r\n", Error::kBodyTooLarge);
    reject(
        headers + "\r\n0\r\nX-Check:" + std::string(Context::kMaxChunkMetadataBytes, 'x') + "\r\n",
        Error::kHeadersTooLarge
    );
    reject(
        "POST /echo HTTP/1.0\r\nTransfer-Encoding: chunked\r\n\r\n0\r\n\r\n", Error::kBadRequest
    );
}

int main()
{
    muduo::net::Buffer buf;
    http::HttpContext context;

    // 第一批：请求行只收到一半
    std::string part1 = "GET /users/100?sort=desc HTTP/1.";
    buf.append(part1);
    assert(context.parseRequest(&buf));
    assert(!context.gotAll());

    // 第二批：请求行完整，但请求头没收完
    std::string part2 = "1\r\nHost: 127.0.0.1:8080\r\nAcc";
    buf.append(part2);
    assert(context.parseRequest(&buf));
    assert(!context.gotAll());

    // 第三批：请求头完整，并收到空行
    std::string part3 = "ept: */*\r\n\r\n";
    buf.append(part3);
    assert(context.parseRequest(&buf));
    assert(context.gotAll());

    // 验证解析结果
    const auto &request = context.request();
    assert(request.method() == http::HttpRequest::kGet);
    assert(request.path() == "/users/100");
    assert(request.getQueryParameters("sort") == "desc");
    assert(request.getHeader("Host") == "127.0.0.1:8080");
    assert(request.getHeader("Accept") == "*/*");
    assert(buf.readableBytes() == 0);
    testPostRequest();
    testBodyFraming();
    testChunkedRequest();
    testRequestLineLimit();
    testHeaderLimit();
    testBodyLimit();
    testHeaderValidation();
    std::cout << "HttpContext parse test passed!\n";
}
