#include "../../include/logic/logic_processor.hpp"
#include <algorithm>
#include <numeric>
#include <sstream>
#include <iomanip>
#include <cstring>
#include <stdexcept>

namespace quartz {

// ============================================================
//  DECIMAL TO STRING
// ============================================================
std::string Decimal::to_string() const {
    if (is_nan) return "NaN";
    std::ostringstream oss;
    oss << std::setprecision(precision) << (double)val;
    return oss.str();
}

// ============================================================
//  MATRIX HELPERS
// ============================================================
Matrix Matrix::identity(u32 n) {
    Matrix m(n, n);
    for (u32 i = 0; i < n; ++i) m.at(i, i) = 1.0;
    return m;
}

Matrix Matrix::ones(u32 r, u32 c) {
    Matrix m(r, c);
    std::fill(m.data.begin(), m.data.end(), 1.0);
    return m;
}

Matrix Matrix::random(u32 r, u32 c, f64 lo, f64 hi) {
    Matrix m(r, c);
    // Use simple LCG PRNG for reproducibility
    static u64 seed = 0xDEADBEEFCAFEBABEULL;
    auto next_rand = [&]() -> f64 {
        seed = seed * 6364136223846793005ULL + 1442695040888963407ULL;
        return lo + (hi - lo) * ((double)(seed >> 11) / (double)(1ULL << 53));
    };
    for (auto& v : m.data) v = next_rand();
    return m;
}

// ============================================================
//  LOGIC PROCESSOR CONSTRUCTOR
// ============================================================
LogicProcessor::LogicProcessor() {
    // Detect SIMD capability
#if defined(QUARTZ_ARCH_ARM64)
    has_simd_ = true;  // All ARM64 has NEON
#elif defined(QUARTZ_ARCH_X86_64)
    // Check AVX2 via CPUID
    u32 eax = 0, ebx = 0, ecx = 0, edx = 0;
    __asm__ volatile(
        "cpuid"
        : "=a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx)
        : "a"(7), "c"(0)
    );
    has_simd_ = (ebx & (1 << 5)) != 0;  // AVX2 bit
#endif
}

// ============================================================
//  HELPERS
// ============================================================
Decimal LogicProcessor::to_decimal(const QValue& v) const {
    switch (v.kind) {
        case QValueKind::QVK_INT:   return Decimal::from_i64(v.int_val);
        case QValueKind::QVK_FLOAT: return Decimal::from_f64(v.float_val);
        case QValueKind::QVK_BOOL:  return Decimal::from_i64(v.bool_val ? 1 : 0);
        case QValueKind::QVK_NAN:   return Decimal::nan_val();
        default:                    return Decimal::nan_val();
    }
}

QValue LogicProcessor::from_decimal(const Decimal& d) const {
    if (d.is_nan) return QValue::nan_val();
    // Always return float - preserve numeric precision.
    // Integer promotion only happens when both original operands were int (handled in eval_add/etc directly).
    return QValue::from_float(d.to_f64());
}

QValue LogicProcessor::from_f64(f64 v) const {
    if (std::isnan(v)) return QValue::nan_val();
    return QValue::from_float(v);
}

bool LogicProcessor::both_int(const QValue& a, const QValue& b) const {
    return a.kind == QValueKind::QVK_INT && b.kind == QValueKind::QVK_INT;
}

QValue LogicProcessor::coerce_numeric(const QValue& v) const {
    switch (v.kind) {
        case QValueKind::QVK_INT:    return v;
        case QValueKind::QVK_FLOAT:  return v;
        case QValueKind::QVK_BOOL:   return QValue::from_int(v.bool_val ? 1 : 0);
        case QValueKind::QVK_STRING: {
            try {
                i64 iv = std::stoll(v.str_val);
                return QValue::from_int(iv);
            } catch (...) {
                try {
                    f64 fv = std::stod(v.str_val);
                    return QValue::from_float(fv);
                } catch (...) {
                    return QValue::nan_val();
                }
            }
        }
        default: return QValue::nan_val();
    }
}

// ============================================================
//  ARITHMETIC
// ============================================================
QValue LogicProcessor::eval_add(const QValue& a, const QValue& b) {
    u64 ns = 0; QzTimer t(&ns);
    // Array concatenation  (arr + arr  or  arr + elem)
    if (a.kind == QValueKind::QVK_ARRAY) {
        QValue result; result.kind = QValueKind::QVK_ARRAY;
        result.array_val = a.array_val;
        if (b.kind == QValueKind::QVK_ARRAY)
            result.array_val.insert(result.array_val.end(),
                                    b.array_val.begin(), b.array_val.end());
        else
            result.array_val.push_back(b);
        record_op(ns); return result;
    }
    // String concatenation
    if (a.kind == QValueKind::QVK_STRING || b.kind == QValueKind::QVK_STRING) {
        auto sa = (a.kind == QValueKind::QVK_STRING) ? a.str_val : a.to_string();
        auto sb = (b.kind == QValueKind::QVK_STRING) ? b.str_val : b.to_string();
        record_op(ns);
        return QValue::from_str(sa + sb);
    }
    if (both_int(a, b)) { record_op(ns); return QValue::from_int(a.int_val + b.int_val); }
    Decimal da = to_decimal(coerce_numeric(a));
    Decimal db = to_decimal(coerce_numeric(b));
    if (da.is_nan || db.is_nan) { record_op(ns); return QValue::nan_val(); }
    da.val += db.val;
    record_op(ns);
    return from_decimal(da);
}

QValue LogicProcessor::eval_sub(const QValue& a, const QValue& b) {
    u64 ns = 0; QzTimer t(&ns);
    if (both_int(a, b)) { record_op(ns); return QValue::from_int(a.int_val - b.int_val); }
    Decimal da = to_decimal(coerce_numeric(a));
    Decimal db = to_decimal(coerce_numeric(b));
    if (da.is_nan || db.is_nan) { record_op(ns); return QValue::nan_val(); }
    da.val -= db.val;
    record_op(ns);
    return from_decimal(da);
}

QValue LogicProcessor::eval_mul(const QValue& a, const QValue& b) {
    u64 ns = 0; QzTimer t(&ns);
    if (both_int(a, b)) { record_op(ns); return QValue::from_int(a.int_val * b.int_val); }
    Decimal da = to_decimal(coerce_numeric(a));
    Decimal db = to_decimal(coerce_numeric(b));
    if (da.is_nan || db.is_nan) { record_op(ns); return QValue::nan_val(); }
    da.val *= db.val;
    record_op(ns);
    return from_decimal(da);
}

QValue LogicProcessor::eval_div(const QValue& a, const QValue& b) {
    u64 ns = 0; QzTimer t(&ns);
    // Check divide by zero
    bool bz = (b.kind == QValueKind::QVK_INT && b.int_val == 0) ||
              (b.kind == QValueKind::QVK_FLOAT && b.float_val == 0.0);
    if (bz) { record_op(ns); return QValue::nan_val(); }
    if (both_int(a, b)) {
        if (a.int_val % b.int_val == 0) { record_op(ns); return QValue::from_int(a.int_val / b.int_val); }
        // Promote to float for exact division
        record_op(ns);
        return QValue::from_float((f64)a.int_val / (f64)b.int_val);
    }
    Decimal da = to_decimal(coerce_numeric(a));
    Decimal db = to_decimal(coerce_numeric(b));
    if (da.is_nan || db.is_nan || db.val == 0.0L) { record_op(ns); return QValue::nan_val(); }
    da.val /= db.val;
    record_op(ns);
    return from_decimal(da);
}

QValue LogicProcessor::eval_mod(const QValue& a, const QValue& b) {
    u64 ns = 0; QzTimer t(&ns);
    if (both_int(a, b)) {
        if (b.int_val == 0) { record_op(ns); return QValue::nan_val(); }
        record_op(ns); return QValue::from_int(a.int_val % b.int_val);
    }
    Decimal da = to_decimal(coerce_numeric(a));
    Decimal db = to_decimal(coerce_numeric(b));
    if (da.is_nan || db.is_nan || db.val == 0.0L) { record_op(ns); return QValue::nan_val(); }
    da.val = fmodl(da.val, db.val);
    record_op(ns);
    return from_decimal(da);
}

QValue LogicProcessor::eval_pow(const QValue& a, const QValue& b) {
    u64 ns = 0; QzTimer t(&ns);
    Decimal da = to_decimal(coerce_numeric(a));
    Decimal db = to_decimal(coerce_numeric(b));
    if (da.is_nan || db.is_nan) { record_op(ns); return QValue::nan_val(); }
    da.val = powl(da.val, db.val);
    record_op(ns);
    return from_decimal(da);
}

QValue LogicProcessor::eval_neg(const QValue& a) {
    u64 ns = 0; QzTimer t(&ns);
    if (a.kind == QValueKind::QVK_INT)   { record_op(ns); return QValue::from_int(-a.int_val); }
    if (a.kind == QValueKind::QVK_FLOAT) { record_op(ns); return QValue::from_float(-a.float_val); }
    record_op(ns); return QValue::nan_val();
}

// ============================================================
//  COMPARISON
// ============================================================
QValue LogicProcessor::eval_eq(const QValue& a, const QValue& b) {
    if (both_int(a, b)) return QValue::from_bool(a.int_val == b.int_val);
    if (a.kind == QValueKind::QVK_STRING && b.kind == QValueKind::QVK_STRING)
        return QValue::from_bool(a.str_val == b.str_val);
    if (a.kind == QValueKind::QVK_BOOL && b.kind == QValueKind::QVK_BOOL)
        return QValue::from_bool(a.bool_val == b.bool_val);
    Decimal da = to_decimal(coerce_numeric(a));
    Decimal db = to_decimal(coerce_numeric(b));
    if (da.is_nan || db.is_nan) return QValue::from_bool(false);
    return QValue::from_bool(fabsl(da.val - db.val) < 1e-15L);
}

QValue LogicProcessor::eval_neq(const QValue& a, const QValue& b) {
    QValue eq = eval_eq(a, b);
    return QValue::from_bool(!eq.bool_val);
}

QValue LogicProcessor::eval_lt(const QValue& a, const QValue& b) {
    if (both_int(a, b)) return QValue::from_bool(a.int_val < b.int_val);
    Decimal da = to_decimal(coerce_numeric(a));
    Decimal db = to_decimal(coerce_numeric(b));
    return QValue::from_bool(da.val < db.val);
}

QValue LogicProcessor::eval_gt(const QValue& a, const QValue& b) {
    if (both_int(a, b)) return QValue::from_bool(a.int_val > b.int_val);
    Decimal da = to_decimal(coerce_numeric(a));
    Decimal db = to_decimal(coerce_numeric(b));
    return QValue::from_bool(da.val > db.val);
}

QValue LogicProcessor::eval_leq(const QValue& a, const QValue& b) {
    QValue lt = eval_lt(a, b);
    QValue eq = eval_eq(a, b);
    return QValue::from_bool(lt.bool_val || eq.bool_val);
}

QValue LogicProcessor::eval_geq(const QValue& a, const QValue& b) {
    QValue gt = eval_gt(a, b);
    QValue eq = eval_eq(a, b);
    return QValue::from_bool(gt.bool_val || eq.bool_val);
}

// ============================================================
//  LOGICAL
// ============================================================
QValue LogicProcessor::eval_and(const QValue& a, const QValue& b) {
    return QValue::from_bool(a.is_truthy() && b.is_truthy());
}
QValue LogicProcessor::eval_or(const QValue& a, const QValue& b) {
    return QValue::from_bool(a.is_truthy() || b.is_truthy());
}
QValue LogicProcessor::eval_not(const QValue& a) {
    return QValue::from_bool(!a.is_truthy());
}
QValue LogicProcessor::eval_xor(const QValue& a, const QValue& b) {
    return QValue::from_bool(a.is_truthy() != b.is_truthy());
}

// ============================================================
//  BITWISE
// ============================================================
QValue LogicProcessor::eval_bit_and(const QValue& a, const QValue& b) {
    if (both_int(a, b)) return QValue::from_int(a.int_val & b.int_val);
    return QValue::nan_val();
}
QValue LogicProcessor::eval_bit_or(const QValue& a, const QValue& b) {
    if (both_int(a, b)) return QValue::from_int(a.int_val | b.int_val);
    return QValue::nan_val();
}
QValue LogicProcessor::eval_bit_xor(const QValue& a, const QValue& b) {
    if (both_int(a, b)) return QValue::from_int(a.int_val ^ b.int_val);
    return QValue::nan_val();
}
QValue LogicProcessor::eval_bit_not(const QValue& a) {
    if (a.kind == QValueKind::QVK_INT) return QValue::from_int(~a.int_val);
    return QValue::nan_val();
}
QValue LogicProcessor::eval_lshift(const QValue& a, const QValue& b) {
    if (both_int(a, b)) return QValue::from_int(a.int_val << b.int_val);
    return QValue::nan_val();
}
QValue LogicProcessor::eval_rshift(const QValue& a, const QValue& b) {
    if (both_int(a, b)) return QValue::from_int(a.int_val >> b.int_val);
    return QValue::nan_val();
}

// ============================================================
//  MATH FUNCTIONS
// ============================================================
QValue LogicProcessor::eval_abs(const QValue& a) {
    if (a.kind == QValueKind::QVK_INT)   return QValue::from_int(llabs(a.int_val));
    if (a.kind == QValueKind::QVK_FLOAT) return QValue::from_float(std::fabs(a.float_val));
    return QValue::nan_val();
}
QValue LogicProcessor::eval_sqrt(const QValue& a) {
    Decimal d = to_decimal(coerce_numeric(a));
    if (d.is_nan || d.val < 0.0L) return QValue::nan_val();
    return from_decimal({sqrtl(d.val), d.precision, false});
}
QValue LogicProcessor::eval_floor(const QValue& a) {
    if (a.kind == QValueKind::QVK_INT) return a;
    Decimal d = to_decimal(coerce_numeric(a));
    if (d.is_nan) return QValue::nan_val();
    return QValue::from_int((i64)floorl(d.val));
}
QValue LogicProcessor::eval_ceil(const QValue& a) {
    if (a.kind == QValueKind::QVK_INT) return a;
    Decimal d = to_decimal(coerce_numeric(a));
    if (d.is_nan) return QValue::nan_val();
    return QValue::from_int((i64)ceill(d.val));
}
QValue LogicProcessor::eval_round(const QValue& a) {
    if (a.kind == QValueKind::QVK_INT) return a;
    Decimal d = to_decimal(coerce_numeric(a));
    if (d.is_nan) return QValue::nan_val();
    return QValue::from_int((i64)roundl(d.val));
}
QValue LogicProcessor::eval_trunc(const QValue& a) {
    if (a.kind == QValueKind::QVK_INT) return a;
    Decimal d = to_decimal(coerce_numeric(a));
    if (d.is_nan) return QValue::nan_val();
    return QValue::from_int((i64)truncl(d.val));
}
QValue LogicProcessor::eval_frac(const QValue& a) {
    Decimal d = to_decimal(coerce_numeric(a));
    if (d.is_nan) return QValue::nan_val();
    f128 intpart;
    f128 frac = modfl(d.val, &intpart);
    return QValue::from_float((f64)frac);
}
QValue LogicProcessor::eval_sin(const QValue& a) {
    Decimal d = to_decimal(coerce_numeric(a));
    if (d.is_nan) return QValue::nan_val();
    return from_decimal({sinl(d.val), d.precision, false});
}
QValue LogicProcessor::eval_cos(const QValue& a) {
    Decimal d = to_decimal(coerce_numeric(a));
    if (d.is_nan) return QValue::nan_val();
    return from_decimal({cosl(d.val), d.precision, false});
}
QValue LogicProcessor::eval_tan(const QValue& a) {
    Decimal d = to_decimal(coerce_numeric(a));
    if (d.is_nan) return QValue::nan_val();
    return from_decimal({tanl(d.val), d.precision, false});
}
QValue LogicProcessor::eval_asin(const QValue& a) {
    Decimal d = to_decimal(coerce_numeric(a));
    if (d.is_nan || fabsl(d.val) > 1.0L) return QValue::nan_val();
    return from_decimal({asinl(d.val), d.precision, false});
}
QValue LogicProcessor::eval_acos(const QValue& a) {
    Decimal d = to_decimal(coerce_numeric(a));
    if (d.is_nan || fabsl(d.val) > 1.0L) return QValue::nan_val();
    return from_decimal({acosl(d.val), d.precision, false});
}
QValue LogicProcessor::eval_atan(const QValue& a) {
    Decimal d = to_decimal(coerce_numeric(a));
    if (d.is_nan) return QValue::nan_val();
    return from_decimal({atanl(d.val), d.precision, false});
}
QValue LogicProcessor::eval_atan2(const QValue& a, const QValue& b) {
    Decimal da = to_decimal(coerce_numeric(a));
    Decimal db = to_decimal(coerce_numeric(b));
    if (da.is_nan || db.is_nan) return QValue::nan_val();
    return from_decimal({atan2l(da.val, db.val), da.precision, false});
}
QValue LogicProcessor::eval_log(const QValue& a) {
    Decimal d = to_decimal(coerce_numeric(a));
    if (d.is_nan || d.val <= 0.0L) return QValue::nan_val();
    return from_decimal({logl(d.val), d.precision, false});
}
QValue LogicProcessor::eval_log2(const QValue& a) {
    Decimal d = to_decimal(coerce_numeric(a));
    if (d.is_nan || d.val <= 0.0L) return QValue::nan_val();
    return from_decimal({log2l(d.val), d.precision, false});
}
QValue LogicProcessor::eval_log10(const QValue& a) {
    Decimal d = to_decimal(coerce_numeric(a));
    if (d.is_nan || d.val <= 0.0L) return QValue::nan_val();
    return from_decimal({log10l(d.val), d.precision, false});
}
QValue LogicProcessor::eval_exp(const QValue& a) {
    Decimal d = to_decimal(coerce_numeric(a));
    if (d.is_nan) return QValue::nan_val();
    return from_decimal({expl(d.val), d.precision, false});
}
QValue LogicProcessor::eval_hypot(const QValue& a, const QValue& b) {
    Decimal da = to_decimal(coerce_numeric(a));
    Decimal db = to_decimal(coerce_numeric(b));
    if (da.is_nan || db.is_nan) return QValue::nan_val();
    return from_decimal({hypotl(da.val, db.val), da.precision, false});
}
QValue LogicProcessor::eval_clamp(const QValue& v, const QValue& lo, const QValue& hi) {
    Decimal dv  = to_decimal(coerce_numeric(v));
    Decimal dlo = to_decimal(coerce_numeric(lo));
    Decimal dhi = to_decimal(coerce_numeric(hi));
    if (dv.is_nan) return QValue::nan_val();
    f128 clamped = dv.val < dlo.val ? dlo.val : (dv.val > dhi.val ? dhi.val : dv.val);
    return from_decimal({clamped, dv.precision, false});
}
QValue LogicProcessor::eval_lerp(const QValue& a, const QValue& b, const QValue& t) {
    Decimal da = to_decimal(coerce_numeric(a));
    Decimal db = to_decimal(coerce_numeric(b));
    Decimal dt = to_decimal(coerce_numeric(t));
    if (da.is_nan || db.is_nan || dt.is_nan) return QValue::nan_val();
    return from_decimal({da.val + (db.val - da.val) * dt.val, da.precision, false});
}
QValue LogicProcessor::eval_min(const QValue& a, const QValue& b) {
    if (both_int(a, b)) return QValue::from_int(std::min(a.int_val, b.int_val));
    Decimal da = to_decimal(coerce_numeric(a));
    Decimal db = to_decimal(coerce_numeric(b));
    return from_decimal({da.val < db.val ? da.val : db.val, da.precision, false});
}
QValue LogicProcessor::eval_max(const QValue& a, const QValue& b) {
    if (both_int(a, b)) return QValue::from_int(std::max(a.int_val, b.int_val));
    Decimal da = to_decimal(coerce_numeric(a));
    Decimal db = to_decimal(coerce_numeric(b));
    return from_decimal({da.val > db.val ? da.val : db.val, da.precision, false});
}

QValue LogicProcessor::eval_sum(const std::vector<QValue>& vals) {
    f128 s = 0.0L;
    for (auto& v : vals) {
        Decimal d = to_decimal(coerce_numeric(v));
        if (!d.is_nan) s += d.val;
    }
    return from_decimal({s, LOGIC_PRECISION, false});
}
QValue LogicProcessor::eval_avg(const std::vector<QValue>& vals) {
    if (vals.empty()) return QValue::nan_val();
    QValue s = eval_sum(vals);
    Decimal ds = to_decimal(s);
    return from_decimal({ds.val / (f128)vals.size(), LOGIC_PRECISION, false});
}
QValue LogicProcessor::eval_median(std::vector<QValue> vals) {
    if (vals.empty()) return QValue::nan_val();
    std::sort(vals.begin(), vals.end(), [this](const QValue& a, const QValue& b) {
        return eval_lt(a, b).bool_val;
    });
    usize mid = vals.size() / 2;
    if (vals.size() % 2 == 0) return eval_div(eval_add(vals[mid-1], vals[mid]), QValue::from_int(2));
    return vals[mid];
}
QValue LogicProcessor::eval_stddev(const std::vector<QValue>& vals) {
    if (vals.size() < 2) return QValue::nan_val();
    QValue avg = eval_avg(vals);
    f128 sq_sum = 0.0L;
    for (auto& v : vals) {
        Decimal diff = to_decimal(eval_sub(v, avg));
        sq_sum += diff.val * diff.val;
    }
    f128 var = sq_sum / (f128)(vals.size() - 1);
    return from_decimal({sqrtl(var), LOGIC_PRECISION, false});
}
QValue LogicProcessor::eval_variance(const std::vector<QValue>& vals) {
    if (vals.size() < 2) return QValue::nan_val();
    QValue avg = eval_avg(vals);
    f128 sq_sum = 0.0L;
    for (auto& v : vals) {
        Decimal diff = to_decimal(eval_sub(v, avg));
        sq_sum += diff.val * diff.val;
    }
    return from_decimal({sq_sum / (f128)(vals.size() - 1), LOGIC_PRECISION, false});
}

QValue LogicProcessor::eval_gcd(const QValue& a, const QValue& b) {
    if (both_int(a, b)) {
        i64 x = llabs(a.int_val), y = llabs(b.int_val);
        while (y) { x %= y; std::swap(x, y); }
        return QValue::from_int(x);
    }
    return QValue::nan_val();
}
QValue LogicProcessor::eval_lcm(const QValue& a, const QValue& b) {
    if (both_int(a, b)) {
        QValue g = eval_gcd(a, b);
        if (g.int_val == 0) return QValue::from_int(0);
        return QValue::from_int(llabs(a.int_val / g.int_val * b.int_val));
    }
    return QValue::nan_val();
}
QValue LogicProcessor::eval_factorial(const QValue& a) {
    if (a.kind != QValueKind::QVK_INT || a.int_val < 0 || a.int_val > 20)
        return QValue::nan_val();
    i64 result = 1;
    for (i64 i = 2; i <= a.int_val; ++i) result *= i;
    return QValue::from_int(result);
}
QValue LogicProcessor::eval_prime(const QValue& a) {
    if (a.kind != QValueKind::QVK_INT || a.int_val < 2)
        return QValue::from_bool(false);
    i64 n = a.int_val;
    if (n == 2) return QValue::from_bool(true);
    if (n % 2 == 0) return QValue::from_bool(false);
    for (i64 i = 3; i * i <= n; i += 2)
        if (n % i == 0) return QValue::from_bool(false);
    return QValue::from_bool(true);
}

// ============================================================
//  SIMD BATCH OPERATIONS
// ============================================================

// ---- ARM64 NEON ----
#if defined(QUARTZ_ARCH_ARM64)

void LogicProcessor::simd_add_f64(const f64* a, const f64* b, f64* out, usize n) noexcept {
    usize i = 0;
    usize simd_n = n & ~1ULL;  // process pairs
    for (; i < simd_n; i += 2) {
        float64x2_t va = vld1q_f64(a + i);
        float64x2_t vb = vld1q_f64(b + i);
        vst1q_f64(out + i, vaddq_f64(va, vb));
    }
    for (; i < n; ++i) out[i] = a[i] + b[i];
}

void LogicProcessor::simd_mul_f64(const f64* a, const f64* b, f64* out, usize n) noexcept {
    usize i = 0;
    usize simd_n = n & ~1ULL;
    for (; i < simd_n; i += 2) {
        float64x2_t va = vld1q_f64(a + i);
        float64x2_t vb = vld1q_f64(b + i);
        vst1q_f64(out + i, vmulq_f64(va, vb));
    }
    for (; i < n; ++i) out[i] = a[i] * b[i];
}

void LogicProcessor::simd_dot_f64(const f64* a, const f64* b, f64* result, usize n) noexcept {
    float64x2_t acc = vdupq_n_f64(0.0);
    usize i = 0;
    usize simd_n = n & ~1ULL;
    for (; i < simd_n; i += 2) {
        float64x2_t va = vld1q_f64(a + i);
        float64x2_t vb = vld1q_f64(b + i);
        acc = vmlaq_f64(acc, va, vb);
    }
    *result = vgetq_lane_f64(acc, 0) + vgetq_lane_f64(acc, 1);
    for (; i < n; ++i) *result += a[i] * b[i];
}

void LogicProcessor::simd_relu_f64(const f64* in, f64* out, usize n) noexcept {
    float64x2_t zero = vdupq_n_f64(0.0);
    usize i = 0;
    usize simd_n = n & ~1ULL;
    for (; i < simd_n; i += 2) {
        float64x2_t v = vld1q_f64(in + i);
        vst1q_f64(out + i, vmaxq_f64(v, zero));
    }
    for (; i < n; ++i) out[i] = in[i] > 0.0 ? in[i] : 0.0;
}

void LogicProcessor::simd_sigmoid_f64(const f64* in, f64* out, usize n) noexcept {
    for (usize i = 0; i < n; ++i)
        out[i] = 1.0 / (1.0 + std::exp(-in[i]));
}

void LogicProcessor::simd_tanh_f64(const f64* in, f64* out, usize n) noexcept {
    for (usize i = 0; i < n; ++i) out[i] = std::tanh(in[i]);
}

// ---- x86_64 AVX2 ----
#elif defined(QUARTZ_ARCH_X86_64)

void LogicProcessor::simd_add_f64(const f64* a, const f64* b, f64* out, usize n) noexcept {
    usize i = 0;
    if (has_simd_) {
        usize simd_n = n & ~3ULL;
        for (; i < simd_n; i += 4) {
            __m256d va = _mm256_loadu_pd(a + i);
            __m256d vb = _mm256_loadu_pd(b + i);
            _mm256_storeu_pd(out + i, _mm256_add_pd(va, vb));
        }
    }
    for (; i < n; ++i) out[i] = a[i] + b[i];
}

void LogicProcessor::simd_mul_f64(const f64* a, const f64* b, f64* out, usize n) noexcept {
    usize i = 0;
    if (has_simd_) {
        usize simd_n = n & ~3ULL;
        for (; i < simd_n; i += 4) {
            __m256d va = _mm256_loadu_pd(a + i);
            __m256d vb = _mm256_loadu_pd(b + i);
            _mm256_storeu_pd(out + i, _mm256_mul_pd(va, vb));
        }
    }
    for (; i < n; ++i) out[i] = a[i] * b[i];
}

void LogicProcessor::simd_dot_f64(const f64* a, const f64* b, f64* result, usize n) noexcept {
    *result = 0.0;
    usize i = 0;
    if (has_simd_) {
        __m256d acc = _mm256_setzero_pd();
        usize simd_n = n & ~3ULL;
        for (; i < simd_n; i += 4) {
            __m256d va = _mm256_loadu_pd(a + i);
            __m256d vb = _mm256_loadu_pd(b + i);
            acc = _mm256_fmadd_pd(va, vb, acc);
        }
        // Horizontal add
        __m128d lo = _mm256_castpd256_pd128(acc);
        __m128d hi = _mm256_extractf128_pd(acc, 1);
        __m128d s  = _mm_add_pd(lo, hi);
        s = _mm_add_sd(s, _mm_unpackhi_pd(s, s));
        *result = _mm_cvtsd_f64(s);
    }
    for (; i < n; ++i) *result += a[i] * b[i];
}

void LogicProcessor::simd_relu_f64(const f64* in, f64* out, usize n) noexcept {
    usize i = 0;
    if (has_simd_) {
        __m256d zero = _mm256_setzero_pd();
        usize simd_n = n & ~3ULL;
        for (; i < simd_n; i += 4) {
            __m256d v = _mm256_loadu_pd(in + i);
            _mm256_storeu_pd(out + i, _mm256_max_pd(v, zero));
        }
    }
    for (; i < n; ++i) out[i] = in[i] > 0.0 ? in[i] : 0.0;
}

void LogicProcessor::simd_sigmoid_f64(const f64* in, f64* out, usize n) noexcept {
    for (usize i = 0; i < n; ++i)
        out[i] = 1.0 / (1.0 + std::exp(-in[i]));
}

void LogicProcessor::simd_tanh_f64(const f64* in, f64* out, usize n) noexcept {
    for (usize i = 0; i < n; ++i) out[i] = std::tanh(in[i]);
}

#endif  // architecture

// ============================================================
//  MATRIX OPERATIONS (SIMD accelerated)
// ============================================================
Matrix LogicProcessor::mat_mul(const Matrix& a, const Matrix& b) {
    if (a.cols != b.rows) return Matrix();
    Matrix result(a.rows, b.cols);
    // Cache-friendly blocked matrix multiplication
    const u32 BLOCK = 64;
    for (u32 bi = 0; bi < a.rows; bi += BLOCK) {
        u32 ie = std::min(bi + BLOCK, a.rows);
        for (u32 bk = 0; bk < a.cols; bk += BLOCK) {
            u32 ke = std::min(bk + BLOCK, a.cols);
            for (u32 bj = 0; bj < b.cols; bj += BLOCK) {
                u32 je = std::min(bj + BLOCK, b.cols);
                for (u32 i = bi; i < ie; ++i) {
                    for (u32 k = bk; k < ke; ++k) {
                        f64 aik = a.at(i, k);
                        for (u32 j = bj; j < je; ++j) {
                            result.at(i, j) += aik * b.at(k, j);
                        }
                    }
                }
            }
        }
    }
    return result;
}

Matrix LogicProcessor::mat_add(const Matrix& a, const Matrix& b) {
    if (a.rows != b.rows || a.cols != b.cols) return Matrix();
    Matrix result(a.rows, a.cols);
    simd_add_f64(a.data.data(), b.data.data(), result.data.data(), a.data.size());
    return result;
}

Matrix LogicProcessor::mat_sub(const Matrix& a, const Matrix& b) {
    if (a.rows != b.rows || a.cols != b.cols) return Matrix();
    Matrix result(a.rows, a.cols);
    for (usize i = 0; i < a.data.size(); ++i) result.data[i] = a.data[i] - b.data[i];
    return result;
}

Matrix LogicProcessor::mat_transpose(const Matrix& m) {
    Matrix result(m.cols, m.rows);
    for (u32 i = 0; i < m.rows; ++i)
        for (u32 j = 0; j < m.cols; ++j)
            result.at(j, i) = m.at(i, j);
    return result;
}

Matrix LogicProcessor::mat_scale(const Matrix& m, f64 s) {
    Matrix result = m;
    for (auto& v : result.data) v *= s;
    return result;
}

f64 LogicProcessor::mat_det(const Matrix& m) {
    if (m.rows != m.cols) return 0.0;
    u32 n = m.rows;
    // LU decomposition for determinant
    Matrix lu = m;
    f64 det = 1.0;
    for (u32 j = 0; j < n; ++j) {
        // Find pivot
        u32 piv = j;
        f64 maxv = std::fabs(lu.at(j, j));
        for (u32 i = j + 1; i < n; ++i) {
            if (std::fabs(lu.at(i, j)) > maxv) {
                maxv = std::fabs(lu.at(i, j));
                piv = i;
            }
        }
        if (piv != j) {
            for (u32 k = 0; k < n; ++k) std::swap(lu.at(j, k), lu.at(piv, k));
            det = -det;
        }
        if (std::fabs(lu.at(j, j)) < 1e-12) return 0.0;
        det *= lu.at(j, j);
        for (u32 i = j + 1; i < n; ++i) {
            f64 factor = lu.at(i, j) / lu.at(j, j);
            for (u32 k = j; k < n; ++k)
                lu.at(i, k) -= factor * lu.at(j, k);
        }
    }
    return det;
}

Matrix LogicProcessor::mat_inv(const Matrix& m) {
    if (m.rows != m.cols) return Matrix();
    u32 n = m.rows;
    // Gauss-Jordan elimination with augmented matrix
    Matrix aug(n, 2 * n);
    for (u32 i = 0; i < n; ++i)
        for (u32 j = 0; j < n; ++j) {
            aug.at(i, j) = m.at(i, j);
            aug.at(i, j + n) = (i == j) ? 1.0 : 0.0;
        }
    for (u32 col = 0; col < n; ++col) {
        // Pivot
        u32 piv = col;
        for (u32 i = col + 1; i < n; ++i)
            if (std::fabs(aug.at(i, col)) > std::fabs(aug.at(piv, col))) piv = i;
        if (piv != col)
            for (u32 j = 0; j < 2 * n; ++j) std::swap(aug.at(col, j), aug.at(piv, j));
        f64 diag = aug.at(col, col);
        if (std::fabs(diag) < 1e-12) return Matrix();
        for (u32 j = 0; j < 2 * n; ++j) aug.at(col, j) /= diag;
        for (u32 i = 0; i < n; ++i) {
            if (i == col) continue;
            f64 factor = aug.at(i, col);
            for (u32 j = 0; j < 2 * n; ++j) aug.at(i, j) -= factor * aug.at(col, j);
        }
    }
    Matrix result(n, n);
    for (u32 i = 0; i < n; ++i)
        for (u32 j = 0; j < n; ++j) result.at(i, j) = aug.at(i, j + n);
    return result;
}

// ============================================================
//  FFT (Cooley-Tukey radix-2)
// ============================================================
std::vector<std::complex<f64>> LogicProcessor::fft(const std::vector<f64>& in) {
    usize n = in.size();
    std::vector<std::complex<f64>> out(n);
    for (usize i = 0; i < n; ++i) out[i] = {in[i], 0.0};
    
    // Bit-reversal permutation
    for (usize i = 1, j = 0; i < n; ++i) {
        usize bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(out[i], out[j]);
    }
    
    // FFT butterfly
    for (usize len = 2; len <= n; len <<= 1) {
        f64 ang = -2.0 * M_PI / (f64)len;
        std::complex<f64> wlen(std::cos(ang), std::sin(ang));
        for (usize i = 0; i < n; i += len) {
            std::complex<f64> w(1.0, 0.0);
            for (usize j = 0; j < len / 2; ++j) {
                std::complex<f64> u = out[i + j];
                std::complex<f64> v = out[i + j + len/2] * w;
                out[i + j]          = u + v;
                out[i + j + len/2]  = u - v;
                w *= wlen;
            }
        }
    }
    return out;
}

std::vector<f64> LogicProcessor::ifft(const std::vector<std::complex<f64>>& in) {
    usize n = in.size();
    std::vector<std::complex<f64>> tmp = in;
    // Conjugate
    for (auto& v : tmp) v = std::conj(v);
    // Forward FFT
    std::vector<f64> real_in(n);
    for (usize i = 0; i < n; ++i) real_in[i] = tmp[i].real();
    auto res = fft(real_in);
    // Conjugate and scale
    std::vector<f64> out(n);
    for (usize i = 0; i < n; ++i) out[i] = std::conj(res[i]).real() / (f64)n;
    return out;
}

// ============================================================
//  EXPRESSION EVALUATOR (util:: syntax)
//  Simple recursive descent for math expressions
// ============================================================
struct ExprParser {
    const std::string& s;
    usize pos = 0;
    LogicProcessor& lp;
    
    char cur() { return pos < s.size() ? s[pos] : '\0'; }
    char adv() { return s[pos++]; }
    void skip() { while (pos < s.size() && s[pos] == ' ') ++pos; }
    
    QValue number() {
        skip();
        bool neg = false;
        if (cur() == '-') { neg = true; ++pos; }
        bool is_float = false;
        std::string raw;
        while (pos < s.size() && (std::isdigit(s[pos]) || s[pos] == '.')) {
            if (s[pos] == '.') is_float = true;
            raw += adv();
        }
        if (raw.empty()) return QValue::nan_val();
        QValue v = is_float ? QValue::from_float(std::stod(raw)) : QValue::from_int(std::stoll(raw));
        return neg ? lp.eval_neg(v) : v;
    }
    
    QValue primary() {
        skip();
        if (cur() == '(') {
            ++pos;
            QValue v = expr();
            if (cur() == ')') ++pos;
            return v;
        }
        return number();
    }
    
    QValue unary() { return primary(); }
    
    QValue factor() {
        QValue base = unary();
        skip();
        while (cur() == '^') {
            ++pos;
            QValue exp = unary();
            base = lp.eval_pow(base, exp);
        }
        return base;
    }
    
    QValue term() {
        QValue left = factor();
        skip();
        while (cur() == '*' || cur() == '/') {
            char op = adv();
            QValue right = factor();
            left = (op == '*') ? lp.eval_mul(left, right) : lp.eval_div(left, right);
            skip();
        }
        return left;
    }
    
    QValue expr() {
        QValue left = term();
        skip();
        while (cur() == '+' || cur() == '-') {
            char op = adv();
            QValue right = term();
            left = (op == '+') ? lp.eval_add(left, right) : lp.eval_sub(left, right);
            skip();
        }
        return left;
    }
};

QValue LogicProcessor::eval_expression(const std::string& expr) {
    ExprParser p{expr, 0, *this};
    return p.expr();
}

QValue LogicProcessor::eval_decimal_expression(const std::string& expr) {
    return eval_expression(expr);  // already uses f128 internally
}

// ============================================================
//  STATS
// ============================================================
f64 LogicProcessor::avg_eval_us() const {
    u64 ops = total_ops_.load(std::memory_order_relaxed);
    u64 ns  = total_ns_.load(std::memory_order_relaxed);
    if (ops == 0) return 0.0;
    return (f64)ns / (f64)ops / 1000.0;
}

void LogicProcessor::reset_stats() {
    total_ops_.store(0, std::memory_order_relaxed);
    total_ns_.store(0, std::memory_order_relaxed);
}

// ============================================================
//  ML LAYER FORWARD
// ============================================================
std::vector<f64> MLLayer::forward(const std::vector<f64>& input, LogicProcessor& lp) {
    if (type == "dense") {
        // output[i] = sum_j (weights[i][j] * input[j]) + bias[i]
        u32 out_size = weights.rows;
        u32 in_size  = weights.cols;
        std::vector<f64> out(out_size, 0.0);
        for (u32 i = 0; i < out_size && i < (u32)out.size(); ++i) {
            f64 dot = 0.0;
            lp.simd_dot_f64(weights.data.data() + i * in_size,
                            input.data(), &dot, std::min((usize)in_size, input.size()));
            out[i] = dot + (i < bias.size() ? bias[i] : 0.0);
        }
        return out;
    } else if (type == "relu") {
        std::vector<f64> out(input.size());
        lp.simd_relu_f64(input.data(), out.data(), input.size());
        return out;
    } else if (type == "sigmoid") {
        std::vector<f64> out(input.size());
        lp.simd_sigmoid_f64(input.data(), out.data(), input.size());
        return out;
    } else if (type == "tanh") {
        std::vector<f64> out(input.size());
        lp.simd_tanh_f64(input.data(), out.data(), input.size());
        return out;
    } else if (type == "softmax") {
        std::vector<f64> out(input.size());
        f64 maxv = *std::max_element(input.begin(), input.end());
        f64 sum = 0.0;
        for (usize i = 0; i < input.size(); ++i) { out[i] = std::exp(input[i] - maxv); sum += out[i]; }
        for (auto& v : out) v /= sum;
        return out;
    }
    return input;  // passthrough
}

std::vector<f64> MLModel::predict(const std::vector<f64>& input, LogicProcessor& lp) {
    std::vector<f64> act = input;
    for (auto& layer : layers) act = layer.forward(act, lp);
    return act;
}

void MLModel::add_layer(MLLayer layer) {
    param_count += layer.weights.rows * layer.weights.cols + layer.bias.size();
    layers.push_back(std::move(layer));
}

u64 MLModel::count_params() const { return param_count; }

void MLModel::init_random() {
    for (auto& layer : layers) {
        if (layer.type == "dense") {
            layer.weights = Matrix::random(layer.weights.rows, layer.weights.cols, -0.1, 0.1);
            for (auto& b : layer.bias) b = 0.0;
        }
    }
}

} // namespace quartz
