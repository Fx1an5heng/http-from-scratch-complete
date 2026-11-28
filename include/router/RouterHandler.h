// 让所有的回调函数有个家
#pragma once

#include "http/HttpRequest.h"
#include "http/HttpResponse.h"

#include <memory>

namespace http::router
{

class RouterHandler
{
  public:
    virtual ~RouterHandler() = default;

    virtual void handle(const HttpRequest &request, HttpResponse *response) = 0;

    using HandlerPtr = std::shared_ptr<RouterHandler>;

};

} // namespace http::router