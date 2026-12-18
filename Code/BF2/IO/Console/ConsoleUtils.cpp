// ConsoleUtils.cpp is attested by the ELF FILE symbol; directory [INFERRED].

#include "ConsoleUtils.h"

namespace dice { namespace hfe { namespace io {

// ELF 0x08452420, ConsoleUtils.cpp.
float console_mathExprF(float lhs, const std::string& operation, float rhs)
{
    if (operation == "+" || operation == "add") return lhs + rhs;
    if (operation == "-" || operation == "sub") return lhs - rhs;
    if (operation == "*" || operation == "mul") return lhs * rhs;
    if (operation == "/" || operation == "div") return lhs / rhs;
    return 0.0f;
}

// ELF 0x08452510, ConsoleUtils.cpp.
int console_mathExprI(int lhs, const std::string& operation, int rhs)
{
    if (operation == "+" || operation == "add") return lhs + rhs;
    if (operation == "-" || operation == "sub") return lhs - rhs;
    if (operation == "*" || operation == "mul") return lhs * rhs;
    if (operation == "/" || operation == "div") return lhs / rhs;
    return 0;
}

// ELF 0x08452600, ConsoleUtils.cpp. Addition evaluates rhs + lhs.
Vec2 console_mathExprV2(Vec2 lhs, const std::string& operation, Vec2 rhs)
{
    if (operation == "+" || operation == "add")
    {
        Vec2 result = {rhs.x + lhs.x, rhs.y + lhs.y};
        return result;
    }
    if (operation == "-" || operation == "sub")
    {
        Vec2 result = {lhs.x - rhs.x, lhs.y - rhs.y};
        return result;
    }
    Vec2 result = {0.0f, 0.0f};
    return result;
}

// ELF 0x084526D0, ConsoleUtils.cpp.
Vec3 console_mathExprV3(Vec3 lhs, const std::string& operation, Vec3 rhs)
{
    if (operation == "+" || operation == "add")
    {
        Vec3 result = {rhs.x + lhs.x, rhs.y + lhs.y, rhs.z + lhs.z};
        return result;
    }
    if (operation == "-" || operation == "sub")
    {
        Vec3 result = {lhs.x - rhs.x, lhs.y - rhs.y, lhs.z - rhs.z};
        return result;
    }
    Vec3 result = {0.0f, 0.0f, 0.0f};
    return result;
}

// ELF 0x084527C0, ConsoleUtils.cpp.
Vec4 console_mathExprV4(Vec4 lhs, const std::string& operation, Vec4 rhs)
{
    if (operation == "+" || operation == "add")
    {
        Vec4 result = {rhs.x + lhs.x, rhs.y + lhs.y, rhs.z + lhs.z, rhs.w + lhs.w};
        return result;
    }
    if (operation == "-" || operation == "sub")
    {
        Vec4 result = {lhs.x - rhs.x, lhs.y - rhs.y, lhs.z - rhs.z, lhs.w - rhs.w};
        return result;
    }
    Vec4 result = {0.0f, 0.0f, 0.0f, 0.0f};
    return result;
}

} } }
