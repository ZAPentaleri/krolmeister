/* Part of the Krolmeister Project (2019-2026).
 *
 * See krolmath.h. Built with FDLIBM's settings (core/CMakeLists.txt), so that its names here are the renamed ones. */
#include "fdlibm.h"
#include "krolmath.h"

double krol_sin(double x) { return sin(x); }
double krol_cos(double x) { return cos(x); }
double krol_tan(double x) { return tan(x); }
double krol_asin(double x) { return __ieee754_asin(x); }
double krol_acos(double x) { return __ieee754_acos(x); }
double krol_atan(double x) { return atan(x); }
double krol_atan2(double y, double x) { return __ieee754_atan2(y, x); }
double krol_exp(double x) { return __ieee754_exp(x); }
double krol_log(double x) { return __ieee754_log(x); }
double krol_log10(double x) { return __ieee754_log10(x); }
double krol_pow(double x, double y) { return __ieee754_pow(x, y); }
double krol_sinh(double x) { return __ieee754_sinh(x); }
double krol_cosh(double x) { return __ieee754_cosh(x); }
double krol_tanh(double x) { return tanh(x); }

float krol_sinf(float x) { return (float)sin((double)x); }
float krol_cosf(float x) { return (float)cos((double)x); }
float krol_asinf(float x) { return (float)__ieee754_asin((double)x); }
float krol_atan2f(float y, float x) { return (float)__ieee754_atan2((double)y, (double)x); }
