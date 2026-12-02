#include "ToolRegistry.h"
#include "ModelClient.h"
#include "app/Api.h"

#include <curl/curl.h>

#include <algorithm>
#include <cmath>
#include <ctime>
#include <memory>

namespace http::ai
{
namespace
{
using app::ApiError;
using app::Json;
using Status = HttpResponse;

ApiError invalidTool()
{
    return ApiError(Status::k502BadGateway, "Invalid tool decision");
}

Json localTime(const Json &args, const ModelCall &)
{
    const auto offset = args.find("utc_offset_minutes");
    if (offset == args.end() || !offset->is_number_integer() ||
        static_cast<double>(*offset) < -720 || static_cast<double>(*offset) > 840)
    {
        throw invalidTool();
    }
    const auto minutes = offset->get<int>();
    const auto now = std::time(nullptr) + minutes * 60;
    std::tm time{};
    char formatted[32];
    if (!gmtime_r(&now, &time) || !std::strftime(formatted, sizeof formatted, "%FT%T", &time))
    {
        throw std::runtime_error("Time formatting failed");
    }
    return {{"local_time", formatted}, {"utc_offset_minutes", minutes}};
}

std::pair<double, double> coordinates(const Json &point)
{
    const auto latitude = point.find("latitude");
    const auto longitude = point.find("longitude");
    if (latitude == point.end() || longitude == point.end() || !latitude->is_number() ||
        !longitude->is_number())
    {
        throw invalidTool();
    }
    const auto lat = latitude->get<double>();
    const auto lon = longitude->get<double>();
    if (!std::isfinite(lat) || !std::isfinite(lon) || std::abs(lat) > 90 || std::abs(lon) > 180)
    {
        throw invalidTool();
    }
    return {lat, lon};
}

HttpOptions withQuery(HttpOptions options, const std::string &query)
{
    options.url += (options.url.find('?') == std::string::npos ? "?" : "&") + query;
    return options;
}

Json findCity(const HttpOptions &geocoding, const Json &city, const ModelCall &call)
{
    if (!city.is_string() || geocoding.url.empty())
    {
        throw invalidTool();
    }
    const auto &name = city.get_ref<const std::string &>();
    if (name.size() < 2 || name.size() > 100 || name.find('\0') != std::string::npos)
    {
        throw invalidTool();
    }
    std::unique_ptr<char, decltype(&curl_free)> encoded(
        curl_easy_escape(nullptr, name.data(), static_cast<int>(name.size())), curl_free
    );
    if (!encoded)
    {
        throw std::bad_alloc();
    }
    const auto data = getJson(
        withQuery(geocoding, std::string("name=") + encoded.get() + "&count=1&language=zh"), call
    );
    const auto results = data.find("results");
    if (results == data.end() || !results->is_array() || results->empty() ||
        !results->front().is_object())
    {
        throw ApiError(Status::k502BadGateway, "Weather city was not found");
    }
    return results->front();
}

Json wttrWeather(const std::string &cityName, long timeoutMs, const ModelCall &call)
{
    std::unique_ptr<char, decltype(&curl_free)> encoded(
        curl_easy_escape(nullptr, cityName.data(), static_cast<int>(cityName.size())), curl_free
    );
    if (!encoded)
    {
        throw std::bad_alloc();
    }
    const HttpOptions options{
        "https://wttr.in/" + std::string(encoded.get()) + "?format=j1", "", timeoutMs
    };
    const auto data = getJson(options, call);
    const auto conditions = data.find("current_condition");
    if (conditions == data.end() || !conditions->is_array() || conditions->empty() ||
        !conditions->front().is_object())
    {
        throw ApiError(Status::k502BadGateway, "Weather data unavailable");
    }
    const auto &cc = conditions->front();
    Json weatherObj = Json::object();
    for (const char *key :
         {"temp_C", "FeelsLikeC", "humidity", "windspeedKmph", "observation_time"})
    {
        const auto it = cc.find(key);
        if (it != cc.end() && it->is_string())
        {
            weatherObj[key] = *it;
        }
    }
    const auto desc = cc.find("weatherDesc");
    if (desc != cc.end() && desc->is_array() && !desc->empty() && desc->front().is_object())
    {
        const auto val = desc->front().find("value");
        if (val != desc->front().end() && val->is_string())
        {
            weatherObj["condition"] = *val;
        }
    }
    return {
        {"city", cityName},
        {"source", "wttr.in"},
        {"weather", std::move(weatherObj)},
        {"units",
         {{"temp_C", "°C"}, {"FeelsLikeC", "°C"}, {"windspeedKmph", "km/h"}, {"humidity", "%"}}},
    };
}

Json weather(
    const HttpOptions &forecast,
    const HttpOptions &geocoding,
    const Json &args,
    const ModelCall &call
)
{
    const auto city = args.find("city");
    const bool allowWttrFallback = city != args.end() && city->is_string() &&
        forecast.url.compare(0, 27, "https://api.open-meteo.com/") == 0;
    try
    {
        const auto point = city == args.end() ? args : findCity(geocoding, *city, call);
        const auto [lat, lon] = coordinates(point);
        auto options = withQuery(
            forecast,
            "latitude=" + std::to_string(lat) + "&longitude=" + std::to_string(lon) +
                "&current=temperature_2m,wind_speed_10m,weather_code"
        );
        if (allowWttrFallback)
        {
            options.timeoutMs = std::min(options.timeoutMs, 2500L);
        }
        const auto result = getJson(options, call);
        const auto current = result.find("current");
        if (current == result.end() || !current->is_object() || current->dump().size() > 2048)
        {
            throw ApiError(Status::k502BadGateway, "Weather data unavailable");
        }
        Json report{{"weather", *current}, {"source", "Open-Meteo"}};
        const auto units = result.find("current_units");
        if (units != result.end() && units->is_object() && units->dump().size() <= 1024)
        {
            report["units"] = *units;
        }
        if (city != args.end())
        {
            report["city"] = *city;
        }
        return report;
    }
    catch (const ApiError &)
    {
        if (!allowWttrFallback || call.isCancelled())
        {
            throw;
        }
        const auto &name = city->get_ref<const std::string &>();
        if (name.size() < 2 || name.size() > 100 || name.find('\0') != std::string::npos)
        {
            throw invalidTool();
        }
        return wttrWeather(name, forecast.timeoutMs, call);
    }
}
} // namespace

void ToolRegistry::add(std::string name, std::string arguments, Handler handler)
{
    if (!handler || name.empty() || name == "none" ||
        !tools_.emplace(std::move(name), Tool{std::move(arguments), std::move(handler)}).second)
    {
        throw std::logic_error("Invalid or duplicate tool registration");
    }
}

std::string ToolRegistry::prompt() const
{
    std::string message =
        "只返回 JSON 对象，选择工具。无工具用 {\"tool\":\"none\"}。"
        "需要工具时返回 {\"tool\":\"工具名称\",\"args\":{...}}。"
        "当用户询问实时天气或当前时间时，必须调用对应工具，不要直接拒绝或编造数据。";
    for (const auto &[name, tool] : tools_)
    {
        message += "\n" + name + "：" + tool.arguments;
    }
    return message;
}

Json ToolRegistry::execute(const Json &choice, const ModelCall &call) const
{
    if (!choice.is_object())
    {
        throw invalidTool();
    }
    const auto name = choice.find("tool");
    if (name == choice.end() || !name->is_string())
    {
        throw invalidTool();
    }
    if (*name == "none")
    {
        return nullptr;
    }
    const auto args = choice.find("args");
    const auto tool = tools_.find(name->get_ref<const std::string &>());
    if (tool == tools_.end() || args == choice.end() || !args->is_object())
    {
        throw invalidTool();
    }
    return tool->second.handler(*args, call);
}

ToolRegistry
makeStudyTools(bool timeEnabled, const HttpOptions &forecast, const HttpOptions &geocoding)
{
    ToolRegistry tools;
    if (timeEnabled)
    {
        tools.add("get_time", "整数 utc_offset_minutes，取值 -720 到 840。", localTime);
    }
    if (!forecast.url.empty())
    {
        validateHttpOptions(forecast);
        if (!geocoding.url.empty())
        {
            validateHttpOptions(geocoding);
        }
        const auto args = geocoding.url.empty()
            ? "数字 latitude 和 longitude。"
            : "优先用字符串 city，必要时可用数字 latitude 和 longitude。";
        tools.add(
            "get_weather",
            args,
            [forecast, geocoding](const Json &arguments, const ModelCall &call)
            { return weather(forecast, geocoding, arguments, call); }
        );
    }
    return tools;
}
} // namespace http::ai
