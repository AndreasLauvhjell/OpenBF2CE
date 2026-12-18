// Arithmetic helpers for console values. [INFERRED] Header placement.
#ifndef IO_CONSOLE_CONSOLEUTILS_H
#define IO_CONSOLE_CONSOLEUTILS_H

#include <string>
#include "../../Math/Vec3.h"

namespace dice { namespace hfe { namespace io {

// Scalars accept +/add, -/sub, */mul and /div; unknown operations return zero.
// Integer division retains the original unguarded divisor.
float console_mathExprF(float lhs, const std::string& operation, float rhs);
int console_mathExprI(int lhs, const std::string& operation, int rhs);
// Vectors accept addition and subtraction only; other operations return the zero vector.
Vec2 console_mathExprV2(Vec2 lhs, const std::string& operation, Vec2 rhs);
Vec3 console_mathExprV3(Vec3 lhs, const std::string& operation, Vec3 rhs);
Vec4 console_mathExprV4(Vec4 lhs, const std::string& operation, Vec4 rhs);

} } }
#endif
