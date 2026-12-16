#ifndef GY68_CALC_H
#define GY68_CALC_H
/* Bosch BMP180 compensation, fixed oversampling setting oss=0.
 * Included by the driver after linux/types.h and linux/math64.h.
 */
struct bmp180_cal {
    s16 ac1, ac2, ac3;
    u16 ac4, ac5, ac6;
    s16 b1, b2, mb, mc, md;
};

static int bmp180_calculate(const struct bmp180_cal *c, s32 ut, s32 up,
                            struct gy68_data *out)
{
    s64 x1, x2, x3, b3, b4, b5, b6, b7, p, denom;

    x1 = (((s64)ut - c->ac6) * c->ac5) >> 15;
    denom = x1 + c->md;
    if (!denom || !c->ac4)
        return -ERANGE;
    x2 = div64_s64((s64)c->mc * 2048, denom);
    b5 = x1 + x2;
    out->temperature = (b5 + 8) >> 4;

    b6 = b5 - 4000;
    x1 = ((s64)c->b2 * ((b6 * b6) >> 12)) >> 11;
    x2 = ((s64)c->ac2 * b6) >> 11;
    x3 = x1 + x2;
    b3 = ((s64)c->ac1 * 4 + x3 + 2) >> 2;
    x1 = ((s64)c->ac3 * b6) >> 13;
    x2 = ((s64)c->b1 * ((b6 * b6) >> 12)) >> 16;
    x3 = (x1 + x2 + 2) >> 2;
    b4 = ((s64)c->ac4 * (x3 + 32768)) >> 15;
    b7 = ((s64)up - b3) * 50000;
    if (b4 <= 0 || b7 < 0)
        return -ERANGE;
    if (b7 < 0x80000000LL)
        p = div64_s64(b7 * 2, b4);
    else
        p = div64_s64(b7, b4) * 2;
    x1 = (p >> 8) * (p >> 8);
    x1 = (x1 * 3038) >> 16;
    x2 = (-7357 * p) >> 16;
    p += (x1 + x2 + 3791) >> 4;
    if (p <= 0 || p > 2147483647LL)
        return -ERANGE;
    out->pressure = p;
    return 0;
}
#endif
