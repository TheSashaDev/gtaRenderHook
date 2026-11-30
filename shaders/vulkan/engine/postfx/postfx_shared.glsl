#extension GL_GOOGLE_include_directive : enable

float PostFXLuma(vec3 value)
{
    return max(dot(max(value, vec3(0.0)), vec3(0.2126, 0.7152, 0.0722)), 1.0e-6);
}

float PostFXAgX(float value)
{
    float x = clamp((log2(max(value, 1.0e-10)) + 12.47393) / 16.5, 0.0, 1.0);
    float x2 = x * x;
    float x4 = x2 * x2;
    float x6 = x4 * x2;
    return clamp(15.5 * x6 - 40.14 * x4 * x + 31.96 * x4 -
                  6.868 * x2 * x + 0.4298 * x2 + 0.1191 * x - 0.00232,
                  0.0, 1.0);
}

vec3 PostFXAgX(vec3 value)
{
    const mat3 inset = mat3(
        0.842479062253094, 0.0423282422610123, 0.0423756549057051,
        0.0784335999999992, 0.878468636469772, 0.0784336,
        0.0792237451477643, 0.0791661274605434, 0.879142973793104);
    const mat3 outset = mat3(
        1.19687900512017, -0.0528968517574562, -0.0529716355144438,
        -0.0980208811401368, 1.15190312990417, -0.0980434501171241,
        -0.0990297440797205, -0.0989611768448433, 1.15107367264116);
    vec3 transformed = inset * max(value, vec3(0.0));
    vec3 sigmoid = vec3(PostFXAgX(transformed.r), PostFXAgX(transformed.g), PostFXAgX(transformed.b));
    return pow(max(outset * sigmoid, vec3(0.0)), vec3(2.2));
}

float PostFXACES(float value)
{
    float positive = max(value, 0.0);
    float numerator = positive * (2.51 * positive + 0.03);
    float denominator = positive * (2.43 * positive + 0.59) + 0.14;
    return clamp(numerator / max(denominator, 1.0e-6), 0.0, 1.0);
}

vec3 PostFXACES(vec3 value)
{
    return vec3(PostFXACES(value.r), PostFXACES(value.g), PostFXACES(value.b));
}

