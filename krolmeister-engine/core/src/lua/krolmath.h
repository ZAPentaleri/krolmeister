/* Part of the Krolmeister Project (2019-2026).
 *
 * The math functions the Lua games' play depends on, the same on every platform: built from FDLIBM
 * (third_party/fdlibm) and not taken from the platform's C library, whose answers differ in the last digit from
 * one platform to another. Used by the Lua interpreter (its math library and its ^ operator) and by Box2D.
 * The float forms work in double and round once. */
#ifndef KROL_MATH_H
#define KROL_MATH_H

#ifdef __cplusplus
extern "C" {
#endif

double krol_sin(double x);
double krol_cos(double x);
double krol_tan(double x);
double krol_asin(double x);
double krol_acos(double x);
double krol_atan(double x);
double krol_atan2(double y, double x);
double krol_exp(double x);
double krol_log(double x);
double krol_log10(double x);
double krol_pow(double x, double y);
double krol_sinh(double x);
double krol_cosh(double x);
double krol_tanh(double x);

float krol_sinf(float x);
float krol_cosf(float x);
float krol_asinf(float x);
float krol_atan2f(float y, float x);

#ifdef __cplusplus
}
#endif

#endif
