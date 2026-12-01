#pragma once

#include "ToolRegistry.h"

#include <nlohmann/json.hpp>

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

namespace http::ai
{
struct HttpOptions
{
    std::string url;
    std::string bearerToken;
    long timeoutMs = 10000;
};

struct ModelCall
{
    std::string_view requestId;
    std::function<bool()> cancelled;
    bool isCancelled() const { return cancelled && cancelled(); }
};

nlohmann::json getJson(const HttpOptions &options, const ModelCall &call = {});
nlohmann::json postJson(
    const HttpOptions &options, const nlohmann::json &body, const ModelCall &call = {});
void validateHttpOptions(const HttpOptions &options);

class CurlRuntime
{
  public:
    CurlRuntime();
    ~CurlRuntime();
    CurlRuntime(const CurlRuntime &) = delete;
    CurlRuntime &operator=(const CurlRuntime &) = delete;
};

struct ModelSettings
{
    HttpOptions http;
    std::string model;
    std::string systemPrompt;
    ToolRegistry tools;
};

class AIStrategy
{
  public:
    using Emit = std::function<bool(std::string_view)>;
    virtual ~AIStrategy() = default;
    virtual std::string chat(
        nlohmann::json messages, const Emit &emit = {}, const ModelCall &call = {}) const = 0;
};

class ModelFactory
{
  public:
    using Creator = std::function<std::unique_ptr<AIStrategy>(ModelSettings)>;

    void registerStrategy(std::string key, Creator creator);
    std::unique_ptr<AIStrategy> create(const std::string &key, ModelSettings settings) const;

  private:
    std::map<std::string, Creator> creators_;
};

ModelFactory makeModelFactory();

class ModelCatalog
{
  public:
    void add(std::string key, std::unique_ptr<AIStrategy> strategy);
    const AIStrategy &at(const std::string &key) const;
    const std::string &defaultKey() const;
    nlohmann::json names() const;

  private:
    std::string default_;
    std::map<std::string, std::unique_ptr<AIStrategy>> models_;
};
} // namespace http::ai
