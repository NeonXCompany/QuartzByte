#pragma once
#ifndef QUARTZ_LOGIC_PROCESSOR_HPP
#define QUARTZ_LOGIC_PROCESSOR_HPP

#include "../compiler/quartz_types.hpp"
#include <cmath>
#include <complex>
#include <vector>
#include <chrono>
#include <atomic>

#if defined(QUARTZ_ARCH_ARM64)
  #include <arm_neon.h>
#elif defined(QUARTZ_ARCH_X86_64)
  #include <immintrin.h>
#endif

namespace quartz {

// ============================================================
//  HIGH-PRECISION DECIMAL TYPE
//  Uses long double (f128) + explicit precision tracking
// ============================================================
struct Decimal {
    f128 val = 0.0L;
    u8   precision = LOGIC_PRECISION;
    bool is_nan    = false;
    
    static Decimal from_f64(f64 v)  { return {static_cast<f128>(v)}; }
    static Decimal from_i64(i64 v)  { return {static_cast<f128>(v)}; }
    static Decimal nan_val()        { Decimal d; d.is_nan = true; return d; }
    
    f64  to_f64()  const { return static_cast<f64>(val); }
    i64  to_i64()  const { return static_cast<i64>(val); }
    std::string to_string() const;
};

// ============================================================
//  MATRIX - for linear algebra (ML, physics, games)
// ============================================================
struct Matrix {
    u32 rows = 0;
    u32 cols = 0;
    std::vector<f64> data;
    
    Matrix() = default;
    Matrix(u32 r, u32 c) : rows(r), cols(c), data(r * c, 0.0) {}
    
    f64& at(u32 r, u32 c)             { return data[r * cols + c]; }
    f64  at(u32 r, u32 c) const       { return data[r * cols + c]; }
    
    static Matrix identity(u32 n);
    static Matrix zeros(u32 r, u32 c) { return Matrix(r, c); }
    static Matrix ones(u32 r, u32 c);
    static Matrix random(u32 r, u32 c, f64 lo = 0.0, f64 hi = 1.0);
};

// ============================================================
//  LOGIC PROCESSOR
//  - Evaluates all math + logic expressions with high accuracy
//  - Uses SIMD where available
//  - Target: starts in ~0.1ms for simple, scales with complexity
// ============================================================
class LogicProcessor {
public:
    static LogicProcessor& instance() {
        static LogicProcessor inst;
        return inst;
    }
    
    // ---- Arithmetic ----
    QValue eval_add(const QValue& a, const QValue& b);
    QValue eval_sub(const QValue& a, const QValue& b);
    QValue eval_mul(const QValue& a, const QValue& b);
    QValue eval_div(const QValue& a, const QValue& b);
    QValue eval_mod(const QValue& a, const QValue& b);
    QValue eval_pow(const QValue& a, const QValue& b);
    QValue eval_neg(const QValue& a);
    
    // ---- Comparison ----
    QValue eval_eq(const QValue& a, const QValue& b);
    QValue eval_neq(const QValue& a, const QValue& b);
    QValue eval_lt(const QValue& a, const QValue& b);
    QValue eval_gt(const QValue& a, const QValue& b);
    QValue eval_leq(const QValue& a, const QValue& b);
    QValue eval_geq(const QValue& a, const QValue& b);
    
    // ---- Logical ----
    QValue eval_and(const QValue& a, const QValue& b);
    QValue eval_or(const QValue& a, const QValue& b);
    QValue eval_not(const QValue& a);
    QValue eval_xor(const QValue& a, const QValue& b);
    
    // ---- Bitwise ----
    QValue eval_bit_and(const QValue& a, const QValue& b);
    QValue eval_bit_or(const QValue& a, const QValue& b);
    QValue eval_bit_xor(const QValue& a, const QValue& b);
    QValue eval_bit_not(const QValue& a);
    QValue eval_lshift(const QValue& a, const QValue& b);
    QValue eval_rshift(const QValue& a, const QValue& b);
    
    // ---- Math functions ----
    QValue eval_abs(const QValue& a);
    QValue eval_sqrt(const QValue& a);
    QValue eval_floor(const QValue& a);
    QValue eval_ceil(const QValue& a);
    QValue eval_round(const QValue& a);
    QValue eval_trunc(const QValue& a);
    QValue eval_frac(const QValue& a);
    QValue eval_sin(const QValue& a);
    QValue eval_cos(const QValue& a);
    QValue eval_tan(const QValue& a);
    QValue eval_asin(const QValue& a);
    QValue eval_acos(const QValue& a);
    QValue eval_atan(const QValue& a);
    QValue eval_atan2(const QValue& a, const QValue& b);
    QValue eval_log(const QValue& a);
    QValue eval_log2(const QValue& a);
    QValue eval_log10(const QValue& a);
    QValue eval_exp(const QValue& a);
    QValue eval_hypot(const QValue& a, const QValue& b);
    QValue eval_clamp(const QValue& v, const QValue& lo, const QValue& hi);
    QValue eval_lerp(const QValue& a, const QValue& b, const QValue& t);
    QValue eval_min(const QValue& a, const QValue& b);
    QValue eval_max(const QValue& a, const QValue& b);
    QValue eval_sum(const std::vector<QValue>& vals);
    QValue eval_avg(const std::vector<QValue>& vals);
    QValue eval_median(std::vector<QValue> vals);
    QValue eval_stddev(const std::vector<QValue>& vals);
    QValue eval_variance(const std::vector<QValue>& vals);
    QValue eval_gcd(const QValue& a, const QValue& b);
    QValue eval_lcm(const QValue& a, const QValue& b);
    QValue eval_factorial(const QValue& a);
    QValue eval_prime(const QValue& a);
    
    // ---- SIMD batch operations ----
    // Add arrays of doubles using SIMD
    void simd_add_f64(const f64* a, const f64* b, f64* out, usize n) noexcept;
    void simd_mul_f64(const f64* a, const f64* b, f64* out, usize n) noexcept;
    void simd_dot_f64(const f64* a, const f64* b, f64* result, usize n) noexcept;
    void simd_relu_f64(const f64* in, f64* out, usize n) noexcept;
    void simd_sigmoid_f64(const f64* in, f64* out, usize n) noexcept;
    void simd_tanh_f64(const f64* in, f64* out, usize n) noexcept;
    
    // ---- Matrix operations ----
    Matrix mat_add(const Matrix& a, const Matrix& b);
    Matrix mat_sub(const Matrix& a, const Matrix& b);
    Matrix mat_mul(const Matrix& a, const Matrix& b);     // SIMD accelerated
    Matrix mat_transpose(const Matrix& m);
    f64    mat_det(const Matrix& m);
    Matrix mat_inv(const Matrix& m);
    Matrix mat_scale(const Matrix& m, f64 s);
    
    // ---- FFT ----
    std::vector<std::complex<f64>> fft(const std::vector<f64>& in);
    std::vector<f64> ifft(const std::vector<std::complex<f64>>& in);
    
    // ---- Expression evaluator (util:: syntax) ----
    QValue eval_expression(const std::string& expr);
    QValue eval_decimal_expression(const std::string& expr);
    
    // ---- Statistics ----
    u64   total_ops()      const { return total_ops_.load(std::memory_order_relaxed); }
    f64   avg_eval_us()    const;
    void  reset_stats();

private:
    LogicProcessor();
    ~LogicProcessor() = default;
    LogicProcessor(const LogicProcessor&) = delete;
    
    // Convert QValue to decimal for high-precision ops
    Decimal to_decimal(const QValue& v) const;
    QValue  from_decimal(const Decimal& d) const;
    QValue  from_f64(f64 v) const;
    QValue  coerce_numeric(const QValue& v) const;
    bool    both_int(const QValue& a, const QValue& b) const;
    
    // SIMD dispatch
    bool has_simd_ = false;
    
    // Stats
    mutable std::atomic<u64>  total_ops_     {0};
    mutable std::atomic<u64>  total_ns_      {0};
    
    QZ_INLINE void record_op(u64 ns) const {
        total_ops_.fetch_add(1, std::memory_order_relaxed);
        total_ns_.fetch_add(ns, std::memory_order_relaxed);
    }
};

// ============================================================
//  SCOPED TIMER — nanosecond precision
// ============================================================
struct QzTimer {
    using Clock = std::chrono::high_resolution_clock;
    using TP    = Clock::time_point;
    
    TP     start_;
    u64*   out_;
    
    explicit QzTimer(u64* out) : start_(Clock::now()), out_(out) {}
    ~QzTimer() {
        auto end = Clock::now();
        *out_ = (u64)std::chrono::duration_cast<std::chrono::nanoseconds>(end - start_).count();
    }
};

// ============================================================
//  ML / AI INFERENCE LAYER
// ============================================================
struct MLLayer {
    std::string type;        // "dense", "relu", "sigmoid", "softmax", "conv1d"
    Matrix      weights;
    std::vector<f64> bias;
    
    std::vector<f64> forward(const std::vector<f64>& input, LogicProcessor& lp);
};

struct MLModel {
    std::string              name;
    std::vector<MLLayer>     layers;
    u64                      param_count = 0;
    
    std::vector<f64> predict(const std::vector<f64>& input, LogicProcessor& lp);
    void add_layer(MLLayer layer);
    void init_random();
    u64  count_params() const;
};

} // namespace quartz

#endif // QUARTZ_LOGIC_PROCESSOR_HPP
