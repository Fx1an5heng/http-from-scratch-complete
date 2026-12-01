#pragma once

#include <nlohmann/json.hpp>

#include <functional>
#include <map>
#include <string>

namespace http::ai
{
struct ModelCall;
struct HttpOptions;

class ToolRegistry
{
  public:
    using Handler = std::function<nlohmann::json(const nlohmann::json &, const ModelCall &)>;

    void add(std::string name, std::string arguments, Handler handler);
    std::string prompt() const;
    nlohmann::json execute(const nlohmann::json &choice, const ModelCall &call) const;

  private:
    struct Tool
    {
        std::string arguments;
        Handler handler;
    };
    std::map<std::string, Tool> tools_;
};

ToolRegistry makeStudyTools(
    bool timeEnabled, const HttpOptions &forecast, const HttpOptions &geocoding);
} // namespace http::ai
