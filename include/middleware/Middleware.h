#pragma once

#include "http/HttpRequest.h"
#include "http/HttpResponse.h"

namespace http::middleware
{

class Middleware
{
  public:
    virtual ~Middleware() = default;

    virtual bool before(HttpRequest &request, HttpResponse &response) = 0;

    virtual void after(const HttpRequest &request, HttpResponse &response) = 0;
};
} // namespace http::middleware