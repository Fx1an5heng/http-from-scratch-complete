#pragma once

#include <string>
#include <string_view>

namespace http::field
{
inline bool validName(std::string_view name)
{
    if (name.empty())
    {
        return false;
    }
    for (unsigned char c : name)
    {
        const bool alnum =
            (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
        if (!alnum &&
            std::string_view("!#$%&'*+-.^_`|~").find(static_cast<char>(c)) ==
                std::string_view::npos)
        {
            return false;
        }
    }
    return true;
}

inline bool validValue(std::string_view value)
{
    for (unsigned char c : value)
    {
        if ((c < 32 && c != '\t') || c == 127)
        {
            return false;
        }
    }
    return true;
}

inline std::string lowerName(std::string name)
{
    for (char &c : name)
    {
        if (c >= 'A' && c <= 'Z')
        {
            c = static_cast<char>(c - 'A' + 'a');
        }
    }
    return name;
}
} // namespace http::field
