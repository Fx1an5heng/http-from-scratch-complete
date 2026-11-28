#pragma once

#include "app/Settings.h"

#include <memory>
#include <string>

namespace http::app
{

// 应用层服务编排类（按领域拆分初始化阶段，并保持严格 RAII 逆序析构）
class StudyServer
{
  public:
    explicit StudyServer(Settings config, std::string name = "StudyHttpServer");
    ~StudyServer();

    StudyServer(const StudyServer &) = delete;
    StudyServer &operator=(const StudyServer &) = delete;

    void setIoThreadCount(unsigned count);
    void setWorkerThreadCount(unsigned count);

    void initialize();
    void start();

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

void runApplication();

} // namespace http::app
