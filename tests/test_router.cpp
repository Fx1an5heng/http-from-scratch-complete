#include "router/Router.h"

#include <cassert>
#include <iostream>

void testDynamicRoute()
{
    http::router::Router router;
    std::string capturedId;
    bool registered = router.registerDynamicCallback(
        http::HttpRequest::kGet,
        "/users/:id",
        [&capturedId](const http::HttpRequest &request, http::HttpResponse *)
        { capturedId = request.getPathParameters("id"); }
    );
    assert(registered);
    http::HttpRequest request;
    http::HttpResponse response;
    request.setMethod(http::HttpRequest::kGet);
    request.setPath("/users/100");
    bool found = router.route(request, &response);
    assert(found);
    assert(capturedId == "100");
}

void testEquivalentRoutes()
{
    http::router::Router router;
    const auto handler = [](const http::HttpRequest &req, http::HttpResponse *)
    {
        assert(req.getPathParameters("id") == "7");
    };
    assert(router.registerDynamicCallback(http::HttpRequest::kGet, "/users/:id", handler));
    assert(!router.registerDynamicCallback(http::HttpRequest::kGet, "/users/:name", handler));
    assert(!router.registerDynamicCallback(http::HttpRequest::kGet, "/users/:id/:id", handler));
    http::HttpRequest request;
    request.setMethod(http::HttpRequest::kGet);
    request.setPath("/users/7");
    http::HttpResponse response;
    assert(router.routeInPlace(request, &response));
    assert(request.getPathParameters("id") == "7");
}

int main()
{
    testEquivalentRoutes();
    http::router::Router router;
    int getCalled = 0;
    int postCalled = 0;

    // 注册 GET /users
    bool ok1 = router.registerCallback(
        http::HttpRequest::kGet,
        "/users",
        [&getCalled](const http::HttpRequest &, http::HttpResponse *) { ++getCalled; }
    );

    // 注册 POST /users
    bool ok2 = router.registerCallback(
        http::HttpRequest::kPost,
        "/users",
        [&postCalled](const http::HttpRequest &, http::HttpResponse *) { ++postCalled; }
    );
    assert(ok1 && ok2);
    http::HttpRequest request;
    http::HttpResponse response;

    // 1. 测试GET匹配
    request.setMethod(http::HttpRequest::kGet);
    request.setPath("/users");
    bool found = router.route(request, &response);
    assert(found);
    assert(getCalled == 1);
    assert(postCalled == 0);

    // 2. 同一个Path，改成POST
    request.setMethod(http::HttpRequest::kPost);
    found = router.route(request, &response);
    assert(found);
    assert(getCalled == 1);
    assert(postCalled == 1);

    // 3. 不存在的路径
    request.setPath("/missing");
    found = router.route(request, &response);
    assert(!found);

    // 4. 重复注册应被拒绝
    bool duplicate = router.registerCallback(
        http::HttpRequest::kGet, "/users", [](const http::HttpRequest &, http::HttpResponse *) {}
    );
    assert(!duplicate);
    std::cout << "Router static route test passed!\n";
    testDynamicRoute();
}
